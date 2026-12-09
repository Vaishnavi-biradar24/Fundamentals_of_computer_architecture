# Fundamentals of Computer Architecture — Matrix Multiplication Benchmark

**Team:** RocketByte — Vaishnavi (`24UG00389`), Deepika M (`24UG00504`), Veena V (`24UG00603`)  
**Course:** Fundamentals of Computer Architecture (Semester V, CSE)  
**Institution:** Chanakya University, School of Engineering

## Overview

This project benchmarks integer matrix multiplication (`N = 8, 16, 32, 64, 128, 256`) across two hardware targets—a laptop CPU and an ESP32 microcontroller—comparing loop ordering, cache blocking/tiling, loop unrolling, compiler optimization levels (`-O0`, `-O2`, `-O3`), storage data types, memory footprint, and dual-core FreeRTOS execution on ESP32.

Every benchmark run validates output correctness row-by-row against a reference computation across two seeds (`seed 2` pre-check and `seed 1` post-check) and records `prep_ns`, `kernel_ns`, `ns_per_mac`, `est_cycles_per_mac` (ESP32), and peak `mem_kib`.

## Repository Structure

```text
.
├── FCA_final_project_report.docx        # Final project report
├── code/
│   └── matmul_kit/
│       ├── bench.h                      # Cross-platform high-resolution timer
│       ├── check.h                      # Deterministic input generator & row-wise verifier
│       ├── mem.h                        # Tracked allocator (peak KiB) & ESP32 heap stats
│       ├── matmul.h                     # Matrix multiplication kernels & version registry
│       ├── run.h                        # Shared benchmark harness & CSV output
│       ├── laptop/
│       │   └── main.c                   # Laptop entry point
│       ├── esp32/
│       │   └── matmul_esp32/
│       │       ├── matmul_esp32.ino     # Arduino sketch for ESP32 (115200 baud, 240 MHz)
│       │       └── *.h                  # Shared headers synced with code/matmul_kit/
│       └── results_*                    # Raw serial logs & per-experiment CSV outputs
└── result/                              # Collected CSV results for laptop & ESP32
```

## Implemented Variants (`code/matmul_kit/matmul.h`)

- **Loop orders:** `naive_ijk` (`i-j-k`), `ikj` (`i-k-j`), `jki` (`j-k-i`)
- **Cache blocking / tiling:** `block8`, `block16`, `block32`, `block64`
- **Loop unrolling:** `unroll4` (4-way `k`-loop unroll)
- **Dual-core ESP32 (FreeRTOS):** `dualcore_ikj` (splits rows across Core 0 and Core 1 via `xTaskCreatePinnedToCore`)
- **Platform-tuned selector:** `final_optimized`
- **Storage & custom layout experiments:** `naive_custom`, `storage_int8`, `storage_int16`, `storage_int32`, `storage_float`, `storage_double`

## Building & Running

### Laptop (GCC / MinGW)

From `code/matmul_kit`:

```bash
gcc -O2 -o matmul laptop/main.c -I.
./matmul > results_laptop_O2.csv
```

To compare compiler optimization levels, build with `-O0`, `-O2`, or `-O3`:

```bash
gcc -O0 -o matmul_O0 laptop/main.c -I.
gcc -O3 -o matmul_O3 laptop/main.c -I.
```

### ESP32 (Arduino IDE)

1. Open `code/matmul_kit/esp32/matmul_esp32/matmul_esp32.ino` in the Arduino IDE.
2. Ensure `bench.h`, `check.h`, `mem.h`, `matmul.h`, and `run.h` in `esp32/matmul_esp32/` match `code/matmul_kit/`.
3. Upload to the ESP32 board and open the Serial Monitor at `115200` baud.
4. Copy the emitted CSV lines once `# done` appears.

## Hardware Platforms Tested

- **Laptop:** 12th Gen Intel(R) Core(TM) i5-1235U, 16.0 GB DDR4, 6,656 KB L2 cache, 12,288 KB L3 cache
- **ESP32:** ESP32 DevKit V1 (`ESP32-D0WD-V3`), 2 cores @ 240 MHz, 0 KiB PSRAM
