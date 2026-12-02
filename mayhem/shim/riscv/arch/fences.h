/* Host stand-in for src/arch/riscv/inc/arch/fences.h. */
#ifndef __FENCES_ARCH_H__
#define __FENCES_ARCH_H__
static inline void fence_ord_write(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_ord_read(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync_write(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync_read(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_sync(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
static inline void fence_ord(void) { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
#endif
