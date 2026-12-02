/* AFL file-input target: Bao's ARMv8 (aarch64, GICv3) synchronous exception entry for guest
 * traps, aborts_sync_handler(): ESR_EL2 decode, then
 *   - data aborts (ISS decode: SAS/SRT/SF/SSE/WnR) dispatched to the MMIO emulation registered
 *     for the faulting IPA (here the vGICD/vGICR),
 *   - trapped MSR/MRS/MCR (ICC_SGI1R, ICC_SRE) dispatched to the emulated system registers,
 *   - HVC/SMC: the SMCCC dispatcher -> PSCI (cpu_on/off/suspend, affinity_info, features) and
 *     Bao hypercalls (IPC, Remote I/O; this VM has neither configured).
 *
 * Bao panics (ERROR: print and halt the cpu) on traps it cannot handle, many of which a guest can
 * cause, and a guest CPU_OFF / suspend powers its cpu down; both end the run here, which is why
 * this is a file-input target rather than an in-process libFuzzer one.
 *
 * Input file: 24-byte records, one guest trap each:
 *   [0..3] ESR_EL2   [4..7] FAR_EL2 offset into the vGIC window (GICD base + % 0x200000)
 *   [8] cpu          [9] unused
 *   [10..17] x0 (function id for HVC/SMC, or data)  [18..23] x1..x3 low bytes (2 each)
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "vgic_env.h"
#include <config.h>
#include <arch/aborts.h>
#include <arch/psci.h>
#include <arch/smc.h>

void aborts_sync_handler(void);

extern cpu_msg_handler_t __cpumsg_handler_psci_cpumsg_handler;
void fuzz_psci_cpu_send_msg(cpuid_t target, struct cpu_msg* msg) /* psci.c */
{
    enqueue(target, __cpumsg_handler_psci_cpumsg_handler, msg);
}

void fuzz_on_bao_error(void)
{
    _exit(0);
}

/* The cpu powers down (PSCI CPU_OFF) or waits for an event (a paused vcpu): Bao does not return
 * to this guest; neither does the run. */
void cpu_powerdown(void)
{
    _exit(0);
}
void cpu_standby(void)
{
    _exit(0);
}

/* Firmware PSCI call (smc.c is inline asm): the trusted firmware reports success. */
unsigned long smc_call(unsigned long x0, unsigned long x1, unsigned long x2, unsigned long x3,
    struct smc_res* res)
{
    (void)x0;
    (void)x1;
    (void)x2;
    (void)x3;
    if (res != NULL) {
        memset(res, 0, sizeof(*res));
    }
    return 0;
}

struct config config;
static struct vm_config vm_config;

int main(int argc, char** argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: %s <input>\n", argv[0]);
        return 2;
    }
    FILE* f = fopen(argv[1], "rb");
    if (f == NULL) {
        perror(argv[1]);
        return 2;
    }
    static uint8_t buf[1 << 16];
    size_t size = fread(buf, 1, sizeof(buf), f);
    fclose(f);

    setup();
    vm_config.platform.cpu_num = NCPU;
    vm_config.platform.mmu = true;
    vm.config = &vm_config;

    for (size_t at = 0; at + 24 <= size; at += 24) {
        const uint8_t* r = &buf[at];
        fuzz_cur_cpu = cpus[r[8] % NCPU];
        drain();
        struct vcpu* v = cpu()->vcpu;
        uint32_t esr = (uint32_t)r[0] | ((uint32_t)r[1] << 8) | ((uint32_t)r[2] << 16) |
            ((uint32_t)r[3] << 24);
        uint32_t fo = ((uint32_t)r[4] | ((uint32_t)r[5] << 8) | ((uint32_t)r[6] << 16) |
                          ((uint32_t)r[7] << 24)) % 0x200000;
        unsigned long ipa = GICD_BASE + fo;
        unsigned long x0 = 0;
        for (int i = 7; i >= 0; i--) {
            x0 = (x0 << 8) | r[10 + i];
        }
        vcpu_writereg(v, 0, x0);
        for (int i = 0; i < 3; i++) {
            vcpu_writereg(v, 1 + i, (unsigned long)(r[18 + 2 * i] | (r[19 + 2 * i] << 8)));
        }
        sysreg_esr_el2_write(esr);
        sysreg_far_el2_write(ipa);                     /* Bao uses only FAR[11:0] here */
        sysreg_hpfar_el2_write((ipa >> 12) << 4);      /* HPFAR_EL2.FIPA = IPA[47:12] */
        aborts_sync_handler();
    }
    printf("handled %zu traps\n", size / 24);
    return 0;
}
