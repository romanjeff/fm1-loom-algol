/* SPDX-License-Identifier: MPL-2.0 */
/* The host tests' and benchmarks' two measures of work: the instructions this process has executed (macOS keeps a
 * count per process, read through libproc's resource usage record: instr_now; elsewhere the CPU clock instead), and a
 * monotonic clock in nanoseconds (ns_now). instr_hw: the instructions from the CPU's own counter wherever there is one
 * (macOS: instr_now's; Linux: perf_event_open, user mode, this thread), 0 where there is none (instr_hw_ok 0): a count
 * that another job's load does not move, unlike either clock (drumline_test t_fiber_cost, host.c seqblocks) */
#pragma once
#include <stdint.h>
#include <time.h>
#if defined(__APPLE__)
#include <unistd.h>       /* getpid */
#include <libproc.h>      /* proc_pid_rusage */
#elif defined(__linux__)
#include <string.h>               /* memset */
#include <unistd.h>               /* read */
#include <sys/syscall.h>          /* __NR_perf_event_open */
#include <linux/perf_event.h>
long syscall(long number, ...);   /* (unistd.h's, declared here too: -std=c99 hides it) */
#endif

static inline uint64_t instr_now(void)
{
#ifdef __APPLE__
    rusage_info_current use;
    return proc_pid_rusage(getpid(), RUSAGE_INFO_CURRENT, (rusage_info_t *)&use) == 0 ? use.ri_instructions : 0u;
#else
    return (uint64_t)clock();
#endif
}

static inline uint64_t ns_now(void)
{
#ifdef __APPLE__
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);   /* (monotonic: the benchmarks take differences) */
#else
    return (uint64_t)clock() * (1000000000u / CLOCKS_PER_SEC);
#endif
}

#if defined(__linux__)
static inline int instr_hw_fd(void)       /* the counter, opened once (-1: none: a container, perf_event_paranoid 3) */
{
    static int fd = -2;
    if (fd == -2) {
        struct perf_event_attr a;
        memset(&a, 0, sizeof a);
        a.type = PERF_TYPE_HARDWARE;
        a.size = sizeof a;
        a.config = PERF_COUNT_HW_INSTRUCTIONS;
        a.exclude_kernel = 1;
        a.exclude_hv = 1;
        fd = (int)syscall(__NR_perf_event_open, &a, 0, -1, -1, 0UL);
        if (fd < 0)
            fd = -1;
    }
    return fd;
}
#endif
static inline int instr_hw_ok(void)
{
#if defined(__APPLE__)
    return instr_now() != 0u;
#elif defined(__linux__)
    return instr_hw_fd() >= 0;
#else
    return 0;
#endif
}
static inline uint64_t instr_hw(void)
{
#if defined(__APPLE__)
    return instr_now();
#elif defined(__linux__)
    uint64_t c = 0;
    int fd = instr_hw_fd();
    if (fd < 0 || read(fd, &c, sizeof c) != (long)sizeof c)
        return 0u;
    return c;
#else
    return 0u;
#endif
}
