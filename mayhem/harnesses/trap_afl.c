/* AFL file-input target: Bao's RISC-V synchronous trap entry for guest exceptions,
 * sync_exception_handler() -> guest_page_fault_handler(): faulting-address reconstruction from
 * htval/stval, instruction recovery from htinst or by reading the guest's code (hlvx.hu, incl.
 * compressed instructions), load/store decode (ins_ldst_decode) and dispatch to the MMIO
 * emulation handler registered for the address (here the vAPLIC domain + IDC regions).
 *
 * Bao panics (ERROR: print and halt the cpu) on traps it cannot handle, many of which a guest can
 * cause (an MMIO access by a non-load/store instruction, a width the device rejects). That ends
 * the run here (fuzz_on_bao_error -> _exit), which is why this is a file-input target rather
 * than an in-process libFuzzer one.
 *
 * Input file: 16-byte records, one guest trap each:
 *   [0] scause & 0x1f   [1] cpu   [2..3] MMIO offset into the vAPLIC (% 0x4100)
 *   [4] bits0-1: low two bits of stval; bit2: htinst = 0, i.e. Bao must read the instruction
 *       from guest memory at sepc (the instruction bytes [5..8] are placed there)
 *   [5..8] htinst / instruction   [9..10] sepc offset in the guest code window
 *   [11..14] value of every guest GPR before the trap   [15] unused
 */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "riscv_env.h"
#include <arch/csrs.h>
#include <vaplic.h>
#include <aplic.h>

#define VAPLIC_BASE 0xd000000UL
#define GMEM_BASE   0x80000000UL
#define GMEM_SIZE   0x1000UL

void sync_exception_handler(void);

static uint8_t guest_code[GMEM_SIZE + 4];

uint16_t fuzz_guest_read16(uintptr_t addr)
{
    if (addr >= GMEM_BASE && addr - GMEM_BASE < GMEM_SIZE) {
        size_t o = addr - GMEM_BASE;
        return (uint16_t)(guest_code[o] | (guest_code[o + 1] << 8));
    }
    return 0; /* unmapped guest memory reads as an all-zero (illegal) instruction */
}

void fuzz_on_bao_error(void)
{
    _exit(0);
}

/* sbi.c (the ECALL handler) is not host-buildable: its sbi_ecall() pins variables to RISC-V
 * registers with `register ... asm("a0")`. Guest ecalls are just stepped over here. */
size_t sbi_vs_handler(void)
{
    return 4;
}

void cpu_standby(void)
{
    /* the trapping vcpu was paused; Bao would wait for an IPI. Nothing pauses it here. */
}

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

    static struct aplic_control_hw hw __attribute__((aligned(PAGE_SIZE)));
    static struct aplic_idc_hw idc[PLAT_CPU_NUM];
    aplic_control = &hw;
    aplic_idc = idc;
    APLIC_IPRIO_MASK = APLIC_TARGET_IPRIO_MASK;
    fuzz_env_reset();
    union vm_irqc_dscrp d;
    memset(&d, 0, sizeof(d));
    d.aia.aplic.base = VAPLIC_BASE;
    vaplic_init(&fuzz_vm, &d);

    for (size_t at = 0; at + 16 <= size; at += 16) {
        const uint8_t* r = &buf[at];
        fuzz_env_switch_cpu(r[1]);
        struct vcpu* v = cpu()->vcpu;
        uint32_t ins = (uint32_t)r[5] | ((uint32_t)r[6] << 8) | ((uint32_t)r[7] << 16) |
            ((uint32_t)r[8] << 24);
        uint16_t pc_off = (uint16_t)((r[9] | (r[10] << 8)) % GMEM_SIZE);
        unsigned long gpr = (unsigned long)r[11] | ((unsigned long)r[12] << 8) |
            ((unsigned long)r[13] << 16) | ((unsigned long)r[14] << 24);
        vaddr_t addr = VAPLIC_BASE + ((r[2] | (r[3] << 8)) % 0x4100);

        for (size_t i = 0; i < 31; i++) {
            v->regs.x[i] = gpr;
        }
        v->regs.sepc = GMEM_BASE + pc_off;
        csrs_sepc_write(GMEM_BASE + pc_off);
        csrs_scause_write(r[0] & 0x1f);
        csrs_hstatus_write(HSTATUS_SPV); /* trapped from the guest (V=1) */
        csrs_htval_write(addr >> 2);
        csrs_stval_write((addr & ~3UL) | (r[4] & 3));
        if (r[4] & 4) {
            memcpy(&guest_code[pc_off], &r[5], 4);
            csrs_htinst_write(0);
        } else {
            csrs_htinst_write(ins);
        }
        sync_exception_handler();
    }
    printf("handled %zu traps\n", size / 16);
    return 0;
}
