#include "settings.h"

#include "config.h"
#include "log.h"
#include "net.h"
#include "nosleep.h"
#include "usb.h"

#include <psp2/net/netctl.h>
#include <stdint.h>
#include <vitacompanion_kernel.h>
#include <vitacompanion_settings.h>

extern volatile int net_connected;

static uint32_t parse_address(const char *text)
{
    uint32_t address = 0;
    uint32_t part = 0;
    int dots = 0;

    for (; *text; text++)
    {
        if (*text == '.')
        {
            address = address << 8 | part;
            part = 0;
            dots++;
        }
        else if (*text >= '0' && *text <= '9')
            part = part * 10 + (*text - '0');
        else
            return 0;
        if (part > 255)
            return 0;
    }
    return dots == 3 ? address << 8 | part : 0;
}

static uint32_t current_address(void)
{
    static uint32_t address;

    if (!net_connected)
        address = 0;
    else if (address == 0)
    {
        SceNetCtlInfo info;

        if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0)
            address = parse_address(info.ip_address);
    }
    return address;
}

static int current_state(void)
{
    int usb = vitaCompanionKernelUsbState();
    int state = VITACOMPANION_STATUS_ALIVE |
        nosleep_get_mode() << VITACOMPANION_SETTING_NOSLEEP_SHIFT;

    if (net_is_ftp_enabled())
        state |= VITACOMPANION_SETTING_FTP;
    if (net_is_cmd_enabled())
        state |= VITACOMPANION_SETTING_CMD;
    if (usb & VITACOMPANION_USB_ACTIVE)
        state |= VITACOMPANION_SETTING_USB;
    if (usb_is_auto())
        state |= VITACOMPANION_SETTING_USB_BOOT;
    if (net_is_ftp_running())
        state |= VITACOMPANION_STATUS_FTP;
    if (net_is_cmd_running())
        state |= VITACOMPANION_STATUS_CMD;
    if (usb & VITACOMPANION_USB_CONNECTED)
        state |= VITACOMPANION_STATUS_USB;
    return state;
}

static void apply(int request)
{
    int mask = request >> 16;

    if (mask & VITACOMPANION_SETTING_FTP)
        net_set_ftp_enabled((request & VITACOMPANION_SETTING_FTP) != 0);
    if (mask & VITACOMPANION_SETTING_CMD)
        net_set_cmd_enabled((request & VITACOMPANION_SETTING_CMD) != 0);
    if (mask & VITACOMPANION_SETTING_NOSLEEP)
    {
        int mode = (request & VITACOMPANION_SETTING_NOSLEEP) >>
            VITACOMPANION_SETTING_NOSLEEP_SHIFT;

        if (mode <= NOSLEEP_PLUGGED)
            nosleep_set_mode(mode);
    }
    if (mask & VITACOMPANION_SETTING_USB_BOOT)
        usb_set_auto((request & VITACOMPANION_SETTING_USB_BOOT) != 0);
    if (mask & VITACOMPANION_SETTING_USB)
    {
        if (request & VITACOMPANION_SETTING_USB)
            vitaCompanionKernelUsbStart();
        else
            vitaCompanionKernelUsbStop();
    }

    /* Unlike a command, a change in the Settings app is meant to last. */
    if (mask & (VITACOMPANION_SETTING_FTP | VITACOMPANION_SETTING_CMD |
            VITACOMPANION_SETTING_NOSLEEP))
    {
        int result = config_save();

        LOG("settings saved: 0x%08X\n", result);
        (void)result;
    }
}

void settings_update(void)
{
    int request = vitaCompanionKernelTakeSettings();

    if (request)
        apply(request);
    vitaCompanionKernelPublishSettings(current_state(), current_address());
}

void settings_end(void)
{
    vitaCompanionKernelPublishSettings(0, 0);
    vitaCompanionKernelTakeSettings();
}
