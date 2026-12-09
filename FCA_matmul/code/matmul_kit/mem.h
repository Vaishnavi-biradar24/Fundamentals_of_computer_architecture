/* mem.h - allocate memory through these, so the runner can report how much you used.
 *
 *   void *p = mm_alloc(bytes);   like malloc; returns NULL if there is not enough memory
 *   mm_free(p);                  like free
 *
 * The runner reports the PEAK number of bytes your version had allocated at once
 * (matrices plus any workspace: transposed copies, converted inputs, tiles, ...).
 * Memory you get some other way (static arrays, task stacks) is not counted: add it
 * to your report by hand.
 *
 *   mm_heap(&free_bytes, &largest_block)   ESP32: free heap and largest free block.
 *                                          Laptop: both 0 (not meaningful there).
 */
#ifndef MEM_H
#define MEM_H

#include <stdlib.h>
#include <stddef.h>

static size_t mm_now, mm_peak;

#define MM_HDR 16                     /* header holding the size; 16 bytes keeps any type aligned */

static void *mm_alloc(size_t bytes)
{
    unsigned char *p = (unsigned char *)malloc(bytes + MM_HDR);
    if (!p) return NULL;
    *(size_t *)p = bytes;
    mm_now += bytes;
    if (mm_now > mm_peak) mm_peak = mm_now;
    return (void *)(p + MM_HDR);
}

static void mm_free(void *q)
{
    if (!q) return;
    unsigned char *p = (unsigned char *)q - MM_HDR;
    mm_now -= *(size_t *)p;
    free(p);
}

static void mm_reset_peak(void) { mm_peak = mm_now; }

#ifdef ARDUINO
#include <Arduino.h>
#include "esp_heap_caps.h"
static void mm_heap(size_t *free_bytes, size_t *largest)
{
    *free_bytes = ESP.getFreeHeap();
    *largest    = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
}
#else
static void mm_heap(size_t *free_bytes, size_t *largest) { *free_bytes = 0; *largest = 0; }
#endif

#endif
