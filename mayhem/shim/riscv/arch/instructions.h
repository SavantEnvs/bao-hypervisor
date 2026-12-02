/* Host stand-in for src/arch/riscv/inc/arch/instructions.h: hlvx.hu (a hypervisor load of a
 * 16-bit halfword from guest memory with execute permission) reads the harness's fake guest
 * memory instead. */
#ifndef ARCH_INSTRUCTIONS_H
#define ARCH_INSTRUCTIONS_H
#include <bao.h>
uint16_t fuzz_guest_read16(uintptr_t addr);
static inline uint64_t hlvxhu(uintptr_t addr)
{
    return fuzz_guest_read16(addr);
}
#endif
