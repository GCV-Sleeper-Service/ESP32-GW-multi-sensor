// Host stand-in for ESP-IDF's esp_random.h in t17_boot: a fixed draw.
#pragma once
#include <cstdint>
inline uint32_t esp_random() { return 0x5eed5eedu; }
