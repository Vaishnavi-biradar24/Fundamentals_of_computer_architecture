/* matmul_esp32.ino - ESP32 runner.
 *
 * Before uploading, copy bench.h, check.h, mem.h, matmul.h and run.h into this
 * sketch folder (next to this .ino file). Keep them identical to the laptop
 * copies, so both machines run exactly the same code.
 *
 * Open the Serial Monitor at 115200 baud. Each CSV line is printed as soon as that
 * measurement finishes; copy them all into a file when "# done" appears.
 */
#include <Arduino.h>

#define MM_PRINT Serial.printf
#include "run.h"

void setup()
{
    Serial.begin(115200);
    delay(2000);
    setCpuFrequencyMhz(240);                  /* fix the clock so every run is comparable */
    size_t hf, hl;
    mm_heap(&hf, &hl);
    Serial.printf("# chip %s, %d cores, %u MHz, PSRAM %u KiB, SDK %s\n",
                  ESP.getChipModel(), (int)ESP.getChipCores(), (unsigned)getCpuFrequencyMhz(),
                  (unsigned)(ESP.getPsramSize() / 1024), ESP.getSdkVersion());
    Serial.printf("# free heap %u KiB, largest free block %u KiB\n",
                  (unsigned)(hf / 1024), (unsigned)(hl / 1024));
    run_all("esp32");
}

void loop() { }
