#pragma once

#include <stdbool.h>

int net_start(void);
void net_end();
int net_thread(unsigned int args, void *argp);

/* The network thread starts or stops the server within about a second. */
void net_set_ftp_enabled(bool enabled);
bool net_is_ftp_enabled(void);
bool net_is_ftp_running(void);
void net_set_cmd_enabled(bool enabled);
bool net_is_cmd_enabled(void);
bool net_is_cmd_running(void);
