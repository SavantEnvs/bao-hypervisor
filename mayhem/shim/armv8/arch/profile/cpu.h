/**
 * SPDX-License-Identifier: Apache-2.0
 * Copyright (c) Bao Project and Contributors. All rights reserved.
 */
/* Host copy of src/arch/armv8/armv8-a/inc/arch/profile/cpu.h: cpu() returns the harness-owned
 * struct cpu instead of the fixed per-cpu address BAO_CPU_BASE. */

#ifndef ARCH_PROFILE_CPU_H
#define ARCH_PROFILE_CPU_H

#include <bao.h>
#include <arch/psci.h>

struct cpu_arch_profile {
    struct psci_off_state psci_off_state;
};

extern struct cpu* fuzz_cur_cpu;
static inline struct cpu* cpu(void)
{
    return fuzz_cur_cpu;
}

#endif /* ARCH_PROFILE_CPU_H */
