/* check.h - the input matrices, and an exact check of every result.
 *
 * INPUTS
 *   mm_input(which, seed, i, j, N)  element (i, j) of A (which = 'A') or B (which = 'B'):
 *                                   a whole number 0..99. The same seed always gives the
 *                                   same matrices, so you never need to store a copy.
 *   mm_fill(M, which, seed, N)      fill a flat int32_t array, row by row, with A or B.
 *
 *   Largest possible element of C = N x 99 x 99 (2,509,056 at N = 256): it needs 23 bits,
 *   so it does NOT fit in int8_t or int16_t, but fits exactly in int32_t, float and double.
 *
 * CHECKING (used by run.h; you do not call these)
 *   The reference answer is worked out row by row from the inputs, using only an 8-bit
 *   copy of B, so checking needs little memory even on the ESP32. Every element of every
 *   row is compared. A result is correct only if all N rows are delivered and every
 *   element matches.
 */
#ifndef CHECK_H
#define CHECK_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static inline int32_t mm_input(char which, uint32_t seed, int i, int j, int N)
{
    uint32_t x = (uint32_t)(i * N + j) * 2654435761u ^ (seed * 2246822519u) ^ (which == 'A' ? 0x9E3779B9u : 0x7F4A7C15u);
    x ^= x >> 16; x *= 0x7FEB352Du;
    x ^= x >> 15; x *= 0x846CA68Bu;
    x ^= x >> 16;
    return (int32_t)(x % 100u);
}

static inline void mm_fill(int32_t *M, char which, uint32_t seed, int N)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            M[i * N + j] = mm_input(which, seed, i, j, N);
}

/* ---------------- checker state (internal) ---------------- */
static uint8_t *chk_B;          /* 8-bit copy of B for the reference           */
static int32_t *chk_ref;        /* one reference row                           */
static uint8_t *chk_seen;       /* which rows have been delivered               */
static int      chk_N;
static uint32_t chk_seed;
static long     chk_wrong;      /* wrong elements + missing/duplicate rows      */

static int chk_begin(int N, uint32_t seed)
{
    chk_B    = (uint8_t *)malloc((size_t)N * N);
    chk_ref  = (int32_t *)malloc((size_t)N * sizeof(int32_t));
    chk_seen = (uint8_t *)calloc((size_t)N, 1);
    if (!chk_B || !chk_ref || !chk_seen) { free(chk_B); free(chk_ref); free(chk_seen); chk_B = 0; chk_ref = 0; chk_seen = 0; return -1; }
    for (int k = 0; k < N; k++)
        for (int j = 0; j < N; j++)
            chk_B[k * N + j] = (uint8_t)mm_input('B', seed, k, j, N);
    chk_N = N; chk_seed = seed; chk_wrong = 0;
    return 0;
}

static void chk_row(int i, const int32_t *row)     /* compare one delivered row of C */
{
    int N = chk_N;
    if (i < 0 || i >= N || chk_seen[i]) { chk_wrong++; return; }
    chk_seen[i] = 1;
    memset(chk_ref, 0, (size_t)N * sizeof(int32_t));
    for (int k = 0; k < N; k++) {
        int32_t a = mm_input('A', chk_seed, i, k, N);
        const uint8_t *b = chk_B + (size_t)k * N;
        for (int j = 0; j < N; j++) chk_ref[j] += a * (int32_t)b[j];
    }
    for (int j = 0; j < N; j++) if (row[j] != chk_ref[j]) chk_wrong++;
}

static long chk_end(void)                          /* returns 0 if everything was right */
{
    for (int i = 0; i < chk_N; i++) if (!chk_seen[i]) chk_wrong++;
    free(chk_B); free(chk_ref); free(chk_seen);
    chk_B = 0; chk_ref = 0; chk_seen = 0;
    return chk_wrong;
}

#endif
