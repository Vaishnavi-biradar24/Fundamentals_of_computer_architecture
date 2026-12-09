/* run.h - checks and times every version in matmul.h at every size; prints one CSV line each.
 * Used unchanged by the laptop program and the ESP32 sketch. You do not need to edit it.
 *
 * For each version and each N:
 *   1. CHECK on a second set of inputs (seed 2): C is filled with garbage first, then
 *      every element of every row is compared with the exact answer.
 *   2. TIME on the main inputs (seed 1): the median of TRIALS trials. Small N is repeated
 *      inside a trial so the time is long enough to measure. Preparation (CUSTOM setup)
 *      is timed separately. The same inputs are reused, so this is warm-cache throughput,
 *      not the time of a single first call.
 *   3. CHECK again on the main inputs, after timing. A version passes only if both checks
 *      are exact, so a version that does nothing, or leaves an old answer, fails.
 *
 * CSV columns:
 *   machine,version,kind,N,reps,prep_ns,kernel_ns,ns_per_mac,est_cycles_per_mac,mem_kib,correct
 *     kind                simple or custom
 *     reps                multiplies timed together in one trial
 *     prep_ns             CUSTOM setup time (allocation, conversion, transposing); 0 for SIMPLE
 *     kernel_ns           median time of ONE multiply
 *     ns_per_mac          kernel_ns / N^3   (one MAC = one multiply-add)
 *     est_cycles_per_mac  ESP32 only: ns_per_mac x clock MHz / 1000 (an estimate)
 *     mem_kib             peak memory the version allocated through mm_alloc, in KiB (1 KiB = 1024 bytes)
 *     correct             yes / NO / demo (a "demo_" version that does not match) / nofit / unchecked
 */
#ifndef RUN_H
#define RUN_H

#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include "bench.h"
#include "mem.h"
#include "check.h"
#include "matmul.h"

#ifndef MM_PRINT                 /* how to print: printf on the laptop, Serial.printf on the ESP32 */
#include <stdio.h>
#define MM_PRINT printf
#endif

#define TRIALS       5           /* each time is the median of this many trials                 */
#define TARGET_MACS  (1L << 24)  /* small N is repeated until about 16.8 million MACs per trial  */

static const int SIZES[] = { 8, 16, 32, 64, 128, 256 };
#define NUM_SIZES ((int)(sizeof(SIZES) / sizeof(SIZES[0])))

/* ---------------- sinks for CUSTOM versions ---------------- */
static int g_N;
static volatile int64_t g_fold;                       /* keeps the compiler from skipping work */
static void sink_fold(int i, const int32_t *row)  { g_fold += row[0] + row[g_N - 1] + i; }
static void sink_check(int i, const int32_t *row) { chk_row(i, row); }

/* ---------------- helpers ---------------- */
static void maybe_yield(void)
{
#ifdef ARDUINO
    yield();
#endif
}

static long check_flat(const int32_t *C, int N, uint32_t seed)   /* -1 = checker had no memory */
{
    if (chk_begin(N, seed) != 0) return -1;
    for (int i = 0; i < N; i++) chk_row(i, C + (size_t)i * N);
    return chk_end();
}

static const char *verdict(const char *name, long w1, long w2)
{
    if (w1 < 0 || w2 < 0) return "unchecked";
    if (w1 == 0 && w2 == 0) return "yes";
    return strncmp(name, "demo_", 5) == 0 ? "demo" : "NO";
}

static void print_row(const char *machine, const Version *v, int N, long reps,
                      double prep, double kern, double kib, const char *ok)
{
    double n3 = (double)N * N * N, mhz = bench_cpu_mhz();
    MM_PRINT("%s,%s,%s,%d,%ld,%.0f,%.0f,%.4f,", machine, v->name, v->simple ? "simple" : "custom",
             N, reps, prep, kern, kern / n3);
    if (mhz > 0) MM_PRINT("%.2f", kern / n3 * mhz / 1000.0);
    MM_PRINT(",%.1f,%s\n", kib, ok);
}

static void print_nofit(const char *machine, const Version *v, int N, double kib_tried,
                        size_t heap_free, size_t heap_largest)
{
    MM_PRINT("# %s N=%d does not fit: allocated %.1f KiB before failing", v->name, N, kib_tried);
    if (heap_free) MM_PRINT(" (before allocating: free heap %u KiB, largest block %u KiB)",
                            (unsigned)(heap_free / 1024), (unsigned)(heap_largest / 1024));
    MM_PRINT("\n%s,%s,%s,%d,0,,,,,,nofit\n", machine, v->name, v->simple ? "simple" : "custom", N);
}

static long reps_for(int N)
{
    long r = TARGET_MACS / ((long)N * N * N);
    return r < 1 ? 1 : r;
}

/* ---------------- one SIMPLE version at one size ---------------- */
static void run_simple(const char *machine, const Version *v, int N)
{
    size_t hf, hl;
    mm_heap(&hf, &hl);
    mm_reset_peak();
    size_t bytes = (size_t)N * N * sizeof(int32_t);
    int32_t *A = (int32_t *)mm_alloc(bytes);
    int32_t *B = (int32_t *)mm_alloc(bytes);
    int32_t *C = (int32_t *)mm_alloc(bytes);
    if (!A || !B || !C) {
        double tried = mm_peak / 1024.0;
        mm_free(A); mm_free(B); mm_free(C);
        print_nofit(machine, v, N, tried, hf, hl);
        return;
    }

    /* 1. check on seed 2 */
    mm_fill(A, 'A', 2, N); mm_fill(B, 'B', 2, N);
    memset(C, 0x5A, bytes);
    v->simple(A, B, C, N);
    long w2 = check_flat(C, N, 2);

    /* 2. time on seed 1 */
    mm_fill(A, 'A', 1, N); mm_fill(B, 'B', 1, N);
    long reps = reps_for(N);
    double t[TRIALS];
    for (int tr = 0; tr < TRIALS; tr++) {
        memset(C, 0x5A, bytes);                   /* garbage in C before every trial (not timed) */
        bench_start();
        for (long r = 0; r < reps; r++) v->simple(A, B, C, N);
        t[tr] = bench_stop() / (double)reps;
        maybe_yield();
    }
    double kern = bench_median(t, TRIALS);

    /* 3. check the timed result */
    long w1 = check_flat(C, N, 1);
    double kib = mm_peak / 1024.0;
    mm_free(A); mm_free(B); mm_free(C);
    print_row(machine, v, N, reps, 0, kern, kib, verdict(v->name, w1, w2));
}

/* ---------------- one CUSTOM version at one size ---------------- */
static void run_custom(const char *machine, const Version *v, int N)
{
    size_t hf, hl;
    void *st = NULL;
    g_N = N;
    mm_heap(&hf, &hl);

    /* 1. check on seed 2 */
    long w2 = -1;
    mm_reset_peak();
    if (v->setup(N, 2, &st) != 0) {
        double tried = mm_peak / 1024.0;
        v->cleanup(st);
        print_nofit(machine, v, N, tried, hf, hl);
        return;
    }
    if (chk_begin(N, 2) == 0) { v->run(st, N, sink_check); w2 = chk_end(); }
    v->cleanup(st); st = NULL;

    /* 2. time on seed 1 (setup timed separately) */
    mm_reset_peak();
    bench_start();
    int rc = v->setup(N, 1, &st);
    double prep = bench_stop();
    if (rc != 0) {
        double tried = mm_peak / 1024.0;
        v->cleanup(st);
        print_nofit(machine, v, N, tried, hf, hl);
        return;
    }
    long reps = reps_for(N);
    double t[TRIALS];
    for (int tr = 0; tr < TRIALS; tr++) {
        bench_start();
        for (long r = 0; r < reps; r++) v->run(st, N, sink_fold);
        t[tr] = bench_stop() / (double)reps;
        maybe_yield();
    }
    double kern = bench_median(t, TRIALS);
    double kib = mm_peak / 1024.0;

    /* 3. check on seed 1 */
    long w1 = -1;
    if (chk_begin(N, 1) == 0) { v->run(st, N, sink_check); w1 = chk_end(); }
    v->cleanup(st);
    print_row(machine, v, N, reps, prep, kern, kib, verdict(v->name, w1, w2));
}

/* ---------------- everything ---------------- */
static void run_all(const char *machine)
{
    MM_PRINT("machine,version,kind,N,reps,prep_ns,kernel_ns,ns_per_mac,est_cycles_per_mac,mem_kib,correct\n");
    for (int s = 0; s < NUM_SIZES; s++)
        for (int v = 0; v < NUM_VERSIONS; v++) {
            if (VERSIONS[v].simple) run_simple(machine, &VERSIONS[v], SIZES[s]);
            else                    run_custom(machine, &VERSIONS[v], SIZES[s]);
            maybe_yield();
        }
    MM_PRINT("# done\n");
}

#endif
