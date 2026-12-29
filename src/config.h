#pragma once

#include <stdbool.h>
#include <stddef.h>

/* Applies the saved settings, if any. */
void config_load(void);
/* Saves the current settings. Negative on error. */
int config_save(void);
void cmd_config(char **arg_list, size_t arg_count, char *res_msg);
/* Both "ftp" and "cmd". */
void cmd_server(char **arg_list, size_t arg_count, char *res_msg);
