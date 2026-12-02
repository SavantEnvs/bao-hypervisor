#!/usr/bin/env bash
# Generate a host copy of src/arch/riscv/inc/arch/csrs.h whose CSR accessors read/write a per-TU
# fake register (one weak global per CSR, shared by every object) instead of executing csrr/csrw (RISC-V inline asm that x86 cannot assemble).
# Everything else in the header (CSR bit definitions) is kept verbatim.
set -euo pipefail
src="$1"; out="$2"
mkdir -p "$(dirname "$out")"
awk '
/^#define CSRS_GEN_ACCESSORS_NAMED\(csr_name, csr_id\)/ {
  print "#define CSRS_GEN_ACCESSORS_NAMED(csr_name, csr_id) \\"
  print "    __attribute__((weak)) unsigned long fuzz_csr_##csr_name; \\"
  print "    static inline unsigned long csrs_##csr_name##_read(void) { return fuzz_csr_##csr_name; } \\"
  print "    static inline void csrs_##csr_name##_write(unsigned long v) { fuzz_csr_##csr_name = v; } \\"
  print "    static inline void csrs_##csr_name##_set(unsigned long v) { fuzz_csr_##csr_name |= v; } \\"
  print "    static inline void csrs_##csr_name##_clear(unsigned long v) { fuzz_csr_##csr_name &= ~v; } \\"
  print "    static inline unsigned long csrs_##csr_name##_swap(unsigned long v) \\"
  print "    { unsigned long o = fuzz_csr_##csr_name; fuzz_csr_##csr_name = v; return o; }"
  skip = 1; next
}
skip && /^#define CSRS_GEN_ACCESSORS\(csr\)/ { skip = 0 }
!skip { print }
' "$src" > "$out"
grep -q fuzz_csr_ "$out"
