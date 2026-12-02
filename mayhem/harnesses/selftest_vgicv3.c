/* Known-answer functional test of Bao's virtual GICv3 distributor/redistributor, driven as a
 * guest would through the handlers vgic_init registered (values per the GICv3 architecture). */
#include "vgic_env.h"
#include "selftest.h"

static unsigned long rd(vaddr_t a, size_t w)
{
    emul_handler_t h = vm_emul_get_mem(&vm, a);
    if (h == NULL) {
        return ~0UL;
    }
    vgic_access(h, a, false, w, 0);
    return vcpu_readreg(cpu()->vcpu, 1);
}
static void wr(vaddr_t a, size_t w, unsigned long v)
{
    emul_handler_t h = vm_emul_get_mem(&vm, a);
    if (h != NULL) {
        vgic_access(h, a, true, w, v);
    }
}

int main(void)
{
    setup();
    CHECK_EQ("GICD_TYPER.ITLinesNumber for 256 irqs", rd(GICD_BASE + 0x4, 4) & 0x1f, 7);
    CHECK_EQ("SPI 32 disabled at reset", rd(GICD_BASE + 0x104, 4), 0);
    wr(GICD_BASE + 0x104, 4, 1);
    CHECK_EQ("ISENABLER1 enables SPI 32", rd(GICD_BASE + 0x104, 4) & 1, 1);
    CHECK_EQ("ICENABLER1 reads the same state", rd(GICD_BASE + 0x184, 4) & 1, 1);
    wr(GICD_BASE + 0x184, 4, 1);
    CHECK_EQ("ICENABLER1 disables SPI 32", rd(GICD_BASE + 0x104, 4) & 1, 0);
    wr(GICD_BASE + 0x420, 1, 0xa0);
    CHECK_EQ("IPRIORITYR byte for SPI 32", rd(GICD_BASE + 0x420, 1), 0xa0);
    CHECK_EQ("SPI 288 beyond the VM's 256 reads 0", rd(GICD_BASE + 0x100 + 4 * 9, 4), 0);
    wr(GICD_BASE + 0x100 + 4 * 9, 4, ~0U);
    CHECK_EQ("SPI 288 cannot be enabled", rd(GICD_BASE + 0x100 + 4 * 9, 4), 0);
    CHECK_EQ("no handler past GICR frames", rd(GICR_BASE + 0x20000 * NCPU + 0x10, 4), ~0UL);
    CHECK_EQ("GICR_TYPER of vcpu 3 has Last", (rd(GICR_BASE + 3 * 0x20000 + 0x8, 8) >> 4) & 1, 1);
    CHECK_EQ("GICR_TYPER of vcpu 0 not Last", (rd(GICR_BASE + 0x8, 8) >> 4) & 1, 0);
    SELFTEST_DONE("vgicv3");
}
