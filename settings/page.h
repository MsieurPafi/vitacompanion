#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The rows are added to Settings > System. The original page is about 5 KiB. */
#define PAGE_SIZE_MAX (32 * 1024)
#define PAGE_CATEGORY "/CONFIG/VITACOMPANION"

/* Copies the page with our rows into output. Returns its size, or 0 to leave
 * the page alone: it is another one, or it does not look as expected. */
int page_add_rows(const char *page, int size, char *output, int capacity);

/* NULL if the text is not ours. */
const uint16_t *page_text(const char *id, bool french, int state,
    uint32_t address);

/* Between the keys of the rows and the settings of the kernel module. */
bool page_is_ours(const char *category);
int page_get_value(const char *key, int state);
bool page_set_value(const char *key, int value, int *mask, int *bits);
