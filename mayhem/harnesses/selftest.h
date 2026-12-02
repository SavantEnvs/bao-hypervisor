/* Tiny known-answer test helper for the emulation self-tests: prints one line per check and a
 * final "selftest <name>: passed=P failed=F" summary that mayhem/test.sh parses. */
#ifndef FUZZ_SELFTEST_H
#define FUZZ_SELFTEST_H
#include <stdio.h>
static int st_pass, st_fail;
#define CHECK_EQ(what, got, want)                                                          \
    do {                                                                                   \
        unsigned long _g = (unsigned long)(got), _w = (unsigned long)(want);               \
        if (_g == _w) {                                                                    \
            st_pass++;                                                                     \
            printf("ok   %-48s 0x%lx\n", what, _g);                                        \
        } else {                                                                           \
            st_fail++;                                                                     \
            printf("FAIL %-48s got 0x%lx want 0x%lx\n", what, _g, _w);                     \
        }                                                                                  \
    } while (0)
#define SELFTEST_DONE(name)                                                                \
    do {                                                                                   \
        printf("selftest %s: passed=%d failed=%d\n", name, st_pass, st_fail);              \
        return st_fail != 0;                                                               \
    } while (0)
#endif
