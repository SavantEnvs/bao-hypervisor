/* Disable LeakSanitizer for every fuzz/standalone binary (leaks are not the fuzzed bug class). */
int __lsan_is_turned_off(void) { return 1; }
