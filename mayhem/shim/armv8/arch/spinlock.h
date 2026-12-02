/* Host stand-in for src/arch/armv8/aarch64/inc/arch/spinlock.h (ldaxr/stxr inline asm). Same layout; the
 * fuzz harness is single-threaded, so the lock only tracks ticket/next like the real one. */
#ifndef __ARCH_SPINLOCK__
#define __ARCH_SPINLOCK__
#include <bao.h>
typedef struct {
    uint32_t ticket;
    uint32_t next;
} spinlock_t;
static const spinlock_t SPINLOCK_INITVAL = { 0, 0 };
static inline void spin_lock(spinlock_t* lock)
{
    lock->next++;
}
static inline void spin_unlock(spinlock_t* lock)
{
    lock->ticket++;
}
#endif
