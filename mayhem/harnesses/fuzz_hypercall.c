/* libFuzzer harness: Bao's guest hypercall interface (hypercall() -> ipc_hypercall /
 * remio_hypercall) together with Remote I/O frontend MMIO traps (remio_mmio_emul_handler), across
 * two VMs that share a Remote I/O device and an IPC shared-memory object:
 *   VM0 (cpus 0,1): Remote I/O FRONTEND at REMIO_VA, IPC object on shmem 0
 *   VM1 (cpus 2,3): Remote I/O BACKEND,              IPC object on shmem 0
 * The configuration and per-VM set-up mirror what config.c/vm_init do for such a config
 * (shmem_init, remio_init, remio_assign_vm_cpus, frontend emul_mem registration, IPC cpu
 * masters, vAPLIC per VM). Inter-cpu messages are queued per target cpu and handed to the real
 * handlers (remio_cpu_msg_handler, ipc_handler, vaplic_ipi_handler) when the input runs that cpu.
 *
 * Input: sequence of 8-byte ops, op[0] & 7 selects:
 *   0: hypercall(op[1] % 4) with a0..a4 = op[2], op[3], op[4], op[5]|op[6]<<8, op[7] (0xff = -1)
 *   1: MMIO load/store to the Remote I/O frontend window (+-16 bytes), op[1]: bit0 write,
 *      bits1-2 width, op[2..3] offset, op[4..7] value
 *   2: run cpu op[1] (delivering its pending messages)
 *   3: deliver pending messages on the current cpu
 *   4: MMIO to this VM's vAPLIC (op[1]: bit0 write; op[2..3] offset; op[4..7] value)
 * A paused vcpu (waiting on a Remote I/O request) issues no guest operations, as in Bao.
 */
#include "hypercall_env.h"

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    setup();
    while (size >= 8) {
        const uint8_t* op = data;
        struct vcpu* vcpu = cpu()->vcpu;
        uint32_t val = (uint32_t)op[4] | ((uint32_t)op[5] << 8) | ((uint32_t)op[6] << 16) |
            ((uint32_t)op[7] << 24);
        uint16_t off = (uint16_t)(op[2] | (op[3] << 8));
        bool handled;
        switch (op[0] & 7) {
            case 0:
                if (vcpu->active) {
                    vcpu_writereg(vcpu, REG_A0 + 0, op[2]);
                    vcpu_writereg(vcpu, REG_A0 + 1, op[3]);
                    vcpu_writereg(vcpu, REG_A0 + 2, op[4]);
                    vcpu_writereg(vcpu, REG_A0 + 3, (unsigned long)(op[5] | (op[6] << 8)));
                    vcpu_writereg(vcpu, REG_A0 + 4, op[7] == 0xff ? (unsigned long)-1 : op[7]);
                    long r = hypercall(op[1] % 4);
                    vcpu_writereg(vcpu, REG_A0 + 1, (unsigned long)r); /* sbiret.value */
                }
                break;
            case 1:
                if (vcpu->active) {
                    vaddr_t addr = REMIO_VA - 16 + (off % (REMIO_SIZE + 32));
                    (void)fuzz_mmio(addr, op[1] & 1, (size_t)1 << ((op[1] >> 1) & 3),
                        REG_A0 + (op[1] >> 4) % 8, val, &handled);
                }
                break;
            case 2:
                fuzz_env_switch_cpu(op[1]);
                drain();
                break;
            case 3:
                drain();
                break;
            default:
                if (vcpu->active) {
                    (void)fuzz_mmio(VAPLIC_BASE + (off & 0x40fc), op[1] & 1, 4, REG_A0, val,
                        &handled);
                }
                break;
        }
        data += 8;
        size -= 8;
    }
    return 0;
}
