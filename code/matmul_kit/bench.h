/* bench.h - one timer for both machines.
 *
 *   bench_start();             start timing
 *   double ns = bench_stop();  nanoseconds since bench_start()
 *   bench_cpu_mhz()            clock speed in MHz on the ESP32 (0 on the laptop,
 *                              where the clock speed changes all the time)
 *
 * On the ESP32 the runner reports est_cycles_per_mac = time x clock speed. It is an
 * ESTIMATE from elapsed time, not a reading of the cycle counter, and for a two-core
 * version it is wall-clock time, not the cycles used by both cores added together.
 *
 * Laptop (Linux, WSL, macOS): clock_gettime(CLOCK_MONOTONIC), nanoseconds.
 * Laptop (Windows, MinGW)   : QueryPerformanceCounter.
 * ESP32                     : esp_timer_get_time(), microseconds, 64-bit so it
 *                             never wraps. (The 32-bit CCOUNT register wraps every
 *                             17.9 s at 240 MHz, and a slow 256 x 256 multiply can
 *                             take longer.) Estimated cycles = ns x MHz / 1000.
 */
#ifndef BENCH_H
#define BENCH_H

#include <stdint.h>

#if defined(ARDUINO)                         /* ---------------- ESP32 ---------------- */
#include <Arduino.h>
#include "esp_timer.h"
static int64_t bench_t0;
static inline void   bench_start(void)   { bench_t0 = esp_timer_get_time(); }
static inline double bench_stop(void)    { return (double)(esp_timer_get_time() - bench_t0) * 1000.0; }
static inline double bench_cpu_mhz(void) { return (double)getCpuFrequencyMhz(); }

#elif defined(_WIN32)                        /* ---------- Laptop, Windows ---------- */
#include <windows.h>
static LARGE_INTEGER bench_t0;
static inline void bench_start(void) { QueryPerformanceCounter(&bench_t0); }
static inline double bench_stop(void)
{
    LARGE_INTEGER t1, f;
    QueryPerformanceCounter(&t1);
    QueryPerformanceFrequency(&f);
    return (double)(t1.QuadPart - bench_t0.QuadPart) * 1e9 / (double)f.QuadPart;
}
static inline double bench_cpu_mhz(void) { return 0.0; }

#else                                        /* ------ Laptop, Linux/WSL/macOS ------ */
#include <time.h>
static struct timespec bench_t0;
static inline void bench_start(void) { clock_gettime(CLOCK_MONOTONIC, &bench_t0); }
static inline double bench_stop(void)
{
    struct timespec t1;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    return (double)(t1.tv_sec - bench_t0.tv_sec) * 1e9 + (double)(t1.tv_nsec - bench_t0.tv_nsec);
}
static inline double bench_cpu_mhz(void) { return 0.0; }
#endif

/* Median of n values (sorts the array in place). */
static inline double bench_median(double *v, int n)
{
    for (int i = 1; i < n; i++) {
        double x = v[i]; int j = i - 1;
        while (j >= 0 && v[j] > x) { v[j + 1] = v[j]; j--; }
        v[j + 1] = x;
    }
    return (n % 2) ? v[n / 2] : 0.5 * (v[n / 2 - 1] + v[n / 2]);
}

#endif
