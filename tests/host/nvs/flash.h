#pragma once
#include <cstdint>
static constexpr uint32_t HISTORY_BYTES = 512 * 1024;   // the history partition of every 4 MB board
static constexpr uint32_t NVS_BYTES = 16 * 1024;        // the default partition, which ESPHome starts before the handler
struct Flash {
  uint8_t bytes[HISTORY_BYTES + NVS_BYTES];
  long writes, erases;                                  // of the history partition only
};
extern Flash *g_flash;
void flash_setup();
