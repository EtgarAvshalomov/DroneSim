#pragma once

// A tiny test helper so the project has no external dependencies.
// CHECK(cond) records a failure and keeps going; finish() returns the exit code.

#include <cstdio>

inline int g_failures = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__,   \
                         __LINE__, #cond);                                \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

#define RUN(test_fn)                                \
    do {                                            \
        std::printf("[ RUN ] %s\n", #test_fn);      \
        const int before = g_failures;              \
        test_fn();                                  \
        std::printf("[ %s ] %s\n",                  \
                    g_failures == before ? " OK " : "FAIL", #test_fn); \
    } while (0)

inline int finish() {
    if (g_failures == 0) {
        std::printf("All tests passed.\n");
        return 0;
    }
    std::printf("%d check(s) failed.\n", g_failures);
    return 1;
}
