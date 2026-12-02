#!/usr/bin/env bash
# Generate a host copy of src/arch/armv8/aarch64/inc/arch/subarch/sysregs.h whose sysreg
# accessors read/write a fake register (one weak global per register, shared by every object)
# instead of executing mrs/msr. The register encodings and other definitions are kept verbatim.
set -euo pipefail
src="$1"; out="$2"
mkdir -p "$(dirname "$out")"
awk '
/^#define SYSREG_GEN_ACCESSORS_NAME\(reg, name\)/ {
  print "#define SYSREG_GEN_ACCESSORS_NAME(reg, name) \\"
  print "    __attribute__((weak)) unsigned long fuzz_sysreg##reg; \\"
  print "    static inline unsigned long sysreg##reg##read(void) { return fuzz_sysreg##reg; } \\"
  print "    static inline void sysreg##reg##write(unsigned long v) { fuzz_sysreg##reg = v; }"
  skip = 1; next
}
skip && /^#define SYSREG_GEN_ACCESSORS\(reg\)/ { skip = 0 }
!skip { print }
' "$src" > "$out"
grep -q fuzz_sysreg "$out"
