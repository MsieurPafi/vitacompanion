#pragma once

#include <stdbool.h>
#include <stddef.h>

int usb_start(void);
void usb_end(void);
/* Whether the connection starts at boot. */
bool usb_is_auto(void);
int usb_set_auto(bool enabled);
void cmd_usb(char **arg_list, size_t arg_count, char *res_msg);
