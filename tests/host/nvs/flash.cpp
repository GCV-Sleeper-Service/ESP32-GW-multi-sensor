// The flash of the host test t17_boot: two NOR partitions in shared memory, so that every boot can run in a process of its
// own (a fork) with fresh RAM on the same flash. A write only clears bits, an erase sets a sector to 0xFF. ESP-IDF's own NVS
// (components/nvs_flash) runs on it.
#include <cstdio>
#include <cstring>
#include <sys/mman.h>
#include "esp_partition.h"
#include "esp_rom_crc.h"
#include "flash.h"
static esp_partition_t g_part[2] = {
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, 0, HISTORY_BYTES, 4096, "history", false, false},
    {nullptr, ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, HISTORY_BYTES, NVS_BYTES, 4096, "nvs", false, false}};
Flash *g_flash = nullptr;
void flash_setup() {
  if (g_flash == nullptr) g_flash = (Flash *) mmap(nullptr, sizeof(Flash), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  std::memset(g_flash->bytes, 0xFF, sizeof(g_flash->bytes));
  g_flash->writes = g_flash->erases = 0;
}
extern "C" {
const char *esp_err_to_name(esp_err_t code) { static char b[16]; std::snprintf(b, sizeof(b), "0x%x", code); return b; }
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label) {
  for (auto &p : g_part)
    if (type == p.type && (subtype == p.subtype || subtype == ESP_PARTITION_SUBTYPE_ANY) && label != nullptr && std::strcmp(label, p.label) == 0) return &p;
  return nullptr;
}
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t off, void *dst, size_t size) {
  if (off + size > p->size) return ESP_ERR_INVALID_SIZE;
  std::memcpy(dst, g_flash->bytes + p->address + off, size);
  return ESP_OK;
}
esp_err_t esp_partition_read(const esp_partition_t *p, size_t off, void *dst, size_t size) { return esp_partition_read_raw(p, off, dst, size); }
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t off, const void *src, size_t size) {
  if (off + size > p->size) return ESP_ERR_INVALID_SIZE;
  for (size_t i = 0; i < size; i++) g_flash->bytes[p->address + off + i] &= ((const uint8_t *) src)[i];
  if (p == &g_part[0]) g_flash->writes++;
  return ESP_OK;
}
esp_err_t esp_partition_write(const esp_partition_t *p, size_t off, const void *src, size_t size) { return esp_partition_write_raw(p, off, src, size); }
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t off, size_t size) {
  if (off + size > p->size) return ESP_ERR_INVALID_SIZE;
  std::memset(g_flash->bytes + p->address + off, 0xFF, size);
  if (p == &g_part[0]) g_flash->erases++;
  return ESP_OK;
}
uint32_t esp_partition_get_main_flash_sector_size(void) { return 4096; }
uint32_t esp_rom_crc32_le(uint32_t crc, uint8_t const *buf, uint32_t len) {
  crc = ~crc;
  for (uint32_t i = 0; i < len; i++) {
    crc ^= buf[i];
    for (int k = 0; k < 8; k++) crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
  }
  return ~crc;
}
}
// The host build has no encrypted partition: the lookup that the secure start names is never used here.
#include "nvs_partition_lookup.hpp"
namespace nvs { namespace partition_lookup {
esp_err_t lookup_nvs_encrypted_partition(const char *, nvs_sec_cfg_t *, NVSPartition **) { return ESP_ERR_NOT_SUPPORTED; }
} }
