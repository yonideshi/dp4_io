/* test_util.h - tiny assert-based test harness. */
#ifndef DP4_IO_TEST_UTIL_H
#define DP4_IO_TEST_UTIL_H

#include <math.h>
#include <stdio.h>

static int dp4_io_test_failures;

#define TEST_CHECK(cond)                                                     \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, \
                    #cond);                                                  \
            dp4_io_test_failures++;                                             \
        }                                                                    \
    } while (0)

#define TEST_CHECK_MSG(cond, msg)                                            \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "%s:%d: check failed: %s (%s)\n", __FILE__,      \
                    __LINE__, #cond, (msg));                                 \
            dp4_io_test_failures++;                                             \
        }                                                                    \
    } while (0)

#define TEST_NEAR(a, b, tol)                                                 \
    TEST_CHECK(fabs((double)(a) - (double)(b)) <= (double)(tol))

static int dp4_io_test_done(const char *name)
{
    if (dp4_io_test_failures) {
        fprintf(stderr, "FAIL %s (%d checks failed)\n", name,
                dp4_io_test_failures);
        return 1;
    }
    printf("PASS %s\n", name);
    return 0;
}

#endif /* DP4_IO_TEST_UTIL_H */
