/* Host stand-in for src/arch/riscv/inc/arch/cpu.h: cpu() normally returns the fixed per-cpu
 * virtual address BAO_CPU_BASE set up by the hypervisor's page tables; on the host the fuzz
 * harness owns the struct cpu and points fuzz_cur_cpu at it. */
#ifndef __ARCH_CPU_H__
#define __ARCH_CPU_H__
#include <bao.h>
#define CPU_HAS_EXTENSION(EXT) (DEFINED(EXT))
extern cpuid_t CPU_MASTER;
struct cpu_arch {
#if (IRQC == PLIC)
    unsigned plic_cntxt;
#else
    EMPTY_STRUCT_FIELDS
#endif
};
extern struct cpu* fuzz_cur_cpu;
static inline struct cpu* cpu(void)
{
    return fuzz_cur_cpu;
}
#endif
