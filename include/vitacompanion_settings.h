#pragma once

/*
 * Settings that the page in the Settings app shares with the plugin in
 * SceShell, through the kernel module. The low bits can be changed, the others
 * are only a status.
 */
#define VITACOMPANION_SETTING_FTP 0x0001
#define VITACOMPANION_SETTING_CMD 0x0002
#define VITACOMPANION_SETTING_NOSLEEP 0x000C /* nosleep_mode */
#define VITACOMPANION_SETTING_NOSLEEP_SHIFT 2
#define VITACOMPANION_SETTING_USB 0x0010
#define VITACOMPANION_SETTING_USB_BOOT 0x0020
#define VITACOMPANION_SETTING_ALL 0x003F

#define VITACOMPANION_STATUS_FTP 0x0100
#define VITACOMPANION_STATUS_CMD 0x0200
#define VITACOMPANION_STATUS_USB 0x0400
/* The plugin in SceShell is loaded. */
#define VITACOMPANION_STATUS_ALIVE 0x0800
