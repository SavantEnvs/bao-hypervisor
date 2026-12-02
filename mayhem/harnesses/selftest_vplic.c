/* Known-answer functional test of Bao's virtual PLIC, driven as a guest would: MMIO
 * loads/stores through the handlers vplic_init registered. Context n = hart n/2, odd = S-mode. */
#include "riscv_env.h"
#include "selftest.h"
#include <vplic.h>
#include <plic.h>

#define BASE 0xc000000UL
#define PRIO(i) (BASE + 4 * (i))
#define PEND0 (BASE + 0x1000)
#define ENBL(c) (BASE + PLIC_ENBL_OFF + 0x80 * (c))
#define THR(c) (BASE + PLIC_THRESHOLD_OFF + 0x1000 * (c))
#define CLAIM(c) (THR(c) + 4)

static unsigned long rd(vaddr_t a)
{
    bool h;
    return (unsigned long)fuzz_mmio(a, false, 4, 10, 0, &h);
}
static void wr(vaddr_t a, uint32_t v)
{
    bool h;
    fuzz_mmio(a, true, 4, 10, v, &h);
}

int main(void)
{
    static struct plic_global_hw g __attribute__((aligned(PAGE_SIZE)));
    static struct plic_hart_hw hh[PLIC_PLAT_CNTXT_NUM] __attribute__((aligned(PAGE_SIZE)));
    plic_global = &g;
    plic_hart = hh;
    PLIC_IMPL_INTERRUPTS = PLIC_MAX_INTERRUPTS;
    fuzz_env_reset();
    union vm_irqc_dscrp d = { 0 };
    d.plic.base = BASE;
    vplic_init(&fuzz_vm, &d);

    bool h;
    CHECK_EQ("no handler outside the PLIC", fuzz_mmio(BASE - 4, false, 4, 10, 0, &h), -1);
    CHECK_EQ("byte access rejected", (fuzz_mmio(PRIO(3), false, 1, 10, 0, &h), h), 0);
    wr(PRIO(3), 5);
    CHECK_EQ("priority[3]", rd(PRIO(3)), 5);
    wr(ENBL(1), 1U << 3);
    CHECK_EQ("enable ctx1 (hart0 S)", rd(ENBL(1)), 1U << 3);
    wr(ENBL(0), 1U << 3);
    CHECK_EQ("enable ctx0 (M-mode) not emulated", rd(ENBL(0)), 0);
    wr(THR(1), 2);
    CHECK_EQ("threshold ctx1", rd(THR(1)), 2);
    CHECK_EQ("nothing pending", rd(PEND0), 0);

    vplic_inject(cpu()->vcpu, 3);
    CHECK_EQ("injected intp 3 pending", rd(PEND0), 1U << 3);
    CHECK_EQ("claim ctx1 -> 3", rd(CLAIM(1)), 3);
    CHECK_EQ("claim clears pending", rd(PEND0), 0);
    vplic_inject(cpu()->vcpu, 3);
    CHECK_EQ("active intp not claimable again", rd(CLAIM(1)), 0);
    wr(CLAIM(1), 3);
    CHECK_EQ("after complete, claim -> 3", rd(CLAIM(1)), 3);
    wr(CLAIM(1), 3);
    wr(THR(1), 5);
    vplic_inject(cpu()->vcpu, 3);
    CHECK_EQ("threshold 5 masks priority 5", rd(CLAIM(1)), 0);
    wr(THR(1), 4);
    CHECK_EQ("threshold 4 lets priority 5 through", rd(CLAIM(1)), 3);
    CHECK_EQ("M-mode ctx0 threshold reads 0", rd(THR(0)), 0);

    SELFTEST_DONE("vplic");
}
