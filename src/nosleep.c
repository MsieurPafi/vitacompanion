#include "nosleep.h"

#include "log.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stdbool.h>
#include <string.h>

extern volatile int run;

static SceUID nosleep_thid = -1;
static SceUID nosleep_mtx = -1;
static volatile nosleep_mode mode = NOSLEEP_ON;
static volatile bool nosleep_locked = false;

static void nosleep_lock(void)
{
    if (nosleep_mtx >= 0)
        sceKernelLockMutex(nosleep_mtx, 1, NULL);

    if (!nosleep_locked)
    {
        int ret = sceKernelPowerLock(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
        LOG("sceKernelPowerLock: 0x%08X\n", ret);

        if (ret >= 0)
            nosleep_locked = true;
    }

    if (nosleep_mtx >= 0)
        sceKernelUnlockMutex(nosleep_mtx, 1);
}

static void nosleep_unlock(void)
{
    if (nosleep_mtx >= 0)
        sceKernelLockMutex(nosleep_mtx, 1, NULL);

    if (nosleep_locked)
    {
        int ret = sceKernelPowerUnlock(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
        LOG("sceKernelPowerUnlock: 0x%08X\n", ret);

        if (ret >= 0)
            nosleep_locked = false;
    }

    if (nosleep_mtx >= 0)
        sceKernelUnlockMutex(nosleep_mtx, 1);
}

static void nosleep_apply(void)
{
    if (mode == NOSLEEP_ON ||
        (mode == NOSLEEP_PLUGGED && scePowerIsPowerOnline()))
    {
        nosleep_lock();
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
    }
    else
    {
        nosleep_unlock();
    }
}

static int nosleep_thread(unsigned int args, void *argp)
{
    (void)args;
    (void)argp;

    while (run)
    {
        nosleep_apply();
        sceKernelDelayThread(1000 * 1000);
    }

    nosleep_unlock();
    sceKernelExitDeleteThread(0);
    return 0;
}

int nosleep_start(void)
{
    int result;

    if (nosleep_thid >= 0)
        return -1;

    mode = NOSLEEP_ON;
    nosleep_mtx = sceKernelCreateMutex(
        "vitacompanion_nosleep_mutex", 0, 0, NULL);
    if (nosleep_mtx < 0)
        return nosleep_mtx;

    nosleep_thid = sceKernelCreateThread("vitacompanion_nosleep_thread", nosleep_thread, 0x40, 0x1000, 0, 0, NULL);
    if (nosleep_thid < 0)
    {
        result = nosleep_thid;
        sceKernelDeleteMutex(nosleep_mtx);
        nosleep_mtx = -1;
        return result;
    }

    result = sceKernelStartThread(nosleep_thid, 0, NULL);
    if (result < 0)
    {
        sceKernelDeleteThread(nosleep_thid);
        sceKernelDeleteMutex(nosleep_mtx);
        nosleep_thid = -1;
        nosleep_mtx = -1;
        return result;
    }

    return 0;
}

void nosleep_end(void)
{
    nosleep_set_mode(NOSLEEP_OFF);

    if (nosleep_thid >= 0)
    {
        sceKernelWaitThreadEnd(nosleep_thid, NULL, NULL);
        nosleep_thid = -1;
    }

    if (nosleep_mtx >= 0)
    {
        sceKernelDeleteMutex(nosleep_mtx);
        nosleep_mtx = -1;
    }
}

void nosleep_set_mode(nosleep_mode new_mode)
{
    mode = new_mode;
    nosleep_apply();
}

nosleep_mode nosleep_get_mode(void)
{
    return mode;
}

const char *nosleep_mode_name(nosleep_mode value)
{
    return value == NOSLEEP_ON ? "on" :
        value == NOSLEEP_PLUGGED ? "plugged" : "off";
}

bool nosleep_parse_mode(const char *name, nosleep_mode *value)
{
    if (!strcmp(name, "on"))
        *value = NOSLEEP_ON;
    else if (!strcmp(name, "off"))
        *value = NOSLEEP_OFF;
    else if (!strcmp(name, "plugged"))
        *value = NOSLEEP_PLUGGED;
    else
        return false;
    return true;
}
