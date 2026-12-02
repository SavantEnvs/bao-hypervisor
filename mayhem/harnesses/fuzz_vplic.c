/* libFuzzer harness: guest MMIO accesses to Bao's emulated RISC-V PLIC (IRQC=PLIC): priority,
 * pending, per-context enable registers (global region) and per-context threshold and
 * claim/complete registers (hart region).
 *
 * The handlers are registered by vplic_init() through vm_emul_add_mem() and fetched with
 * vm_emul_get_mem(), as the guest page-fault path does. Physical PLIC accesses for
 * pass-through (hw) interrupts go through the real plic.c against zeroed register blocks.
 *
 * Input: [hw mask: 4 bytes] then a sequence of 8-byte ops:
 *   op[0] & 3 == 0/1 : MMIO access; op[0] bit0 = hart region, bit2 = write,
 *                      bits3-4 = width (1,2,4,8); op[1..3] = offset; op[4..7] = value
 *   op[0] & 3 == 2   : switch to cpu/hart op[1]
 *   op[0] & 3 == 3   : a device raises interrupt op[1..2] (vplic_inject, what a hw irq does)
 */
#include <stdint.h>
#include <stddef.h>
#include "riscv_env.h"
#include <vplic.h>
#include <plic.h>

#define VPLIC_BASE 0xc000000UL

static struct plic_global_hw* fake_global;
static struct plic_hart_hw* fake_hart;

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    const size_t hart_sz = sizeof(struct plic_hart_hw) * PLIC_PLAT_CNTXT_NUM;
    if (fake_global == NULL) {
        fake_global = aligned_alloc(PAGE_SIZE, sizeof(*fake_global));
        fake_hart = aligned_alloc(PAGE_SIZE, hart_sz);
    }
    memset(fake_global, 0, sizeof(*fake_global));
    memset(fake_hart, 0, hart_sz);
    plic_global = fake_global;
    plic_hart = fake_hart;
    PLIC_IMPL_INTERRUPTS = PLIC_MAX_INTERRUPTS;

    fuzz_env_reset();
    for (size_t i = 0; i < FUZZ_VCPUS; i++) {
        /* plic_cpu_init: each hart's S-mode context */
        fuzz_cpus[i]->arch.plic_cntxt = (unsigned)plic_plat_cntxt_to_id(
            (struct plic_cntxt){ .hart_id = (cpuid_t)i, .mode = PRIV_S });
    }
    union vm_irqc_dscrp dscrp;
    memset(&dscrp, 0, sizeof(dscrp));
    dscrp.plic.base = VPLIC_BASE;
    vplic_init(&fuzz_vm, &dscrp);

    if (size >= 4) {
        for (size_t i = 0; i < 4; i++) {
            if (data[i] != 0) {
                vplic_set_hw(&fuzz_vm, data[i]);
            }
        }
        data += 4;
        size -= 4;
    }

    const size_t global_sz = sizeof(struct plic_global_hw);
    const size_t vhart_sz = sizeof(struct plic_hart_hw) * FUZZ_VCPUS * PLAT_PLIC_CNTXT_PER_HART;
    while (size >= 8) {
        const uint8_t* op = data;
        uint32_t off = (uint32_t)op[1] | ((uint32_t)op[2] << 8) | ((uint32_t)op[3] << 16);
        uint32_t val = (uint32_t)op[4] | ((uint32_t)op[5] << 8) | ((uint32_t)op[6] << 16) |
            ((uint32_t)op[7] << 24);
        switch (op[0] & 3) {
            case 0:
            case 1: {
                bool handled;
                size_t width = (size_t)1 << ((op[0] >> 3) & 3);
                vaddr_t addr = VPLIC_BASE +
                    ((op[0] & 1) ? PLIC_THRESHOLD_OFF + (off % vhart_sz) : (off % global_sz));
                (void)fuzz_mmio(addr, (op[0] >> 2) & 1, width, 10, val, &handled);
                break;
            }
            case 2:
                fuzz_env_switch_cpu(op[1]);
                break;
            case 3:
                vplic_inject(cpu()->vcpu, (irqid_t)(off & 0xffff));
                break;
        }
        data += 8;
        size -= 8;
    }
    return 0;
}
