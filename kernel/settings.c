/*
 * Mailbox between the Settings app and the plugin in SceShell. Every function
 * only does atomic accesses, without a kernel call.
 */
#include <vitacompanion_kernel.h>
#include <vitacompanion_settings.h>

#define REQUEST_MASK_SHIFT 16

static uint32_t state;
static uint32_t request; /* values, with the mask of what changes above */
static uint32_t address;

/* What was requested counts as done, so that a page that is opened again
 * before the plugin took the request does not show the old value. */
int vitaCompanionKernelGetSettings(void)
{
    uint32_t current = __atomic_load_n(&state, __ATOMIC_SEQ_CST);
    uint32_t pending = __atomic_load_n(&request, __ATOMIC_SEQ_CST);
    uint32_t mask = pending >> REQUEST_MASK_SHIFT;

    return (int)((current & ~mask) | (pending & mask));
}

/* IPv4, first byte in the high bits. 0 without a network. In two halves: a
 * result with its highest bit set looks like an error code, and comes out of
 * the system call without bit 30 (192.168.1.66 became 128.168.1.66). */
int vitaCompanionKernelGetAddress(int low_half)
{
    uint32_t current = __atomic_load_n(&address, __ATOMIC_SEQ_CST);

    return (int)(low_half ? current & 0xFFFF : current >> 16);
}

int vitaCompanionKernelRequestSettings(int mask, int value)
{
    uint32_t old = __atomic_load_n(&request, __ATOMIC_SEQ_CST);
    uint32_t bits = (uint32_t)mask;
    uint32_t next;

    if (bits == 0 || (bits & ~VITACOMPANION_SETTING_ALL) != 0)
        return -1;
    if (!(__atomic_load_n(&state, __ATOMIC_SEQ_CST) &
            VITACOMPANION_STATUS_ALIVE))
        return -1;
    do
        next = (old & ~bits) | (bits << REQUEST_MASK_SHIFT) |
            ((uint32_t)value & bits);
    while (!__atomic_compare_exchange_n(&request, &old, next, 0,
        __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST));
    return 0;
}

/* Returns the values, with the mask of what changes in the high 16 bits. */
int vitaCompanionKernelTakeSettings(void)
{
    return (int)__atomic_exchange_n(&request, 0, __ATOMIC_SEQ_CST);
}

int vitaCompanionKernelPublishSettings(int new_state, uint32_t new_address)
{
    __atomic_store_n(&address, new_address, __ATOMIC_SEQ_CST);
    __atomic_store_n(&state, (uint32_t)new_state & 0xFFFF, __ATOMIC_SEQ_CST);
    return 0;
}
