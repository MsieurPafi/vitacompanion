#pragma once

/* Applies what the page in the Settings app asked for, and tells it the
 * current state. The network thread calls this every second. */
void settings_update(void);
void settings_end(void);
