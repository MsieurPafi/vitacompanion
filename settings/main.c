/*
 * Adds the VitaCompanion page to Settings > System. It uses the approach of
 * HENkaku's settings page: the app builds its pages from XML and keeps their
 * values in the registry, so hook where it loads the first and where it
 * accesses the second.
 *
 * Everything that is not ours goes through. If a hook does not match on a
 * firmware, the page does not appear.
 */
#include "page.h"

#include <psp2/kernel/modulemgr.h>
#include <taihen.h>
#include <vitacompanion_kernel.h>

#define LIBRARY_KERNEL 0xCAE9ACE6
#define LIBRARY_PAF_MISC 0x3D643CE8
#define LIBRARY_PAF_TOPLEVEL 0x4D9A9DD0
#define LIBRARY_REGISTRY 0xC436F916
#define NID_LOAD_START_MODULE 0x2DCC4AFA
#define NID_LOAD_XML_LAYOUT 0x19FE55A8
#define NID_GET_TEXT 0x19CEFDA7
#define NID_GET_KEY_INT 0x16DDF3DC
#define NID_SET_KEY_INT 0xD72EA399
#define NID_GET_KEYS_INFO 0x58421DD1

#define REGISTRY_TYPE_INT 0x00040000
#define LANGUAGE_FRENCH 2

enum
{
    HOOK_LOAD_MODULE,
    HOOK_LOAD_XML,
    HOOK_GET_TEXT,
    HOOK_GET_INT,
    HOOK_SET_INT,
    HOOK_GET_INFO,
    HOOK_COUNT
};

typedef struct
{
    int size;
    const char *name;
    int type;
    int unknown;
} registry_key_info;

static SceUID hooks[HOOK_COUNT] = {-1, -1, -1, -1, -1, -1};
static tai_hook_ref_t refs[HOOK_COUNT];
static char page_buffer[PAGE_SIZE_MAX];

static int load_xml(int a1, const void *xml, int size, int a4)
{
    int new_size = page_add_rows(xml, size, page_buffer, sizeof(page_buffer));

    if (new_size > 0)
    {
        xml = page_buffer;
        size = new_size;
    }
    return TAI_CONTINUE(int, refs[HOOK_LOAD_XML], a1, xml, size, a4);
}

static int get_key_int(const char *category, const char *name, int *value)
{
    if (page_is_ours(category))
    {
        if (name && value)
            *value = page_get_value(name, vitaCompanionKernelGetSettings());
        return 0;
    }
    return TAI_CONTINUE(int, refs[HOOK_GET_INT], category, name, value);
}

static int set_key_int(const char *category, const char *name, int value)
{
    if (page_is_ours(category))
    {
        int mask;
        int bits;

        if (name && page_set_value(name, value, &mask, &bits))
            vitaCompanionKernelRequestSettings(mask, bits);
        return 0;
    }
    return TAI_CONTINUE(int, refs[HOOK_SET_INT], category, name, value);
}

static int get_keys_info(const char *category, registry_key_info *info,
    int count)
{
    if (page_is_ours(category))
    {
        if (info)
            info->type = REGISTRY_TYPE_INT;
        return 0;
    }
    return TAI_CONTINUE(int, refs[HOOK_GET_INFO], category, info, count);
}

static bool is_french(void)
{
    static int language = -1;

    if (language < 0)
        get_key_int("/CONFIG/SYSTEM", "language", &language);
    return language == LANGUAGE_FRENCH;
}

static const uint16_t *get_text(void *plugin, const char **id)
{
    if (id && *id && (*id)[0] == 'v')
    {
        uint32_t address = (uint32_t)vitaCompanionKernelGetAddress(0) << 16 |
            (uint32_t)vitaCompanionKernelGetAddress(1);
        const uint16_t *text = page_text(*id, is_french(),
            vitaCompanionKernelGetSettings(), address);

        if (text)
            return text;
    }
    return TAI_CONTINUE(const uint16_t *, refs[HOOK_GET_TEXT], plugin, id);
}

static bool is_settings_core(const char *path)
{
    static const char name[] = "system_settings_core";
    int i;

    for (; path && *path; path++)
    {
        for (i = 0; name[i] && path[i] == name[i]; i++)
            ;
        if (!name[i])
            return true;
    }
    return false;
}

static void hook(int index, const char *module, uint32_t library, uint32_t nid,
    const void *function)
{
    if (hooks[index] < 0)
        hooks[index] = taiHookFunctionImport(&refs[index], module, library,
            nid, function);
}

static void release(int index)
{
    if (hooks[index] >= 0)
        taiHookRelease(hooks[index], refs[index]);
    hooks[index] = -1;
}

/* The registry comes first and the page last: no page without its values. */
static void hook_settings_core(void)
{
    hook(HOOK_GET_INT, "SceSystemSettingsCore", LIBRARY_REGISTRY,
        NID_GET_KEY_INT, get_key_int);
    hook(HOOK_SET_INT, "SceSystemSettingsCore", LIBRARY_REGISTRY,
        NID_SET_KEY_INT, set_key_int);
    hook(HOOK_GET_INFO, "SceSystemSettingsCore", LIBRARY_REGISTRY,
        NID_GET_KEYS_INFO, get_keys_info);
    hook(HOOK_GET_TEXT, "SceSystemSettingsCore", LIBRARY_PAF_TOPLEVEL,
        NID_GET_TEXT, get_text);
    if (hooks[HOOK_GET_INT] >= 0 && hooks[HOOK_SET_INT] >= 0 &&
        hooks[HOOK_GET_INFO] >= 0 && hooks[HOOK_GET_TEXT] >= 0)
        hook(HOOK_LOAD_XML, "SceSettings", LIBRARY_PAF_MISC,
            NID_LOAD_XML_LAYOUT, load_xml);
}

static SceUID load_start_module(const char *path, SceSize args, void *argp,
    int flags, void *option, int *status)
{
    SceUID result = TAI_CONTINUE(SceUID, refs[HOOK_LOAD_MODULE], path, args,
        argp, flags, option, status);

    if (result >= 0 && is_settings_core(path))
        hook_settings_core();
    return result;
}

int _start(SceSize argc, const void *args)
    __attribute__((weak, alias("module_start")));
int module_start(SceSize argc, const void *args)
{
    (void)argc;
    (void)args;

    if (vitaCompanionKernelGetApiVersion() != VITACOMPANION_KERNEL_ABI_VERSION)
        return SCE_KERNEL_START_NO_RESIDENT;
    hook(HOOK_LOAD_MODULE, "SceSettings", LIBRARY_KERNEL,
        NID_LOAD_START_MODULE, load_start_module);
    return hooks[HOOK_LOAD_MODULE] < 0 ? SCE_KERNEL_START_NO_RESIDENT :
        SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize argc, const void *args)
{
    int i;

    (void)argc;
    (void)args;
    /* The page goes first, then what it needs. */
    release(HOOK_LOAD_XML);
    for (i = 0; i < HOOK_COUNT; i++)
        release(i);
    return SCE_KERNEL_STOP_SUCCESS;
}
