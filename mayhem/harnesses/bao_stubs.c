/* Link stubs for hypervisor services the fuzzed handlers do not reach on the host. They are
 * referenced only by VM/CPU bring-up code (vm_init, vcpu_run, memory mapping, IOMMU, console
 * hardware) that the harnesses replace with a pre-built fake VM; reaching one aborts loudly
 * so a harness gap can never pass silently. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Weak, so a harness that links the real implementation (e.g. remio.c) overrides the stub. */
#define UNREACHED(name)                                             \
    void name(void);                                                \
    __attribute__((weak)) void name(void)                           \
    {                                                               \
        fprintf(stderr, "fuzz stub " #name " reached unexpectedly\n"); \
        abort();                                                    \
    }

unsigned long COLOR_NUM = 1;
/* referenced by gic_init (physical GIC bring-up), which the harnesses do not run */
__attribute__((weak)) char cpu_glb_sync[64];

/* What Bao's ERROR() (print, then spin forever: the cpu is halted) becomes on the host. The
 * libFuzzer targets abort, so a reachable panic is reported with a backtrace; the file-input
 * trap target overrides this to end the run, since the guest can legitimately trigger the panic. */
__attribute__((weak)) void fuzz_on_bao_error(void)
{
    abort();
}

/* Bao's console: forward to stderr. ERROR() spins forever after printing (a hypervisor hang);
 * abort instead so the hang is reported with a backtrace rather than as a timeout. */
void console_printk(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    if (strncmp(fmt, "BAO ERROR", 9) == 0) {
        fuzz_on_bao_error();
    }
}


UNREACHED(cache_flush_range)
UNREACHED(cpu_msg_handler)
UNREACHED(fuzz_ipc_cpu_send_msg)
UNREACHED(fuzz_psci_cpu_send_msg)
UNREACHED(cpu_powerdown_wakeup)
UNREACHED(interrupts_cpu_enable)
UNREACHED(interrupts_reserve)
UNREACHED(vm_arch_profile_init)
UNREACHED(cpu_send_msg)
UNREACHED(mem_alloc_ppages)
UNREACHED(cpu_powerdown)
UNREACHED(cpu_standby)
UNREACHED(interrupts_handle)
UNREACHED(interrupts_vm_assign)
UNREACHED(io_vm_add_device)
UNREACHED(io_vm_init)
UNREACHED(mem_alloc_map)
UNREACHED(mem_alloc_map_dev)
UNREACHED(mem_map_cpy)
UNREACHED(mem_map_reclr)
UNREACHED(mem_translate)
UNREACHED(mem_unmap)
UNREACHED(remio_assign_vm_cpus)
UNREACHED(remio_mmio_emul_handler)
UNREACHED(shmem_get)
UNREACHED(vcpu_arch_entry)
UNREACHED(vm_mem_prot_init)
