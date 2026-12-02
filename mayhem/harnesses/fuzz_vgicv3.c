/* libFuzzer harness: guest accesses to Bao's emulated ARM GICv3 (GIC_VERSION=GICV3, aarch64):
 * distributor (GICD) and redistributor (GICR) MMIO, the trapped ICC_SGI1R_EL1 / ICC_SRE_EL1
 * system registers, interrupt injection and the list-register maintenance interrupt.
 *
 * One VM with 4 vcpus, each on its own physical cpu. vgic_init() registers the GICD/GICR
 * emul_mem regions and the two emul_regs; the harness fetches them with vm_emul_get_mem() /
 * vm_emul_get_reg() as the abort handler does. The physical GICD/GICR are zeroed host buffers
 * and the ICH_* list registers are fake system registers (see gen-sysregs.sh). Inter-cpu vGIC
 * messages are queued per cpu and handed to the real vgic_ipi_handler when that cpu runs.
 *
 * Input: 8-byte ops, op[0] & 7 selects:
 *   0,1: MMIO; op[0] bit0: 0 = GICD, 1 = GICR (all vcpus' frames); bit3: write; bits4-5: width
 *        (1,2,4,8); op[1..3] offset; op[4..7] value
 *   2:   run cpu op[1] (delivering its pending messages)
 *   3:   sysreg access: op[1] bit0 = ICC_SGI1R / ICC_SRE, bit1 = write; value = op[2..7]
 *   4:   a device raises interrupt op[1..2] (vgic_inject, as a pass-through irq does)
 *   5:   maintenance interrupt on the current cpu (gic_maintenance_handler)
 *   6,7: deliver pending messages on the current cpu
 */
#include "vgic_env.h"

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    setup();
    const size_t gicd_sz = ALIGN(sizeof(struct gicd_hw), PAGE_SIZE);
    const size_t gicr_sz = ALIGN(sizeof(struct gicr_hw), PAGE_SIZE) * NCPU;
    while (size >= 8) {
        const uint8_t* op = data;
        uint32_t off = (uint32_t)op[1] | ((uint32_t)op[2] << 8) | ((uint32_t)op[3] << 16);
        unsigned long val = (unsigned long)op[4] | ((unsigned long)op[5] << 8) |
            ((unsigned long)op[6] << 16) | ((unsigned long)op[7] << 24);
        switch (op[0] & 7) {
            case 0:
            case 1: {
                vaddr_t addr = (op[0] & 1) ? GICR_BASE + off % gicr_sz : GICD_BASE + off % gicd_sz;
                emul_handler_t h = vm_emul_get_mem(&vm, addr);
                if (h != NULL) {
                    (void)vgic_access(h, addr, (op[0] >> 3) & 1, (size_t)1 << ((op[0] >> 4) & 3), val);
                }
                break;
            }
            case 2:
                fuzz_cur_cpu = cpus[op[1] % NCPU];
                drain();
                break;
            case 3: {
                vaddr_t reg = (op[1] & 1) ? SYSREG_ENC_ADDR(3, 0, 12, 12, 5) :
                                            SYSREG_ENC_ADDR(3, 0, 12, 11, 5);
                emul_handler_t h = vm_emul_get_reg(&vm, reg);
                unsigned long v = (unsigned long)op[2] | ((unsigned long)op[3] << 8) |
                    ((unsigned long)op[4] << 16) | ((unsigned long)op[5] << 32) |
                    ((unsigned long)op[6] << 40) | ((unsigned long)op[7] << 48);
                if (h != NULL) {
                    (void)vgic_access(h, reg, (op[1] >> 1) & 1, 8, v);
                }
                break;
            }
            case 4:
                vgic_inject(cpu()->vcpu, (irqid_t)((op[1] | (op[2] << 8)) % (GIC_MAX_INTERUPTS)),
                    0);
                break;
            case 5:
                gic_maintenance_handler(0);
                break;
            default:
                drain();
                break;
        }
        data += 8;
        size -= 8;
    }
    return 0;
}
