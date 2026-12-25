// Host stub of ESP-IDF's esp_random.h: the next number is the test's.
#pragma once
#include <cstdint>
inline uint32_t g_esp_random_next = 0x9e3779b9u;
inline int g_esp_random_calls = 0;
inline uint32_t esp_random() { g_esp_random_calls++; return g_esp_random_next; }
