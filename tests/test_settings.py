import subprocess
import tempfile
import unittest
import xml.etree.ElementTree as ElementTree
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]

# Made up, with the structure of the page that the rows are added to.
SYSTEM_PAGE = """<?xml version="1.0" encoding="utf-8"?>
<system_settings version="1.0" plugin="console_info_plugin">
  <setting_list id="id_system" title="msg_system">
    <setting_list id="id_about_system" title="msg_about"><label id="a"/></setting_list>
    <toggle_switch id="b" title="msg_b" key="/CONFIG/B/b"/>
  </setting_list>
  <setting_list id="other" title="msg_other"></setting_list>
</system_settings>
"""


def run_c(source, sources, headers=None, stdin=""):
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for name, text in (headers or {}).items():
            path = work / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        (work / "test.c").write_text(source)
        executable = work / "test"
        subprocess.run(
            ["cc", "-std=gnu99", "-Wall", "-Wextra", "-Werror", "-g",
             "-fsanitize=address,undefined", "-I", str(work),
             *(f"-I{ROOT / d}" for d in ("src", "include", "settings")),
             str(work / "test.c"), *(str(ROOT / s) for s in sources),
             "-o", str(executable)],
            check=True,
        )
        return subprocess.run([str(executable)], check=True, input=stdin,
                              stdout=subprocess.PIPE, text=True).stdout


class PageTests(unittest.TestCase):
    def add_rows(self, page):
        return run_c(r"""
            #include "page.h"
            #include <stdio.h>
            #include <stdlib.h>
            #include <string.h>
            int main(void)
            {
                char *page = malloc(PAGE_SIZE_MAX);
                char *output = malloc(PAGE_SIZE_MAX);
                int size = fread(page, 1, PAGE_SIZE_MAX, stdin);
                /* Not NUL-terminated in the app: catch any read past it. */
                char *exact = malloc(size);
                memcpy(exact, page, size);
                fwrite(output, 1, page_add_rows(exact, size, output,
                    PAGE_SIZE_MAX), stdout);
                free(exact); free(page); free(output);
                return 0;
            }
        """, ["settings/page.c"], stdin=page)

    def test_rows_go_at_the_end_of_the_system_list(self):
        page = self.add_rows(SYSTEM_PAGE)
        root = ElementTree.fromstring(page.encode())
        system = root.find("setting_list[@id='id_system']")

        self.assertEqual([child.get("id") for child in system],
                         ["id_about_system", "b", "vitacompanion_settings"])
        ids = [item.get("id") for item in root.iter() if item.get("id")]
        self.assertEqual(len(ids), len(set(ids)))
        start = page.index('<setting_list id="vitacompanion_settings"')
        end = page.index("</setting_list>", start) + len("</setting_list>")
        self.assertEqual(page[:start] + page[end:], SYSTEM_PAGE)

    def test_other_pages_are_left_alone(self):
        for page in (
            SYSTEM_PAGE.replace("console_info_plugin", "sound_settings_plugin"),
            SYSTEM_PAGE.replace('id="id_system"', 'id="something"'),
            SYSTEM_PAGE[:SYSTEM_PAGE.index("  </setting_list>")],
            self.add_rows(SYSTEM_PAGE),
            SYSTEM_PAGE + " " * (32 * 1024 - len(SYSTEM_PAGE) - 100),
            "<", "",
        ):
            self.assertEqual(self.add_rows(page), "")

    def test_every_text_of_the_rows_exists_in_both_languages(self):
        page = ElementTree.fromstring(self.add_rows(SYSTEM_PAGE).encode())
        rows = page.find(".//setting_list[@id='vitacompanion_settings']")
        names = sorted({
            item.get(attribute) for item in rows.iter()
            for attribute in ("title", "hint", "description")
            if item.get(attribute)
        })
        checks = "\n".join(
            f'assert(page_text("{name}", false, 0, 0) && '
            f'page_text("{name}", true, 0, 0));' for name in names)
        self.assertGreater(len(names), 15)
        run_c('#include "page.h"\n#include <assert.h>\n#include <stddef.h>\n'
              "int main(void) {" + checks +
              ' assert(!page_text("vc_unknown", false, 0, 0));'
              ' assert(!page_text("msg_ftp", false, 0, 0));'
              ' assert(!page_text("", false, 0, 0)); return 0; }',
              ["settings/page.c"])

    def test_status_texts_and_values(self):
        run_c(r"""
            #include "nosleep.h"
            #include "page.h"
            #include <assert.h>
            #include <stddef.h>
            #include <vitacompanion_settings.h>

            static int same(const uint16_t *a, const uint16_t *b)
            {
                while (*a && *a == *b) { a++; b++; }
                return *a == *b;
            }
            int main(void)
            {
                const int up = VITACOMPANION_STATUS_ALIVE;
                const int both = up | VITACOMPANION_STATUS_FTP |
                    VITACOMPANION_STATUS_CMD;
                const uint32_t ip = 10u << 24 | 22, max = 0xFFFFFFFF;
                int mask, bits, mode;

                assert(same(page_text("vc_d_wifi", false, 0, ip),
                    u"VitaCompanion is not loaded."));
                assert(same(page_text("vc_d_wifi", true, up, 0),
                    u"Non connecté"));
                assert(same(page_text("vc_d_wifi", false, up, ip),
                    u"10.0.0.22"));
                assert(same(page_text("vc_d_wifi", false, both, max),
                    u"255.255.255.255, FTP: 1337, commands: 1338"));
                assert(same(page_text("vc_d_wifi", true, both, ip),
                    u"10.0.0.22, FTP: 1337, commandes : 1338"));
                assert(same(page_text("vc_d_cable", false, up, 0), u"Off"));
                assert(same(page_text("vc_d_cable", false,
                    up | VITACOMPANION_SETTING_USB, 0), u"On, no computer"));

                assert(page_is_ours("/CONFIG/VITACOMPANION"));
                assert(!page_is_ours("/CONFIG/SYSTEM") && !page_is_ours(NULL));
                assert(!page_is_ours("/CONFIG/VITACOMPANION2"));
                assert(page_get_value("ftp", VITACOMPANION_SETTING_FTP) == 1);
                assert(page_get_value("cmd", VITACOMPANION_SETTING_FTP) == 0);
                assert(page_get_value("usb", VITACOMPANION_SETTING_USB_BOOT) == 0);
                assert(page_set_value("usb_boot", 1, &mask, &bits));
                assert(mask == VITACOMPANION_SETTING_USB_BOOT && bits == mask);
                assert(page_set_value("ftp", 0, &mask, &bits));
                assert(mask == VITACOMPANION_SETTING_FTP && bits == 0);
                assert(!page_set_value("unknown", 1, &mask, &bits));
                assert(!page_set_value("nosleep", 3, &mask, &bits));
                for (mode = NOSLEEP_OFF; mode <= NOSLEEP_PLUGGED; mode++)
                {
                    assert(page_set_value("nosleep", mode, &mask, &bits));
                    assert((bits & ~mask) == 0);
                    assert(page_get_value("nosleep", bits) == mode);
                }
                return 0;
            }
        """, ["settings/page.c"])


class ExchangeTests(unittest.TestCase):
    def test_changes_go_from_the_page_to_the_plugin_and_back(self):
        run_c(r"""
            #include "config.h"
            #include "net.h"
            #include "nosleep.h"
            #include "settings.h"
            #include "usb.h"
            #include <assert.h>
            #include <psp2/net/netctl.h>
            #include <string.h>
            #include <vitacompanion_kernel.h>
            #include <vitacompanion_settings.h>

            #define FTP VITACOMPANION_SETTING_FTP
            #define CMD VITACOMPANION_SETTING_CMD
            #define USB VITACOMPANION_SETTING_USB
            #define BOOT VITACOMPANION_SETTING_USB_BOOT
            #define SLEEP VITACOMPANION_SETTING_NOSLEEP

            volatile int net_connected;
            static bool ftp = true, cmd = true, usb_auto;
            static nosleep_mode mode = NOSLEEP_ON;
            static int usb, usb_result, saves;
            static const char *ip = "10.0.0.22";

            void net_set_ftp_enabled(bool on) { ftp = on; }
            bool net_is_ftp_enabled(void) { return ftp; }
            bool net_is_ftp_running(void) { return net_connected && ftp; }
            void net_set_cmd_enabled(bool on) { cmd = on; }
            bool net_is_cmd_enabled(void) { return cmd; }
            bool net_is_cmd_running(void) { return net_connected && cmd; }
            void nosleep_set_mode(nosleep_mode value) { mode = value; }
            nosleep_mode nosleep_get_mode(void) { return mode; }
            int config_save(void) { return ++saves; }
            bool usb_is_auto(void) { return usb_auto; }
            int usb_set_auto(bool on) { usb_auto = on; return 0; }
            int vitaCompanionKernelUsbStart(void)
            { if (usb_result >= 0) usb = 1; return usb_result; }
            int vitaCompanionKernelUsbStop(void) { usb = 0; return 0; }
            int vitaCompanionKernelUsbState(void) { return usb; }
            int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info)
            { assert(code == 15); strcpy(info->ip_address, ip); return 0; }

            static int get(int bits)
            { return vitaCompanionKernelGetSettings() & bits; }

            int main(void)
            {
                /* Nobody there: requests must not wait for a later boot. */
                assert(vitaCompanionKernelRequestSettings(FTP, 0) < 0);
                settings_update();
                assert(ftp && saves == 0);
                assert(get(-1) == (VITACOMPANION_STATUS_ALIVE | FTP | CMD |
                    NOSLEEP_ON << 2));
                assert(vitaCompanionKernelGetAddress() == 0);

                net_connected = 1;
                settings_update();
                assert(vitaCompanionKernelGetAddress() == (10u << 24 | 22));
                assert(get(VITACOMPANION_STATUS_FTP));

                /* Several changes before the plugin looks: the last one wins,
                 * and the page shows it already. */
                assert(!vitaCompanionKernelRequestSettings(FTP, 0));
                assert(!vitaCompanionKernelRequestSettings(SLEEP, 2 << 2));
                assert(!vitaCompanionKernelRequestSettings(BOOT, BOOT));
                assert(!vitaCompanionKernelRequestSettings(SLEEP, 0));
                assert(!get(FTP) && get(CMD) && get(BOOT) && !get(SLEEP));
                assert(ftp && mode == NOSLEEP_ON);
                settings_update();
                assert(!ftp && cmd && usb_auto && mode == NOSLEEP_OFF);
                assert(saves == 1 && !get(FTP) && get(BOOT));
                settings_update();
                assert(saves == 1);

                /* USB is not in the saved settings; a failure shows. */
                usb_result = -1;
                assert(!vitaCompanionKernelRequestSettings(USB, USB));
                assert(get(USB));
                settings_update();
                assert(!get(USB) && saves == 1);
                usb_result = 0;
                vitaCompanionKernelRequestSettings(USB, USB);
                settings_update();
                assert(get(USB) && usb);
                vitaCompanionKernelRequestSettings(USB, 0);
                settings_update();
                assert(!get(USB) && !usb);

                /* Bits that are not settings, and an impossible mode. */
                assert(vitaCompanionKernelRequestSettings(0x100, 0x100) < 0);
                assert(vitaCompanionKernelRequestSettings(0, 0) < 0);
                vitaCompanionKernelRequestSettings(SLEEP, SLEEP);
                settings_update();
                assert(mode == NOSLEEP_OFF);

                /* Another network, and answers that make no sense. */
                net_connected = 0;
                settings_update();
                assert(vitaCompanionKernelGetAddress() == 0);
                net_connected = 1;
                ip = "192.168.1.255";
                settings_update();
                assert(vitaCompanionKernelGetAddress() == 0xC0A801FF);
                net_connected = 0; settings_update(); net_connected = 1;
                ip = "1.2.3"; settings_update();
                assert(vitaCompanionKernelGetAddress() == 0);
                ip = "1.2.3.256"; settings_update();
                assert(vitaCompanionKernelGetAddress() == 0);

                vitaCompanionKernelRequestSettings(FTP, FTP);
                settings_end();
                assert(get(-1) == 0);
                assert(vitaCompanionKernelTakeSettings() == 0);
                return 0;
            }
        """, ["src/settings.c", "kernel/settings.c"], {
            "psp2/net/netctl.h": """
                #pragma once
                #define SCE_NETCTL_INFO_GET_IP_ADDRESS 15
                typedef union { char ip_address[16]; } SceNetCtlInfo;
                int sceNetCtlInetGetInfo(int, SceNetCtlInfo *);
            """,
        })


if __name__ == "__main__":
    unittest.main()
