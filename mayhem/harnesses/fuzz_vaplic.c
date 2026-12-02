/* libFuzzer harness: guest MMIO accesses to Bao's emulated RISC-V APLIC (direct-delivery mode,
 * IRQC=APLIC): the domain registers (domaincfg, sourcecfg, setip/in_clrip/*num, setie/clrie,
 * target) and the per-hart IDC registers (idelivery, iforce, ithreshold, topi, claimi).
 *
 * The handlers are registered by vaplic_init() through vm_emul_add_mem() and fetched with
 * vm_emul_get_mem(), exactly as the guest page-fault path does. Physical APLIC accesses for
 * pass-through (hw) interrupts go through the real aplic.c against a zeroed register block.
 *
 * Input: [hw mask: 4 bytes] then a sequence of 8-byte ops:
 *   op[0] & 3 == 0/1 : MMIO access; op[1..2] = offset (domain: 0..0x3fff, IDC: 0x4000+),
 *                      op[0] bit2 = write, op[0] bits3-4 = width (1,2,4,8), op[4..7] = value
 *   op[0] & 3 == 2   : switch to cpu/hart op[1]
 *   op[0] & 3 == 3   : a device raises interrupt op[1..2] (vaplic_inject, what a hw irq does)
 */
#include <stdint.h>
#include <stddef.h>
#include "riscv_env.h"
#include <vaplic.h>
#include <aplic.h>

#define VAPLIC_BASE 0xd000000UL

static struct aplic_control_hw* fake_aplic;
static struct aplic_idc_hw* fake_idc;

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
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

    fuzz_env_reset();
    union vm_irqc_dscrp dscrp;
    memset(&dscrp, 0, sizeof(dscrp));
    dscrp.aia.aplic.base = VAPLIC_BASE;
    vaplic_init(&fuzz_vm, &dscrp);

    if (size >= 4) {
        /* Pass-through interrupts, as vm_init assigns them from the VM's device config. */
        for (size_t i = 0; i < 4; i++) {
            if (data[i] != 0) {
                vaplic_set_hw(&fuzz_vm, data[i]);
            }
        }
        data += 4;
        size -= 4;
    }

    while (size >= 8) {
        const uint8_t* op = data;
        uint16_t off = (uint16_t)(op[1] | (op[2] << 8));
        uint32_t val = (uint32_t)op[4] | ((uint32_t)op[5] << 8) | ((uint32_t)op[6] << 16) |
            ((uint32_t)op[7] << 24);
        switch (op[0] & 3) {
            case 0:
            case 1: {
                bool handled;
                size_t width = (size_t)1 << ((op[0] >> 3) & 3);
                vaddr_t addr = VAPLIC_BASE + (op[0] & 1 ? APLIC_IDC_OFF + (off & 0xff) : (off & 0x3fff));
                (void)fuzz_mmio(addr, (op[0] >> 2) & 1, width, 1 + (op[3] % 31), val, &handled);
                break;
            }
            case 2:
                fuzz_env_switch_cpu(op[1]);
                break;
            case 3:
                vaplic_inject(cpu()->vcpu, 1 + off % (APLIC_MAX_INTERRUPTS - 1));
                break;
        }
        data += 8;
        size -= 8;
    }
    return 0;
}
