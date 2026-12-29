/* What the page shows. Nothing here calls the system. */
#include "page.h"

#include <stddef.h>
#include <vitacompanion_settings.h>

#ifndef FTP_PORT
#define FTP_PORT 1337
#endif
#ifndef CMD_PORT
#define CMD_PORT 1338
#endif

#define LIST_OPEN "<setting_list"
#define LIST_CLOSE "</setting_list>"
#define ICON " icon=\"tex_spanner\""
#define SWITCH(name)                                                     \
    "<toggle_switch id=\"vc_" name "\" title=\"vc_t_" name "\"" ICON     \
    " hint=\"vc_h_" name "\" key=\"" PAGE_CATEGORY "/" name "\"/>"

static const char rows[] =
    "<setting_list id=\"vitacompanion_settings\" title=\"vc_t_page\"" ICON ">"
    SWITCH("ftp")
    SWITCH("cmd")
    SWITCH("usb")
    SWITCH("usb_boot")
    "<list id=\"vc_nosleep\" title=\"vc_t_nosleep\"" ICON
    " hint=\"vc_h_nosleep\" key=\"" PAGE_CATEGORY "/nosleep\">"
    "<list_item id=\"vc_i_off\" title=\"vc_i_off\" value=\"0\"/>"
    "<list_item id=\"vc_i_on\" title=\"vc_i_on\" value=\"1\"/>"
    "<list_item id=\"vc_i_plugged\" title=\"vc_i_plugged\" value=\"2\"/>"
    "</list>"
    "<label id=\"vc_wifi\" title=\"vc_t_wifi\" description=\"vc_d_wifi\"/>"
    "<label id=\"vc_cable\" title=\"vc_t_cable\" description=\"vc_d_cable\"/>"
    LIST_CLOSE;

static const struct
{
    const char *id;
    const uint16_t *english;
    const uint16_t *french;
} texts[] = {
    {"vc_t_page", u"VitaCompanion", u"VitaCompanion"},
    {"vc_t_ftp", u"FTP Server", u"Serveur FTP"},
    {"vc_h_ftp",
        u"Lets a computer on the same network read and change the files of this console. There is no password.",
        u"Permet à un ordinateur du même réseau de lire et modifier les fichiers de cette console. Il n'y a pas de mot de passe."},
    {"vc_t_cmd", u"Command Server", u"Serveur de commandes"},
    {"vc_h_cmd",
        u"Lets a computer on the same network control this console, for example to launch or close an app.",
        u"Permet à un ordinateur du même réseau de commander cette console, par exemple pour lancer ou fermer une application."},
    {"vc_t_usb", u"USB Connection", u"Connexion USB"},
    {"vc_h_usb",
        u"Send files and commands through the USB cable. The usual USB connection and the USB mode of other homebrews do not work while this is on.",
        u"Envoie les fichiers et les commandes par le câble USB. La connexion USB habituelle et le mode USB des autres homebrews ne marchent pas en même temps."},
    {"vc_t_usb_boot", u"USB Connection at Startup", u"Connexion USB au démarrage"},
    {"vc_h_usb_boot",
        u"Turns on the USB connection 15 seconds after each startup.",
        u"Active la connexion USB 15 secondes après chaque démarrage."},
    {"vc_t_nosleep", u"Keep Awake", u"Garder éveillée"},
    {"vc_h_nosleep",
        u"Prevents the console from entering standby mode by itself.",
        u"Empêche la console de se mettre en veille toute seule."},
    {"vc_i_off", u"Never", u"Jamais"},
    {"vc_i_on", u"Always", u"Toujours"},
    {"vc_i_plugged", u"When Plugged In", u"Si elle est branchée"},
    {"vc_t_wifi", u"Network", u"Réseau"},
    {"vc_t_cable", u"USB", u"USB"},
};

static bool equals(const char *a, const char *b)
{
    while (*a && *a == *b)
    {
        a++;
        b++;
    }
    return *a == *b;
}

static bool starts_with(const char *text, const char *end, const char *prefix)
{
    for (; *prefix; text++, prefix++)
        if (text >= end || *text != *prefix)
            return false;
    return true;
}

static const char *find(const char *text, const char *end, const char *needle)
{
    for (; text < end; text++)
        if (starts_with(text, end, needle))
            return text;
    return NULL;
}

/* Where the System list ends, past the lists that it contains. */
static const char *system_list_end(const char *page, const char *end)
{
    const char *at = find(page, end, LIST_OPEN " id=\"id_system\"");
    int depth = 0;

    for (; at && at < end; at++)
    {
        if (starts_with(at, end, LIST_OPEN))
            depth++;
        else if (starts_with(at, end, LIST_CLOSE) && --depth == 0)
            return at;
    }
    return NULL;
}

int page_add_rows(const char *page, int size, char *output, int capacity)
{
    const int added = sizeof(rows) - 1;
    const char *end;
    const char *at;
    int used = 0;
    int i;

    if (!page || size <= 0 || size > capacity - added)
        return 0;
    end = page + size;
    if (!find(page, end, "plugin=\"console_info_plugin\"") ||
        find(page, end, "vitacompanion_settings"))
        return 0;
    at = system_list_end(page, end);
    if (!at)
        return 0;

    while (page < at)
        output[used++] = *page++;
    for (i = 0; i < added; i++)
        output[used++] = rows[i];
    while (page < end)
        output[used++] = *page++;
    return used;
}

static uint16_t *append(uint16_t *out, const uint16_t *text)
{
    while (*text)
        *out++ = *text++;
    *out = 0;
    return out;
}

static uint16_t *append_number(uint16_t *out, unsigned int number)
{
    uint16_t digits[10];
    int count = 0;

    do
        digits[count++] = '0' + number % 10;
    while ((number /= 10) != 0);
    while (count > 0)
        *out++ = digits[--count];
    *out = 0;
    return out;
}

static const uint16_t *network_text(bool french, int state, uint32_t address)
{
    static uint16_t text[96];
    uint16_t *out = text;
    int shift;

    if (!(state & VITACOMPANION_STATUS_ALIVE))
        return french ? u"VitaCompanion n'est pas chargé." :
            u"VitaCompanion is not loaded.";
    if (address == 0)
        return french ? u"Non connecté" : u"Not connected";

    for (shift = 24; shift >= 0; shift -= 8)
    {
        out = append_number(out, address >> shift & 255);
        if (shift > 0)
            out = append(out, u".");
    }
    if (state & VITACOMPANION_STATUS_FTP)
        out = append_number(append(out, u", FTP: "), FTP_PORT);
    if (state & VITACOMPANION_STATUS_CMD)
        out = append_number(append(out, french ? u", commandes : " :
            u", commands: "), CMD_PORT);
    return text;
}

static const uint16_t *cable_text(bool french, int state)
{
    if (!(state & VITACOMPANION_SETTING_USB))
        return french ? u"Désactivé" : u"Off";
    if (!(state & VITACOMPANION_STATUS_USB))
        return french ? u"Activé, aucun ordinateur" : u"On, no computer";
    return french ? u"Activé, ordinateur connecté" :
        u"On, connected to a computer";
}

const uint16_t *page_text(const char *id, bool french, int state,
    uint32_t address)
{
    unsigned int i;

    /* Quickly: this sees every text of the app. */
    if (id[0] != 'v' || id[1] != 'c' || id[2] != '_')
        return NULL;
    if (equals(id, "vc_d_wifi"))
        return network_text(french, state, address);
    if (equals(id, "vc_d_cable"))
        return cable_text(french, state);
    for (i = 0; i < sizeof(texts) / sizeof(texts[0]); i++)
        if (equals(id, texts[i].id))
            return french ? texts[i].french : texts[i].english;
    return NULL;
}

bool page_is_ours(const char *category)
{
    return category && equals(category, PAGE_CATEGORY);
}

static int switch_mask(const char *key)
{
    if (equals(key, "ftp"))
        return VITACOMPANION_SETTING_FTP;
    if (equals(key, "cmd"))
        return VITACOMPANION_SETTING_CMD;
    if (equals(key, "usb"))
        return VITACOMPANION_SETTING_USB;
    if (equals(key, "usb_boot"))
        return VITACOMPANION_SETTING_USB_BOOT;
    return 0;
}

int page_get_value(const char *key, int state)
{
    if (equals(key, "nosleep"))
        return (state & VITACOMPANION_SETTING_NOSLEEP) >>
            VITACOMPANION_SETTING_NOSLEEP_SHIFT;
    return (state & switch_mask(key)) != 0;
}

bool page_set_value(const char *key, int value, int *mask, int *bits)
{
    if (equals(key, "nosleep"))
    {
        if (value < 0 || value > 2)
            return false;
        *mask = VITACOMPANION_SETTING_NOSLEEP;
        *bits = value << VITACOMPANION_SETTING_NOSLEEP_SHIFT;
        return true;
    }
    *mask = switch_mask(key);
    *bits = value ? *mask : 0;
    return *mask != 0;
}
