/*
 * Settings that are kept across reboots, in a text file with one "key=value"
 * per line. Commands only change the running state: nothing is written before
 * "config save", so that a reboot undoes a command that cut off the access.
 */
#include "config.h"

#include "net.h"
#include "nosleep.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <stdio.h>
#include <string.h>

#define CONFIG_FILE "ur0:tai/vitacompanion.txt"
#define CONFIG_MAX 512

static bool parse_switch(const char *value, bool *enabled)
{
    if (!strcmp(value, "on"))
        *enabled = true;
    else if (!strcmp(value, "off"))
        *enabled = false;
    else
        return false;
    return true;
}

static char *trim(char *text)
{
    char *end;

    while (*text == ' ' || *text == '\t')
        text++;
    end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t'))
        *--end = '\0';
    return text;
}

/* Lines that make no sense are skipped, and their setting keeps its default. */
static void apply_line(char *line)
{
    char *separator = strchr(line, '=');
    const char *key;
    const char *value;
    nosleep_mode mode;
    bool enabled;

    if (!separator)
        return;
    *separator = '\0';
    key = trim(line);
    value = trim(separator + 1);

    if (!strcmp(key, "ftp") && parse_switch(value, &enabled))
        net_set_ftp_enabled(enabled);
    else if (!strcmp(key, "cmd") && parse_switch(value, &enabled))
        net_set_cmd_enabled(enabled);
    else if (!strcmp(key, "nosleep") && nosleep_parse_mode(value, &mode))
        nosleep_set_mode(mode);
}

void config_load(void)
{
    char text[CONFIG_MAX + 1];
    char *line = text;
    SceUID fd = sceIoOpen(CONFIG_FILE, SCE_O_RDONLY, 0);
    int size;

    if (fd < 0)
        return;
    size = sceIoRead(fd, text, CONFIG_MAX);
    sceIoClose(fd);
    if (size <= 0)
        return;
    text[size] = '\0';

    while (*line)
    {
        char *end = line;
        bool last;

        while (*end && *end != '\r' && *end != '\n')
            end++;
        last = *end == '\0';
        *end = '\0';
        apply_line(line);
        if (last)
            break;
        line = end + 1;
    }
}

static int config_format(char *text, size_t capacity)
{
    return snprintf(text, capacity, "ftp=%s\ncmd=%s\nnosleep=%s\n",
        net_is_ftp_enabled() ? "on" : "off",
        net_is_cmd_enabled() ? "on" : "off",
        nosleep_mode_name(nosleep_get_mode()));
}

static int config_save(void)
{
    char text[CONFIG_MAX];
    int length = config_format(text, sizeof(text));
    SceUID fd = sceIoOpen(CONFIG_FILE,
        SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    int result;
    int closed;

    if (fd < 0)
        return fd;
    result = sceIoWrite(fd, text, length);
    closed = sceIoClose(fd);
    if (result < 0)
        return result;
    if (result != length)
        return -1;
    return closed < 0 ? closed : 0;
}

static bool config_exists(void)
{
    SceIoStat stat;

    return sceIoGetstat(CONFIG_FILE, &stat) >= 0;
}

void cmd_config(char **arg_list, size_t arg_count, char *res_msg)
{
    const char *action = arg_list[1];
    int result = 0;

    (void)arg_count;
    if (!strcmp(action, "status"))
    {
        int length = config_format(res_msg, CONFIG_MAX);

        strcpy(res_msg + length, config_exists() ?
            "Saved settings are applied at boot.\n" :
            "No saved settings: defaults are applied at boot.\n");
        return;
    }

    if (!strcmp(action, "save"))
        result = config_save();
    else if (!strcmp(action, "reset"))
        result = config_exists() ? sceIoRemove(CONFIG_FILE) : 0;
    else
    {
        strcpy(res_msg, "Error: param should be 'save', 'reset' or 'status'\n");
        return;
    }

    if (result < 0)
        snprintf(res_msg, 64, "Error: 0x%08X\n", (unsigned int)result);
    else
        strcpy(res_msg, !strcmp(action, "save") ?
            "Settings saved.\n" :
            "Saved settings removed: defaults are back at the next boot.\n");
}

void cmd_server(char **arg_list, size_t arg_count, char *res_msg)
{
    const bool is_ftp = !strcmp(arg_list[0], "ftp");
    const char *name = is_ftp ? "FTP" : "Command";
    const char *state = arg_list[1];
    bool enabled;

    (void)arg_count;
    if (!strcmp(state, "status"))
    {
        enabled = is_ftp ? net_is_ftp_enabled() : net_is_cmd_enabled();
        snprintf(res_msg, 128, "%s server %s, %s.\n", name,
            enabled ? "enabled" : "disabled",
            (is_ftp ? net_is_ftp_running() : net_is_cmd_running()) ?
                "running" : "not running");
    }
    else if (parse_switch(state, &enabled))
    {
        if (is_ftp)
            net_set_ftp_enabled(enabled);
        else
            net_set_cmd_enabled(enabled);
        snprintf(res_msg, 128, "%s server %s.\n", name,
            enabled ? "enabled" : "disabled");
    }
    else
        strcpy(res_msg, "Error: param should be 'on', 'off' or 'status'\n");
}
