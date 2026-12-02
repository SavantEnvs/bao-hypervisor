/* Hand-written stand-in for the platform_defs_gen.h that upstream's Makefile generates by running
 * scripts/platform_defs_gen.c on the host for PLATFORM=qemu-riscv64-virt. */
#define PLAT_CPU_NUM              (4)
#define PLAT_BASE_ADDR            (0x80200000)
#define PLAT_DATA_ADDR            (0x80200000)
#define PLAT_BITMAP_POOL_SIZE     (0x1000)
#define PLAT_IMSIC_HART_SIZE      (0x1000)
#define PLAT_IMSIC_MAX_INTERRUPTS (64)
#define PLAT_PLIC_CNTXT_PER_HART  (2)
#define PLAT_CNTXT_NUM            (PLAT_CPU_NUM * PLAT_PLIC_CNTXT_PER_HART)
