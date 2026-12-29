#pragma once

#include <stdbool.h>

typedef enum
{
    NOSLEEP_OFF,
    NOSLEEP_ON,
    NOSLEEP_PLUGGED /* only while the console has external power */
} nosleep_mode;

int nosleep_start(void);
void nosleep_end(void);
void nosleep_set_mode(nosleep_mode mode);
nosleep_mode nosleep_get_mode(void);
const char *nosleep_mode_name(nosleep_mode mode);
bool nosleep_parse_mode(const char *name, nosleep_mode *mode);
