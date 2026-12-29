import subprocess
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
CC = ["cc", "-std=gnu99", "-Wall", "-Wextra", "-Werror"]


def run_c(test_source, sources, headers):
    with tempfile.TemporaryDirectory() as directory:
        work = Path(directory)
        for name, text in headers.items():
            path = work / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
        (work / "test.c").write_text(test_source)
        executable = work / "test"
        subprocess.run(
            [*CC, "-I", str(work), "-I", str(ROOT / "src"),
             str(work / "test.c"), *(str(ROOT / "src" / s) for s in sources),
             "-o", str(executable)],
            check=True,
        )
        subprocess.run([str(executable)], check=True)


THREADS = """
    #pragma once
    #include <stddef.h>
    typedef int SceUID;
    int sceKernelCreateThread(const char *, int (*)(unsigned, void *),
        int, int, int, int, const void *);
    int sceKernelStartThread(SceUID, unsigned, const void *);
    int sceKernelDeleteThread(SceUID);
    int sceKernelWaitThreadEnd(SceUID, int *, unsigned *);
    int sceKernelExitDeleteThread(int);
    int sceKernelDelayThread(unsigned);
    int sceKernelCreateMutex(const char *, unsigned, int, const void *);
    int sceKernelDeleteMutex(SceUID);
    int sceKernelLockMutex(SceUID, int, unsigned *);
    int sceKernelUnlockMutex(SceUID, int);
"""


class ConfigTests(unittest.TestCase):
    def test_settings_are_parsed_saved_and_reset(self):
        run_c(r"""
            #include "config.h"
            #include "net.h"
            #include "nosleep.h"
            #include <assert.h>
            #include <psp2/io/fcntl.h>
            #include <psp2/io/stat.h>
            #include <stdio.h>
            #include <string.h>

            #define FILE_NAME "ur0:tai/vitacompanion.txt"

            static char file[2048];
            static int file_size = -1, write_limit = 4096, close_result;
            static int open_files, writes;
            static bool ftp = true, cmd = true;
            static nosleep_mode mode = NOSLEEP_ON;

            void net_set_ftp_enabled(bool on) { ftp = on; }
            bool net_is_ftp_enabled(void) { return ftp; }
            bool net_is_ftp_running(void) { return true; }
            void net_set_cmd_enabled(bool on) { cmd = on; }
            bool net_is_cmd_enabled(void) { return cmd; }
            bool net_is_cmd_running(void) { return false; }
            void nosleep_set_mode(nosleep_mode value) { mode = value; }
            nosleep_mode nosleep_get_mode(void) { return mode; }
            const char *nosleep_mode_name(nosleep_mode value)
            { return value == NOSLEEP_ON ? "on" :
                value == NOSLEEP_PLUGGED ? "plugged" : "off"; }
            bool nosleep_parse_mode(const char *name, nosleep_mode *value)
            {
                if (!strcmp(name, "on")) *value = NOSLEEP_ON;
                else if (!strcmp(name, "off")) *value = NOSLEEP_OFF;
                else if (!strcmp(name, "plugged")) *value = NOSLEEP_PLUGGED;
                else return false;
                return true;
            }

            SceUID sceIoOpen(const char *name, int flags, int permissions)
            {
                (void)permissions;
                assert(!strcmp(name, FILE_NAME));
                if (flags & SCE_O_WRONLY)
                {
                    assert(flags & SCE_O_CREAT && flags & SCE_O_TRUNC);
                    file_size = 0;
                }
                else if (file_size < 0)
                    return -5;
                ++open_files;
                return 7;
            }
            int sceIoRead(SceUID fd, void *data, unsigned size)
            {
                assert(fd == 7);
                if ((int)size > file_size) size = file_size;
                memcpy(data, file, size);
                return size;
            }
            int sceIoWrite(SceUID fd, const void *data, unsigned size)
            {
                assert(fd == 7);
                ++writes;
                if ((int)size > write_limit) size = write_limit;
                memcpy(file, data, size);
                file[size] = 0;
                file_size = size;
                return size;
            }
            int sceIoClose(SceUID fd)
            { assert(fd == 7); --open_files; return close_result; }
            int sceIoRemove(const char *name)
            { assert(!strcmp(name, FILE_NAME)); file_size = -1; return 0; }
            int sceIoGetstat(const char *name, SceIoStat *stat)
            { (void)name; (void)stat; return file_size < 0 ? -2 : 0; }

            static void load(const char *text)
            {
                ftp = cmd = true;
                mode = NOSLEEP_ON;
                file_size = strlen(text);
                memcpy(file, text, file_size);
                config_load();
                assert(open_files == 0);
            }
            static const char *command(void (*run)(char **, size_t, char *),
                char *name, char *argument)
            {
                static char response[1024];
                char *arguments[] = {name, argument};
                memset(response, 0, sizeof(response));
                run(arguments, 2, response);
                return response;
            }

            int main(void)
            {
                char big[1500];

                config_load(); /* no file */
                assert(ftp && cmd && mode == NOSLEEP_ON);

                load("ftp=off\ncmd=off\nnosleep=plugged\n");
                assert(!ftp && !cmd && mode == NOSLEEP_PLUGGED);
                /* Edited on Windows, without a last newline. */
                load("# notes\r\n\r\n ftp = off \r\n\tnosleep=\toff");
                assert(!ftp && cmd && mode == NOSLEEP_OFF);
                load("ftp=maybe\nftp\n=off\ncmd=\nFTP=off\nnosleep=1\nother=off\n");
                assert(ftp && cmd && mode == NOSLEEP_ON);
                load("");
                assert(ftp && cmd && mode == NOSLEEP_ON);
                memset(big, 'x', sizeof(big) - 1);
                big[sizeof(big) - 1] = 0;
                memcpy(big, "ftp=off\n", 8);
                load(big);
                assert(!ftp && cmd);

                /* Commands alone never write. */
                writes = 0;
                sceIoRemove(FILE_NAME);
                ftp = cmd = true;
                assert(!strcmp(command(cmd_server, "ftp", "off"),
                    "FTP server disabled.\n") && !ftp && cmd);
                assert(!strcmp(command(cmd_server, "cmd", "off"),
                    "Command server disabled.\n") && !cmd);
                assert(!strcmp(command(cmd_server, "ftp", "status"),
                    "FTP server disabled, running.\n"));
                assert(!strcmp(command(cmd_server, "cmd", "on"),
                    "Command server enabled.\n") && cmd);
                assert(!strcmp(command(cmd_server, "cmd", "status"),
                    "Command server enabled, not running.\n"));
                assert(!strncmp(command(cmd_server, "ftp", "maybe"), "Error", 5));
                assert(writes == 0 && file_size < 0);

                mode = NOSLEEP_PLUGGED;
                assert(!strcmp(command(cmd_config, "config", "status"),
                    "ftp=off\ncmd=on\nnosleep=plugged\n"
                    "No saved settings: defaults are applied at boot.\n"));
                assert(!strcmp(command(cmd_config, "config", "save"),
                    "Settings saved.\n"));
                assert(!strcmp(file, "ftp=off\ncmd=on\nnosleep=plugged\n"));
                ftp = true; cmd = false; mode = NOSLEEP_ON;
                config_load();
                assert(!ftp && cmd && mode == NOSLEEP_PLUGGED);

                write_limit = 3;
                assert(!strncmp(command(cmd_config, "config", "save"), "Error", 5));
                write_limit = 4096;
                close_result = -9;
                assert(!strncmp(command(cmd_config, "config", "save"), "Error", 5));
                close_result = 0;

                command(cmd_config, "config", "reset");
                assert(file_size < 0 && !ftp);
                assert(strncmp(command(cmd_config, "config", "reset"), "Error", 5));
                assert(!strncmp(command(cmd_config, "config", "maybe"), "Error", 5));
                assert(open_files == 0);
                return 0;
            }
        """, ["config.c"], {
            "psp2/io/fcntl.h": """
                #pragma once
                typedef int SceUID;
                #define SCE_O_RDONLY 1
                #define SCE_O_WRONLY 2
                #define SCE_O_CREAT 0x200
                #define SCE_O_TRUNC 0x400
                SceUID sceIoOpen(const char *, int, int);
                int sceIoRead(SceUID, void *, unsigned);
                int sceIoWrite(SceUID, const void *, unsigned);
                int sceIoClose(SceUID);
                int sceIoRemove(const char *);
            """,
            "psp2/io/stat.h": """
                #pragma once
                typedef struct { int st_mode; } SceIoStat;
                int sceIoGetstat(const char *, SceIoStat *);
            """,
        })

    def test_servers_are_toggled_independently_while_connected(self):
        run_c(r"""
            #include "net.h"
            #include <assert.h>
            #include <stdint.h>
            #include <vitasdk.h>

            volatile int run = 1;
            extern volatile int net_connected;
            static unsigned step, reply_delays;
            static int command_online, ftp_online;

            void settings_update(void) {}
            static int get_state(int *state)
            { *state = step == 6 ? 0 : SCE_NETCTL_STATE_CONNECTED; return 0; }
            int taiGetModuleExportFunc(const char *name, uint32_t library,
                uint32_t symbol, uintptr_t *address)
            {
                (void)name; (void)library; (void)symbol;
                *address = (uintptr_t)get_state;
                return 0;
            }
            int cmd_start(void)
            { assert(!command_online); command_online = 1; return 0; }
            void cmd_end(void)
            {
                assert(command_online);
                /* While connected, only once the reply had time to go out. */
                assert(!net_connected || reply_delays == 1);
                command_online = 0;
            }
            int ftpvita_init_existing_network(char *ip, unsigned short *port)
            { (void)ip; (void)port; assert(!ftp_online); ftp_online = 1; return 0; }
            void ftpvita_fini(void) { assert(ftp_online); ftp_online = 0; }
            void ftpvita_set_file_buf_size(unsigned size) { (void)size; }
            int ftpvita_add_device(const char *name) { (void)name; return 1; }

            int sceKernelDelayThread(unsigned duration)
            {
                if (duration != 1000 * 1000)
                {
                    assert(command_online && step == 3);
                    ++reply_delays;
                    return 0;
                }
                assert(net_is_ftp_running() == !!ftp_online);
                assert(net_is_cmd_running() == !!command_online);
                switch (step) {
                case 0: /* Disabled at boot. */
                    assert(command_online && !ftp_online);
                    net_set_ftp_enabled(true); break;
                case 1:
                    assert(command_online && ftp_online);
                    net_set_ftp_enabled(false); break;
                case 2:
                    assert(command_online && !ftp_online);
                    net_set_ftp_enabled(true);
                    net_set_cmd_enabled(false); break;
                case 3: assert(!command_online && ftp_online); break;
                case 4: assert(!command_online && ftp_online); break;
                case 5: assert(!command_online && ftp_online); break;
                case 6: assert(!command_online && !ftp_online); break;
                case 7: /* The network is back: the setting still holds. */
                    assert(!command_online && ftp_online);
                    net_set_cmd_enabled(true); break;
                case 8: assert(command_online && ftp_online); run = 0; break;
                default: assert(0);
                }
                ++step;
                return 0;
            }
            int sceKernelCreateThread(const char *name,
                int (*entry)(unsigned, void *), int priority, int stack,
                int attr, int affinity, const void *option)
            {
                (void)name; (void)entry; (void)priority; (void)stack;
                (void)attr; (void)affinity; (void)option;
                return -1;
            }
            int sceKernelStartThread(int thread, unsigned size, const void *arg)
            { (void)thread; (void)size; (void)arg; return -1; }
            int sceKernelDeleteThread(int thread) { (void)thread; return -1; }

            int main(void)
            {
                net_set_ftp_enabled(false);
                net_thread(0, 0);
                net_end();
                assert(step == 9 && reply_delays == 1);
                assert(!command_online && !ftp_online);
                return 0;
            }
        """, ["net.c"], {
            "vitasdk.h": THREADS + """
                #define SCE_NETCTL_STATE_DISCONNECTED 0
                #define SCE_NETCTL_STATE_CONNECTED 3
            """,
            "taihen.h": """
                #include <stdint.h>
                int taiGetModuleExportFunc(const char *, uint32_t, uint32_t,
                    uintptr_t *);
            """,
            "ftpvita.h": """
                void ftpvita_set_file_buf_size(unsigned);
                int ftpvita_init_existing_network(char *, unsigned short *);
                int ftpvita_add_device(const char *);
                void ftpvita_fini(void);
            """,
        })

    def test_nosleep_follows_external_power_when_plugged(self):
        run_c(r"""
            #include "nosleep.h"
            #include <assert.h>
            #include <psp2/kernel/processmgr.h>
            #include <psp2/kernel/threadmgr.h>
            #include <psp2/power.h>
            #include <string.h>

            volatile int run = 1;
            static int locked, ticks, power, step;
            static int (*thread_entry)(unsigned, void *);

            int sceKernelPowerLock(int type)
            { (void)type; assert(!locked); locked = 1; return 0; }
            int sceKernelPowerUnlock(int type)
            { (void)type; assert(locked); locked = 0; return 0; }
            int sceKernelPowerTick(int type)
            { (void)type; assert(locked); ++ticks; return 0; }
            int scePowerIsPowerOnline(void) { return power; }

            int sceKernelDelayThread(unsigned duration)
            {
                (void)duration;
                switch (step++) {
                case 0: assert(locked); /* On by default. */
                    nosleep_set_mode(NOSLEEP_PLUGGED); assert(!locked); break;
                case 1: assert(!locked); power = 1; break;
                case 2: assert(locked); power = 0; break;
                case 3: assert(!locked); nosleep_set_mode(NOSLEEP_ON);
                    assert(locked); break;
                case 4: assert(locked); power = 1;
                    nosleep_set_mode(NOSLEEP_OFF); assert(!locked); break;
                case 5: assert(!locked); nosleep_set_mode(NOSLEEP_ON);
                    run = 0; break;
                default: assert(0);
                }
                return 0;
            }
            int sceKernelCreateThread(const char *name,
                int (*entry)(unsigned, void *), int priority, int stack,
                int attr, int affinity, const void *option)
            {
                (void)name; (void)priority; (void)stack;
                (void)attr; (void)affinity; (void)option;
                thread_entry = entry;
                return 1;
            }
            int sceKernelStartThread(int t, unsigned s, const void *a)
            { (void)t; (void)s; (void)a; return 0; }
            int sceKernelDeleteThread(int t) { (void)t; return 0; }
            int sceKernelWaitThreadEnd(int t, int *s, unsigned *u)
            { (void)t; (void)s; (void)u; return 0; }
            int sceKernelExitDeleteThread(int s) { return s; }
            int sceKernelCreateMutex(const char *n, unsigned a, int c, const void *o)
            { (void)n; (void)a; (void)c; (void)o; return 2; }
            int sceKernelDeleteMutex(int m) { (void)m; return 0; }
            int sceKernelLockMutex(int m, int c, unsigned *t)
            { (void)m; (void)c; (void)t; return 0; }
            int sceKernelUnlockMutex(int m, int c) { (void)m; (void)c; return 0; }

            int main(void)
            {
                nosleep_mode mode;

                assert(nosleep_start() == 0);
                thread_entry(0, 0);
                assert(!locked && step == 6 && ticks > 0);
                nosleep_end();
                assert(!locked);
                for (mode = NOSLEEP_OFF; mode <= NOSLEEP_PLUGGED; mode++)
                {
                    nosleep_mode parsed = NOSLEEP_OFF;
                    assert(nosleep_parse_mode(nosleep_mode_name(mode), &parsed));
                    assert(parsed == mode);
                }
                assert(!nosleep_parse_mode("status", &mode));
                return 0;
            }
        """, ["nosleep.c"], {
            "psp2/kernel/threadmgr.h": THREADS,
            "psp2/kernel/processmgr.h": """
                #pragma once
                #define SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND 1
                int sceKernelPowerLock(int);
                int sceKernelPowerUnlock(int);
                int sceKernelPowerTick(int);
            """,
            "psp2/power.h": "#pragma once\nint scePowerIsPowerOnline(void);\n",
        })


if __name__ == "__main__":
    unittest.main()
