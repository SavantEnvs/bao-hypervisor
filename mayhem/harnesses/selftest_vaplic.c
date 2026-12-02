/* Known-answer functional test of Bao's virtual APLIC (direct mode), driven exactly as a guest
 * would: MMIO loads/stores through the handlers vaplic_init registered. Expected values follow
 * the RISC-V AIA spec as Bao implements it. */
#include "riscv_env.h"
#include "selftest.h"
#include <vaplic.h>
#include <aplic.h>

#define BASE 0xd000000UL
#define IDC(h, reg) (BASE + APLIC_IDC_OFF + 32 * (h) + offsetof(struct aplic_idc_hw, reg))
#define DOM(field) (BASE + offsetof(struct aplic_control_hw, field))

static unsigned long rd(vaddr_t a)
{
    bool h;
    return (unsigned long)fuzz_mmio(a, false, 4, 10, 0, &h);
}
static bool wr(vaddr_t a, uint32_t v)
{
    bool h;
    fuzz_mmio(a, true, 4, 10, v, &h);
    return h;
}

int main(void)
{
    static struct aplic_control_hw hw __attribute__((aligned(PAGE_SIZE)));
    static struct aplic_idc_hw idc[PLAT_CPU_NUM];
    aplic_control = &hw;
    aplic_idc = idc;
    APLIC_IPRIO_MASK = APLIC_TARGET_IPRIO_MASK;
    fuzz_env_reset();
    union vm_irqc_dscrp d = { 0 };
    d.aia.aplic.base = BASE;
    vaplic_init(&fuzz_vm, &d);

    bool h;
    CHECK_EQ("no handler outside the APLIC", fuzz_mmio(BASE - 4, false, 4, 10, 0, &h), -1);
    CHECK_EQ("unaligned access rejected", (fuzz_mmio(DOM(domaincfg) + 2, false, 4, 10, 0, &h), h), 0);
    CHECK_EQ("domaincfg reset", rd(DOM(domaincfg)), 0);
    wr(DOM(domaincfg), 0xffffffff);
    CHECK_EQ("domaincfg keeps only IE (+RO 0x80)", rd(DOM(domaincfg)), 0x80000100);

    wr(DOM(sourcecfg[4]), APLIC_SOURCECFG_SM_EDGE_RISE); /* interrupt 5 */
    CHECK_EQ("sourcecfg[5] edge-rise", rd(DOM(sourcecfg[4])), 4);
    wr(DOM(sourcecfg[5]), 2); /* interrupt 6: reserved SM */
    CHECK_EQ("sourcecfg[6] reserved SM -> inactive", rd(DOM(sourcecfg[5])), 0);
    wr(DOM(sourcecfg[6]), APLIC_SRCCFG_D | 4); /* interrupt 7: delegated */
    CHECK_EQ("sourcecfg[7] delegation -> 0", rd(DOM(sourcecfg[6])), 0);

    wr(DOM(setienum), 5);
    wr(DOM(setienum), 6); /* inactive: must not enable */
    CHECK_EQ("setienum enables only active intp", rd(DOM(setie[0])), 1U << 5);

    wr(DOM(target[4]), (1U << 18) | 3); /* intp 5 -> hart 1, prio 3 */
    CHECK_EQ("target[5] hart 1 prio 3", rd(DOM(target[4])), (1U << 18) | 3);
    wr(DOM(target[4]), (9U << 18) | 0); /* bad hart, prio 0 */
    CHECK_EQ("target invalid hart->0, prio 0->1", rd(DOM(target[4])), 1);
    wr(DOM(target[4]), (1U << 18) | 3);

    CHECK_EQ("reserved2 reads zero", rd(BASE + 0x1c80), 0);
    CHECK_EQ("genmsi reads zero", rd(DOM(genmsi)), 0);

    wr(DOM(setipnum), 5);
    CHECK_EQ("setipnum sets pending bit", rd(DOM(setip[0])), 1U << 5);

    fuzz_env_switch_cpu(1);
    wr(IDC(1, ithreshold), 0);
    wr(IDC(1, idelivery), 1);
    CHECK_EQ("idelivery[1]", rd(IDC(1, idelivery)), 1);
    CHECK_EQ("topi[1] = intp 5 prio 3", rd(IDC(1, topi)), (5U << 16) | 3);
    wr(IDC(1, ithreshold), 3);
    CHECK_EQ("threshold 3 masks prio 3", rd(IDC(1, topi)), 0);
    wr(IDC(1, ithreshold), 4);
    CHECK_EQ("claimi[1] returns intp 5", rd(IDC(1, claimi)), (5U << 16) | 3);
    CHECK_EQ("claim clears pending", rd(DOM(setip[0])), 0);
    CHECK_EQ("topi empty after claim", rd(IDC(1, topi)), 0);

    vaplic_inject(cpu()->vcpu, 5);
    CHECK_EQ("injected intp pending again", rd(DOM(setip[0])), 1U << 5);
    wr(DOM(clripnum), 5);
    CHECK_EQ("clripnum clears pending", rd(DOM(setip[0])), 0);
    wr(DOM(clrienum), 5);
    CHECK_EQ("clrienum clears enable", rd(DOM(setie[0])), 0);

    SELFTEST_DONE("vaplic");
}
