/* Two-VM Remote I/O + IPC environment shared by fuzz_hypercall.c and selftest_hypercall.c
 * (see fuzz_hypercall.c for the layout). */
#ifndef FUZZ_HYPERCALL_ENV_H
#define FUZZ_HYPERCALL_ENV_H
#include <stdint.h>
#include <stddef.h>
#define FUZZ_ROUTE_IRQC_MSGS 1 /* this harness delivers vAPLIC IPIs too */
#include "riscv_env.h"
#include <config.h>
#include <shmem.h>
#include <remio.h>
#include <ipc.h>
#include <hypercall.h>
#include <vaplic.h>
#include <aplic.h>

#define REMIO_VA    0xa000000UL
#define REMIO_SIZE  0x200UL
#define REMIO_SHM   0x90000000UL
#define VAPLIC_BASE 0xd000000UL

struct config config;
static struct shmem shmems[2];
static struct vm_config vm_configs[2];
static struct remio_dev remio_devs[2][1];
static irqid_t ipc_irqs[2][2] = { { 52, 53 }, { 54, 55 } };
static struct ipc ipcs[2][1];

extern cpu_msg_handler_t __cpumsg_handler_remio_cpu_msg_handler;
extern cpu_msg_handler_t __cpumsg_handler_ipc_handler;
extern cpu_msg_handler_t __cpumsg_handler_vaplic_ipi_handler;

/* --- per-cpu message queues (Bao's cpu_if msgs queue) --- */
#define QLEN 32
struct qmsg {
    cpu_msg_handler_t h;
    uint32_t event;
    uint64_t data;
};
static struct qmsg q[FUZZ_VCPUS][QLEN];
static size_t qn[FUZZ_VCPUS];

static void enqueue(cpuid_t target, cpu_msg_handler_t h, struct cpu_msg* msg)
{
    if (target >= FUZZ_VCPUS) {
        fprintf(stderr, "message to non-existent cpu %u\n", (unsigned)target);
        abort();
    }
    if (qn[target] < QLEN) {
        q[target][qn[target]++] = (struct qmsg){ h, msg->event, msg->data };
    }
}
void cpu_send_msg(cpuid_t target, struct cpu_msg* msg) /* remio.c */
{
    enqueue(target, __cpumsg_handler_remio_cpu_msg_handler, msg);
}
void fuzz_ipc_cpu_send_msg(cpuid_t target, struct cpu_msg* msg) /* ipc.c */
{
    enqueue(target, __cpumsg_handler_ipc_handler, msg);
}
void fuzz_irqc_cpu_send_msg(cpuid_t target, struct cpu_msg* msg) /* vaplic.c */
{
    enqueue(target, __cpumsg_handler_vaplic_ipi_handler, msg);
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

static struct aplic_control_hw* fake_aplic;
static struct aplic_idc_hw* fake_idc;

static void setup(void)
{
    if (fake_aplic == NULL) {
        fake_aplic = aligned_alloc(PAGE_SIZE, sizeof(*fake_aplic));
        fake_idc = aligned_alloc(APLIC_IDC_SIZE, sizeof(*fake_idc) * PLAT_CPU_NUM);
    }
    memset(fake_aplic, 0, sizeof(*fake_aplic));
    memset(fake_idc, 0, sizeof(*fake_idc) * PLAT_CPU_NUM);
    aplic_control = fake_aplic;
    aplic_idc = fake_idc;
    APLIC_IPRIO_MASK = APLIC_TARGET_IPRIO_MASK;
    memset(qn, 0, sizeof(qn));

    /* static configuration (what a config.c would declare) */
    memset(shmems, 0, sizeof(shmems));
    memset(vm_configs, 0, sizeof(vm_configs));
    memset(remio_devs, 0, sizeof(remio_devs));
    shmems[0] = (struct shmem){ .size = 0x1000, .place_phys = true, .phys = 0x88000000 };
    shmems[1] = (struct shmem){ .size = 0x1000, .place_phys = true, .phys = REMIO_SHM };
    for (size_t v = 0; v < 2; v++) {
        remio_devs[v][0] = (struct remio_dev){
            .va = v == 0 ? REMIO_VA : 0,
            .size = v == 0 ? REMIO_SIZE : 0,
            .interrupt = v == 0 ? 40 : 41,
            .bind_key = 0,
            .type = v == 0 ? REMIO_DEV_FRONTEND : REMIO_DEV_BACKEND,
            .shmem = { .base = REMIO_SHM, .size = 0x1000, .shmem_id = 1 },
        };
        ipcs[v][0] = (struct ipc){ .base = 0x70000000, .size = 0x1000, .shmem_id = 0,
            .interrupt_num = 2, .interrupts = ipc_irqs[v] };
        vm_configs[v].platform.cpu_num = 2;
        vm_configs[v].platform.remio_dev_num = 1;
        vm_configs[v].platform.remio_devs = remio_devs[v];
        vm_configs[v].platform.ipc_num = 1;
        vm_configs[v].platform.ipcs = ipcs[v];
    }
    config.shmemlist_size = 2;
    config.shmemlist = shmems;
    config.vmlist_size = 2;
    config.vmlist = vm_configs;

    const size_t ncpus[2] = { 2, 2 };
    fuzz_env_reset_vms(2, ncpus);

    /* boot: cpu 0 is CPU_MASTER */
    shmem_init();
    remio_init();

    /* vm_init on each VM's master cpu */
    for (size_t v = 0; v < 2; v++) {
        struct vm* vm = &fuzz_vms[v];
        fuzz_cur_cpu = fuzz_cpus[vm->master];
        vm->config = &vm_configs[v];
        vm->ipc_num = 1;
        vm->ipcs = ipcs[v];
        vm->remio_dev_num = 1;
        vm->remio_devs = remio_devs[v];
        union vm_irqc_dscrp d;
        memset(&d, 0, sizeof(d));
        d.aia.aplic.base = VAPLIC_BASE;
        vaplic_init(vm, &d);
        shmem_get(ipcs[v][0].shmem_id)->cpu_masters |= 1UL << cpu()->id;
        shmem_get(remio_devs[v][0].shmem.shmem_id)->cpu_masters |= 1UL << cpu()->id;
        if (remio_devs[v][0].type == REMIO_DEV_FRONTEND) {
            struct emul_mem* emu = &remio_devs[v][0].emul;
            emu->va_base = remio_devs[v][0].va;
            emu->size = remio_devs[v][0].size;
            emu->handler = remio_mmio_emul_handler;
            vm_emul_add_mem(vm, emu);
        }
        remio_assign_vm_cpus(vm);
    }
    fuzz_cur_cpu = fuzz_cpus[0];
}

#endif
