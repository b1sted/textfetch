/* SPDX-License-Identifier: MIT */

#ifndef PROFILE_H
#define PROFILE_H

/*
 * Optional per-phase latency instrumentation.
 *
 * Build with PROFILE=1 (which defines TF_PROFILE) to emit one line per phase
 * on stderr:
 *
 *     tf-profile hw.cpu                 0.412 ms
 *
 * The macros compile to a plain statement in normal builds, so release
 * binaries carry no clock calls or formatting code.
 */

#ifdef TF_PROFILE

#include <stdio.h>
#include <time.h>

static inline double tf_profile_now_ms(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0.0;
    }

    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

#define TF_PROFILE_SCOPE(label, expr)                                                              \
    do {                                                                                           \
        double tf_profile_start = tf_profile_now_ms();                                             \
        expr;                                                                                      \
        fprintf(stderr, "tf-profile %-18s %9.3f ms\n", (label),                                    \
                tf_profile_now_ms() - tf_profile_start);                                           \
    } while (0)

#else

#define TF_PROFILE_SCOPE(label, expr)                                                              \
    do {                                                                                           \
        expr;                                                                                      \
    } while (0)

#endif /* TF_PROFILE */

#endif /* PROFILE_H */
