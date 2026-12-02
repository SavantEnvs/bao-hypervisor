/* Known-answer functional test of Bao's hypercall interface: a full Remote I/O read and write
 * round trip between a frontend and a backend VM, IPC notification, and argument validation. */
#include "hypercall_env.h"
#include "selftest.h"

static long hc(unsigned long id, unsigned long a0, unsigned long a1, unsigned long a2,
    unsigned long a3, unsigned long a4)
{
    struct vcpu* v = cpu()->vcpu;
    vcpu_writereg(v, REG_A0 + 0, a0);
    vcpu_writereg(v, REG_A0 + 1, a1);
    vcpu_writereg(v, REG_A0 + 2, a2);
    vcpu_writereg(v, REG_A0 + 3, a3);
    vcpu_writereg(v, REG_A0 + 4, a4);
    return hypercall(id);
}
static void run(size_t c)
{
    fuzz_env_switch_cpu(c);
    drain();
}
#define OUT(i) vcpu_readreg(cpu()->vcpu, REG_A0 + 2 + (i))

int main(void)
{
    setup();
    bool h;
    /* frontend (VM0, cpu0) stores 0x1234 to the device at offset 0x10 */
    fuzz_mmio(REMIO_VA + 0x10, true, 4, REG_A0 + 5, 0x1234, &h);
    CHECK_EQ("frontend store trapped by remio", h, 1);
    CHECK_EQ("frontend vcpu paused", cpu()->vcpu->active, 0);
    CHECK_EQ("no handler past the device window",
        (fuzz_mmio(REMIO_VA + REMIO_SIZE, true, 4, REG_A0, 0, &h), h), 0);
    run(2); /* backend VM1 gets the notification */
    CHECK_EQ("ASK on backend", hc(HC_REMIO, 0, 0, 2, 0, 0), 0);
    CHECK_EQ("ASK addr", OUT(0), REMIO_VA + 0x10);
    CHECK_EQ("ASK op = write", OUT(1), 0);
    CHECK_EQ("ASK value", OUT(2), 0x1234);
    CHECK_EQ("ASK width", OUT(3), 4);
    CHECK_EQ("ASK no more pending", OUT(5), 0);
    CHECK_EQ("second ASK fails (nothing pending)", hc(HC_REMIO, 0, 0, 2, 0, 0), HC_E_FAILURE);
    unsigned long id = OUT(4);
    CHECK_EQ("complete write", hc(HC_REMIO, 0, 0, 0, 0, id), 0);
    CHECK_EQ("completing twice fails", hc(HC_REMIO, 0, 0, 0, 0, id), -HC_E_FAILURE);
    run(0);
    CHECK_EQ("frontend resumed", cpu()->vcpu->active, 1);

    /* frontend load from offset 0x20 into a3; backend answers 0xbeef */
    fuzz_mmio(REMIO_VA + 0x20, false, 4, REG_A0 + 3, 0, &h);
    run(2);
    hc(HC_REMIO, 0, 0, 2, 0, 0);
    CHECK_EQ("ASK op = read", OUT(1), 1);
    CHECK_EQ("complete read", hc(HC_REMIO, 0, 0, 1, 0xbeef, OUT(4)), 0);
    run(0);
    CHECK_EQ("frontend register gets the value", vcpu_readreg(cpu()->vcpu, REG_A0 + 3), 0xbeef);

    CHECK_EQ("bad device id", hc(HC_REMIO, 7, 0, 2, 0, 0), -HC_E_INVAL_ARGS);
    CHECK_EQ("bad remio op", hc(HC_REMIO, 0, 0, 9, 0, 0), -HC_E_INVAL_ARGS);
    CHECK_EQ("unknown hypercall", hc(9, 0, 0, 0, 0, 0), -HC_E_INVAL_ID);
    CHECK_EQ("bad ipc id", hc(HC_IPC, 3, 0, 0, 0, 0), -HC_E_INVAL_ARGS);
    CHECK_EQ("ipc notify", hc(HC_IPC, 0, 1, 0, 0, 0), 0);
    CHECK_EQ("ipc message queued for VM1 master", qn[2], 1);
    CHECK_EQ("nothing queued for VM0", qn[0] + qn[1], 0);

    SELFTEST_DONE("hypercall");
}
