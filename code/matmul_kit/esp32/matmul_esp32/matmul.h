#ifndef MATMUL_H
#define MATMUL_H

#include <stdint.h>
#include <stdlib.h>
#include "mem.h"
#include "check.h"

typedef void (*matmul_fn)(const int32_t *A, const int32_t *B, int32_t *C, int N);
typedef void (*mm_sink)(int i, const int32_t *row);

/* ================= SIMPLE BASELINE ================= */

static void matmul_naive(const int32_t *A, const int32_t *B,
                         int32_t *C, int N)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            int32_t sum = 0;
            for (int k = 0; k < N; k++)
                sum += A[i * N + k] * B[k * N + j];
            C[i * N + j] = sum;
        }
}


/* Loop order: i-k-j */
static void matmul_ikj(const int32_t *A, const int32_t *B,
                       int32_t *C, int N)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            C[i * N + j] = 0;

    for (int i = 0; i < N; i++)
        for (int k = 0; k < N; k++) {
            int32_t a = A[i * N + k];

            for (int j = 0; j < N; j++)
                C[i * N + j] += a * B[k * N + j];
        }
}

#if defined(ARDUINO)
static void matmul_dualcore(const int32_t *A, const int32_t *B,
                            int32_t *C, int N);
#endif

/* ================= FINAL OPTIMIZED VERSION ================= */

static void matmul_final(const int32_t *A, const int32_t *B,
                         int32_t *C, int N)
{
#if defined(ARDUINO)

    if (N <= 8)
        matmul_ikj(A, B, C, N);
    else
        matmul_dualcore(A, B, C, N);

#else

    if (N <= 64)
        matmul_naive(A, B, C, N);
    else
        matmul_ikj(A, B, C, N);

#endif
}


/* Loop order: j-k-i */
static void matmul_jki(const int32_t *A, const int32_t *B,
                       int32_t *C, int N)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            C[i * N + j] = 0;

    for (int j = 0; j < N; j++)
        for (int k = 0; k < N; k++) {
            int32_t b = B[k * N + j];

            for (int i = 0; i < N; i++)
                C[i * N + j] += A[i * N + k] * b;
        }
}

/* ================= MATRIX BLOCKING ================= */

static void matmul_blocked(const int32_t *A, const int32_t *B,
                           int32_t *C, int N, int BS)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            C[i * N + j] = 0;

    for (int ii = 0; ii < N; ii += BS)
        for (int kk = 0; kk < N; kk += BS)
            for (int jj = 0; jj < N; jj += BS)

                for (int i = ii; i < ii + BS && i < N; i++)
                    for (int k = kk; k < kk + BS && k < N; k++) {
                        int32_t a = A[i * N + k];

                        for (int j = jj; j < jj + BS && j < N; j++)
                            C[i * N + j] += a * B[k * N + j];
                    }
}

/* Block size 8 */
static void matmul_block8(const int32_t *A, const int32_t *B,
                          int32_t *C, int N)
{
    matmul_blocked(A, B, C, N, 8);
}

/* Block size 16 */
static void matmul_block16(const int32_t *A, const int32_t *B,
                           int32_t *C, int N)
{
    matmul_blocked(A, B, C, N, 16);
}

/* Block size 32 */
static void matmul_block32(const int32_t *A, const int32_t *B,
                           int32_t *C, int N)
{
    matmul_blocked(A, B, C, N, 32);
}

/* Block size 64 */
static void matmul_block64(const int32_t *A, const int32_t *B,
                           int32_t *C, int N)
{
    matmul_blocked(A, B, C, N, 64);
}

/* ================= CUSTOM BASELINE ================= */

typedef struct {
    int32_t *A, *B, *C;
} NaiveState;

static int naive_custom_setup(int N, uint32_t seed, void **state)
{
    NaiveState *s = (NaiveState *)mm_alloc(sizeof(NaiveState));
    if (!s) return -1;

    s->A = NULL;
    s->B = NULL;
    s->C = NULL;
    *state = s;

    size_t bytes = (size_t)N * N * sizeof(int32_t);
    s->A = (int32_t *)mm_alloc(bytes);
    s->B = (int32_t *)mm_alloc(bytes);
    s->C = (int32_t *)mm_alloc(bytes);

    if (!s->A || !s->B || !s->C) return -1;

    mm_fill(s->A, 'A', seed, N);
    mm_fill(s->B, 'B', seed, N);
    return 0;
}

static void naive_custom_run(void *state, int N, mm_sink out)
{
    NaiveState *s = (NaiveState *)state;
    matmul_naive(s->A, s->B, s->C, N);

    for (int i = 0; i < N; i++)
        out(i, s->C + (size_t)i * N);
}

static void naive_custom_cleanup(void *state)
{
    NaiveState *s = (NaiveState *)state;
    if (!s) return;

    mm_free(s->A);
    mm_free(s->B);
    mm_free(s->C);
    mm_free(s);
}

/* ================= STORAGE EXPERIMENTS ================= */

typedef struct {
    void *A;
    void *B;
    int32_t *C;
    int type;
} StorageState;

/* type: 1=int8, 2=int16, 3=int32, 4=float, 5=double */

static size_t storage_element_size(int type)
{
    switch (type) {
        case 1: return sizeof(int8_t);
        case 2: return sizeof(int16_t);
        case 3: return sizeof(int32_t);
        case 4: return sizeof(float);
        case 5: return sizeof(double);
        default: return 0;
    }
}

static int storage_setup_type(int N, uint32_t seed,
                              void **state, int type)
{
    StorageState *s = (StorageState *)mm_alloc(sizeof(StorageState));
    if (!s) return -1;

    s->A = NULL;
    s->B = NULL;
    s->C = NULL;
    s->type = type;
    *state = s;

    size_t count = (size_t)N * N;
    size_t input_bytes = count * storage_element_size(type);

    s->A = mm_alloc(input_bytes);
    s->B = mm_alloc(input_bytes);
    s->C = (int32_t *)mm_alloc(count * sizeof(int32_t));

    if (!s->A || !s->B || !s->C) return -1;

    for (int i = 0; i < N; i++) {
        for (int j = 0; j < N; j++) {
            size_t index = (size_t)i * N + j;
            int32_t a = mm_input('A', seed, i, j, N);
            int32_t b = mm_input('B', seed, i, j, N);

            switch (type) {
                case 1:
                    ((int8_t *)s->A)[index] = (int8_t)a;
                    ((int8_t *)s->B)[index] = (int8_t)b;
                    break;
                case 2:
                    ((int16_t *)s->A)[index] = (int16_t)a;
                    ((int16_t *)s->B)[index] = (int16_t)b;
                    break;
                case 3:
                    ((int32_t *)s->A)[index] = a;
                    ((int32_t *)s->B)[index] = b;
                    break;
                case 4:
                    ((float *)s->A)[index] = (float)a;
                    ((float *)s->B)[index] = (float)b;
                    break;
                case 5:
                    ((double *)s->A)[index] = (double)a;
                    ((double *)s->B)[index] = (double)b;
                    break;
            }
        }
    }

    return 0;
}

static void storage_run(void *state, int N, mm_sink out)
{
    StorageState *s = (StorageState *)state;

    for (int i = 0; i < N; i++) {
        int32_t *row = s->C + (size_t)i * N;

        for (int j = 0; j < N; j++) {
            int32_t sum = 0;

            for (int k = 0; k < N; k++) {
                size_t ai = (size_t)i * N + k;
                size_t bi = (size_t)k * N + j;

                switch (s->type) {
                    case 1:
                        sum += (int32_t)((int8_t *)s->A)[ai] *
                               (int32_t)((int8_t *)s->B)[bi];
                        break;
                    case 2:
                        sum += (int32_t)((int16_t *)s->A)[ai] *
                               (int32_t)((int16_t *)s->B)[bi];
                        break;
                    case 3:
                        sum += ((int32_t *)s->A)[ai] *
                               ((int32_t *)s->B)[bi];
                        break;
                    case 4:
                        sum += (int32_t)(((float *)s->A)[ai] *
                                         ((float *)s->B)[bi]);
                        break;
                    case 5:
                        sum += (int32_t)(((double *)s->A)[ai] *
                                         ((double *)s->B)[bi]);
                        break;
                }
            }

            row[j] = sum;
        }

        out(i, row);
    }
}

static int storage_int8_setup(int N, uint32_t seed, void **state)
{ return storage_setup_type(N, seed, state, 1); }

static int storage_int16_setup(int N, uint32_t seed, void **state)
{ return storage_setup_type(N, seed, state, 2); }

static int storage_int32_setup(int N, uint32_t seed, void **state)
{ return storage_setup_type(N, seed, state, 3); }

static int storage_float_setup(int N, uint32_t seed, void **state)
{ return storage_setup_type(N, seed, state, 4); }

static int storage_double_setup(int N, uint32_t seed, void **state)
{ return storage_setup_type(N, seed, state, 5); }

static void storage_cleanup(void *state)
{
    StorageState *s = (StorageState *)state;
    if (!s) return;

    mm_free(s->A);
    mm_free(s->B);
    mm_free(s->C);
    mm_free(s);
}

/* ================= ESP32 DUAL-CORE ================= */

#if defined(ARDUINO)

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MM_TASK_STACK_SIZE 4096

typedef struct {
    const int32_t *A;
    const int32_t *B;
    int32_t *C;
    int N;
    int start_row;
    int end_row;
    TaskHandle_t parent;
} ParallelTaskData;

static void matmul_parallel_worker(void *arg)
{
    ParallelTaskData *d = (ParallelTaskData *)arg;

    for (int i = d->start_row; i < d->end_row; i++) {

        for (int j = 0; j < d->N; j++)
            d->C[i * d->N + j] = 0;

        for (int k = 0; k < d->N; k++) {
            int32_t a = d->A[i * d->N + k];

            for (int j = 0; j < d->N; j++)
                d->C[i * d->N + j] +=
                    a * d->B[k * d->N + j];
        }

        

        
    }

    xTaskNotifyGive(d->parent);
    vTaskDelete(NULL);
}

static void matmul_dualcore(const int32_t *A, const int32_t *B,
                            int32_t *C, int N)
{
    TaskHandle_t parent = xTaskGetCurrentTaskHandle();

    ParallelTaskData task0 = {
        A, B, C, N, 0, N / 2, parent
    };

    ParallelTaskData task1 = {
        A, B, C, N, N / 2, N, parent
    };

    BaseType_t created0 = xTaskCreatePinnedToCore(
        matmul_parallel_worker, "mm_core0",
        MM_TASK_STACK_SIZE, &task0, 1, NULL, 0);

    BaseType_t created1 = xTaskCreatePinnedToCore(
        matmul_parallel_worker, "mm_core1",
        MM_TASK_STACK_SIZE, &task1, 1, NULL, 1);

    if (created0 == pdPASS)
        ulTaskNotifyTake(pdFALSE, portMAX_DELAY);

    if (created1 == pdPASS)
        ulTaskNotifyTake(pdFALSE, portMAX_DELAY);

    if (created0 != pdPASS || created1 != pdPASS)
        matmul_ikj(A, B, C, N);
}

#endif

/* ================= VERSION REGISTRATION ================= */

typedef struct {
    const char *name;
    matmul_fn simple;
    int (*setup)(int N, uint32_t seed, void **state);
    void (*run)(void *state, int N, mm_sink out);
    void (*cleanup)(void *state);
} Version;

/* ================= LOOP UNROLLING BY 4 ================= */

static void matmul_unroll4(const int32_t *A, const int32_t *B,
                           int32_t *C, int N)
{
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            int32_t sum0 = 0, sum1 = 0, sum2 = 0, sum3 = 0;
            int k = 0;

            for (; k + 3 < N; k += 4) {
                sum0 += A[i * N + k]     * B[k * N + j];
                sum1 += A[i * N + k + 1] * B[(k + 1) * N + j];
                sum2 += A[i * N + k + 2] * B[(k + 2) * N + j];
                sum3 += A[i * N + k + 3] * B[(k + 3) * N + j];
            }

            int32_t sum = sum0 + sum1 + sum2 + sum3;

            for (; k < N; k++)
                sum += A[i * N + k] * B[k * N + j];

            C[i * N + j] = sum;
        }
}

#define SIMPLE(name, fn) { name, fn, 0, 0, 0 }
#define CUSTOM(name, s, r, c) { name, 0, s, r, c }

static const Version VERSIONS[] = {
    SIMPLE("naive_ijk", matmul_naive),
    SIMPLE("final_optimized", matmul_final),
    SIMPLE("ikj", matmul_ikj),
    SIMPLE("jki", matmul_jki),
    SIMPLE("block8", matmul_block8),
    SIMPLE("block16", matmul_block16),
    SIMPLE("block32", matmul_block32),
    SIMPLE("block64", matmul_block64),
    SIMPLE("unroll4", matmul_unroll4),
    #if defined(ARDUINO)
        SIMPLE("dualcore_ikj", matmul_dualcore),
    #endif
    CUSTOM("naive_custom", naive_custom_setup,
           naive_custom_run, naive_custom_cleanup),

    CUSTOM("storage_int8", storage_int8_setup,
           storage_run, storage_cleanup),
    CUSTOM("storage_int16", storage_int16_setup,
           storage_run, storage_cleanup),
    CUSTOM("storage_int32", storage_int32_setup,
           storage_run, storage_cleanup),
    CUSTOM("storage_float", storage_float_setup,
           storage_run, storage_cleanup),
    CUSTOM("storage_double", storage_double_setup,
           storage_run, storage_cleanup)
};

#define NUM_VERSIONS ((int)(sizeof(VERSIONS) / sizeof(VERSIONS[0])))

#endif
