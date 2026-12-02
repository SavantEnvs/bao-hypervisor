/* ARMv8 GICv3 environment shared by fuzz_vgicv3.c and selftest_vgicv3.c (see fuzz_vgicv3.c). */
#ifndef FUZZ_VGIC_ENV_H
#define FUZZ_VGIC_ENV_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vm.h>
#include <cpu.h>
#include <platform.h>
#include <arch/vgic.h>
#include <arch/gic.h>
#include <arch/gicv3.h>
#include <arch/sysregs.h>

#define NCPU      4
#define GICD_BASE 0x8000000UL
#define GICR_BASE 0x80a0000UL

struct cpu* fuzz_cur_cpu;
cpuid_t CPU_MASTER = 0;
struct platform platform = { .cpu_num = PLAT_CPU_NUM };

/* src/arch/armv8/cpu.c is not host-buildable (cpu_arch_standby rewinds sp with inline asm);
 * this is its one-line cpu_id_to_mpidr, over the real platform_arch_cpuid_to_mpidr. */
unsigned long cpu_id_to_mpidr(cpuid_t id)
{
    return platform_arch_cpuid_to_mpidr(&platform, id);
}

static struct cpu* cpus[NCPU];
static struct vm vm;
static struct vcpu vcpus[NCPU];
static struct gicd_hw* fake_gicd;
static struct gicr_hw* fake_gicr;
static void* vgic_ints; /* what mem_alloc_page() hands vgic_init for the SPI state */

void* mem_alloc_page(size_t num_pages, as_sec_t sec, bool phys_aligned)
{
    (void)sec;
    (void)phys_aligned;
    if (num_pages * PAGE_SIZE > 64 * PAGE_SIZE) {
        return NULL;
    }
    return vgic_ints;
}

extern cpu_msg_handler_t __cpumsg_handler_vgic_ipi_handler;
#define QLEN 32
struct qmsg {
    cpu_msg_handler_t h;
    uint32_t event;
    uint64_t data;
};
static struct qmsg q[NCPU][QLEN];
static size_t qn[NCPU];
static void enqueue(cpuid_t target, cpu_msg_handler_t h, struct cpu_msg* msg)
{
    if (target >= NCPU) {
        fprintf(stderr, "message to non-existent cpu %u\n", (unsigned)target);
        abort();
    }
    if (qn[target] < QLEN) {
        q[target][qn[target]++] = (struct qmsg){ h, msg->event, msg->data };
    }
}
void cpu_send_msg(cpuid_t target, struct cpu_msg* msg) /* vgic.c */
{
    enqueue(target, __cpumsg_handler_vgic_ipi_handler, msg);
}
static void drain(void)
{
    cpuid_t c = cpu()->id;
    for (size_t rounds = 0; qn[c] > 0 && rounds < 4 * QLEN; rounds++) {
        struct qmsg m = q[c][0];
        memmove(&q[c][0], &q[c][1], (qn[c] - 1) * sizeof(q[c][0]));
        qn[c]--;
        m.h(m.event, m.data);
    }
}

static void setup(void)
{
    if (fake_gicd == NULL) {
        fake_gicd = aligned_alloc(_Alignof(struct gicd_hw),
            ALIGN(sizeof(struct gicd_hw), _Alignof(struct gicd_hw)));
        fake_gicr = aligned_alloc(_Alignof(struct gicr_hw),
            ALIGN(sizeof(struct gicr_hw) * NCPU, _Alignof(struct gicr_hw)));
        vgic_ints = aligned_alloc(PAGE_SIZE, 64 * PAGE_SIZE);
        for (size_t i = 0; i < NCPU; i++) {
            cpus[i] = aligned_alloc(PAGE_SIZE, sizeof(struct cpu));
        }
    }
    memset(fake_gicd, 0, ALIGN(sizeof(struct gicd_hw), PAGE_SIZE));
    memset(fake_gicr, 0, ALIGN(sizeof(struct gicr_hw) * NCPU, PAGE_SIZE));
    memset(vgic_ints, 0, 64 * PAGE_SIZE);
    fake_gicd->TYPER = 0x1f; /* ITLinesNumber: 1024 interrupts implemented */
    gicd = fake_gicd;
    gicr = fake_gicr;
    fuzz_sysreg_ich_vtr_el2_ = 3; /* 4 list registers */
    NUM_LRS = gich_num_lrs();     /* as gic_init does */
    for (size_t i = 0; i < gich_num_lrs(); i++) {
        gich_write_lr(i, 0); /* the list registers are per-input state too */
    }
    sysreg_ich_hcr_el2_write(0);
    memset(qn, 0, sizeof(qn));

    memset(&vm, 0, sizeof(vm));
    memset(vcpus, 0, sizeof(vcpus));
    vm.id = 0;
    vm.master = 0;
    vm.cpu_num = NCPU;
    vm.vcpus = vcpus;
    vm.cpus = (1UL << NCPU) - 1;
    list_init(&vm.emul_mem_list);
    list_init(&vm.emul_reg_list);
    for (size_t i = 0; i < NCPU; i++) {
        cpus[i]->id = (cpuid_t)i;
        cpus[i]->handling_msgs = false;
        cpus[i]->vcpu = &vcpus[i];
        vcpus[i].id = (vcpuid_t)i;
        vcpus[i].phys_id = (cpuid_t)i;
        vcpus[i].active = true;
        vcpus[i].vm = &vm;
    }
    fuzz_cur_cpu = cpus[0];
    struct vgic_dscrp d = { .gicd_addr = GICD_BASE, .gicr_addr = GICR_BASE, .interrupt_num = 256 };
    vgic_init(&vm, &d);
    for (size_t i = 0; i < NCPU; i++) {
        fuzz_cur_cpu = cpus[i];
        vcpu_arch_init(&vcpus[i], &vm);
    }
    fuzz_cur_cpu = cpus[0];
}

static bool vgic_access(emul_handler_t h, vaddr_t addr, bool write, size_t width, unsigned long val)
{
    struct vcpu* vcpu = cpu()->vcpu;
    struct emul_access acc;
    memset(&acc, 0, sizeof(acc));
    acc.addr = addr;
    acc.write = write;
    acc.width = width;
    acc.reg = 1;
    acc.reg_width = 8;
    acc.multi_reg = false;
    vcpu_writereg(vcpu, acc.reg, write ? val : 0xdeadbeefUL);
    return h(&acc);
}

#endif
