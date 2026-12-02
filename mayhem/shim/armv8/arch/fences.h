/* Host stand-in for src/arch/armv8/inc/arch/fences.h (dmb/dsb). */
#ifndef __FENCES_ARCH_H__
#define __FENCES_ARCH_H__
#include <bao.h>
static inline void fence_ord_write(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_ord_read(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync_write(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync_read(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_ord(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
#define DMB(shdmn) __atomic_thread_fence(__ATOMIC_SEQ_CST)
#define DSB(shdmn) __atomic_thread_fence(__ATOMIC_SEQ_CST)
#define ISB()      __atomic_thread_fence(__ATOMIC_SEQ_CST)
#endif
