#pragma once
#include <cstdio>

inline int testFailures = 0;

// CHECK(condition, printf-style message...) records a failure but keeps going.
#define CHECK(condition, ...)                                          \
    do {                                                               \
        if (!(condition)) {                                            \
            testFailures++;                                            \
            printf("  FAIL %s:%d: ", __FILE__, __LINE__);              \
            printf(__VA_ARGS__);                                       \
            printf("\n");                                              \
        }                                                              \
    } while (0)

// Return this from main().
inline int finishTests()
{
    printf("  %s (%d failures)\n", testFailures ? "FAILED" : "all passed", testFailures);
    return testFailures != 0;
}
