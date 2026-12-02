/* Shared fake RISC-V hypervisor environment for the host-compiled vAPLIC/vPLIC harnesses:
 * one VM with FUZZ_VCPUS vcpus, each pinned to its own physical struct cpu. The VM is built
 * the way vm_init leaves it (emul lists initialised, vcpus/cpus set), then the irqc's own init
 * registers the MMIO handlers that the harness looks up with vm_emul_get_mem(). */
#ifndef FUZZ_RISCV_ENV_H
#define FUZZ_RISCV_ENV_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vm.h>
#include <cpu.h>

#define FUZZ_VCPUS 4 /* physical cpus = total vcpus */
#define FUZZ_MAX_VMS 2

struct cpu* fuzz_cur_cpu;
cpuid_t CPU_MASTER = 0;
struct platform platform = { .cpu_num = PLAT_CPU_NUM };

static struct cpu* fuzz_cpus[FUZZ_VCPUS];
static struct vm fuzz_vms[FUZZ_MAX_VMS];
static struct vcpu fuzz_vcpus[FUZZ_VCPUS];
#define fuzz_vm (fuzz_vms[0])

static void fuzz_env_alloc(void)
{
    for (size_t i = 0; i < FUZZ_VCPUS; i++) {
        if (fuzz_cpus[i] == NULL) {
            fuzz_cpus[i] = aligned_alloc(PAGE_SIZE, sizeof(struct cpu));
        }
    }
}

/* Reset all VM/vcpu/cpu state so each input starts from the same freshly-initialised VMs.
 * VM k gets the next ncpus[k] physical cpus, its master being the first of them. */
static void fuzz_env_reset_vms(size_t nvms, const size_t* ncpus)
{
    fuzz_env_alloc();
    memset(fuzz_vms, 0, sizeof(fuzz_vms));
    memset(fuzz_vcpus, 0, sizeof(fuzz_vcpus));
    size_t pc = 0;
    for (size_t v = 0; v < nvms; v++) {
        struct vm* vm = &fuzz_vms[v];
        vm->id = (vmid_t)v;
        vm->master = (cpuid_t)pc;
        vm->cpu_num = ncpus[v];
        vm->vcpus = &fuzz_vcpus[pc];
        list_init(&vm->emul_mem_list);
        list_init(&vm->emul_reg_list);
        for (size_t i = 0; i < ncpus[v]; i++, pc++) {
            struct cpu* c = fuzz_cpus[pc];
            c->id = (cpuid_t)pc;
            c->handling_msgs = false;
            c->vcpu = &fuzz_vcpus[pc];
            vm->cpus |= 1UL << pc;
            fuzz_vcpus[pc].id = (vcpuid_t)i;
            fuzz_vcpus[pc].phys_id = (cpuid_t)pc;
            fuzz_vcpus[pc].active = true;
            fuzz_vcpus[pc].vm = vm;
            fuzz_vcpus[pc].arch.hart_id = (vcpuid_t)i;
        }
    }
    fuzz_cur_cpu = fuzz_cpus[0];
}

static void fuzz_env_reset(void)
{
    const size_t n = FUZZ_VCPUS;
    fuzz_env_reset_vms(1, &n);
}

static void fuzz_env_switch_cpu(size_t i)
{
    fuzz_cur_cpu = fuzz_cpus[i % FUZZ_VCPUS];
}

/* One guest load/store as the trap handler would decode it: look the address up in the VM's
 * registered emulation regions and call the handler, with the store value in a guest register.
 * Returns the loaded register value (0 for stores), or -1 if no handler claims the address. */
static long fuzz_mmio(vaddr_t addr, bool write, size_t width, unsigned long reg, unsigned long val,
    bool* handled)
{
    struct vcpu* vcpu = cpu()->vcpu;
    emul_handler_t h = vm_emul_get_mem(vcpu->vm, addr);
    *handled = false;
    if (h == NULL) {
        return -1;
    }
    struct emul_access acc;
    memset(&acc, 0, sizeof(acc));
    acc.addr = addr;
    acc.write = write;
    acc.width = width;
    acc.reg = reg;
    acc.reg_width = 8;
    vcpu_writereg(vcpu, reg, write ? val : 0xdeadbeefUL);
    *handled = h(&acc);
    return (long)vcpu_readreg(vcpu, reg);
}

/* The irqc emulation's IPIs (built with cpu_send_msg renamed to fuzz_irqc_cpu_send_msg, see
 * build.sh) only ask another hart to refresh its interrupt line. They are dropped: the harness
 * lets the input switch the current cpu instead, which is how a hart observes the shared state. */
#ifndef FUZZ_ROUTE_IRQC_MSGS
void fuzz_irqc_cpu_send_msg(cpuid_t cpu_id, struct cpu_msg* msg)
{
    (void)cpu_id;
    (void)msg;
}
#endif
#endif
