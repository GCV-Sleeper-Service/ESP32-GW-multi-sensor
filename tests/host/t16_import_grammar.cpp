// R16 (v7.7.3.2) host test t16_import_grammar (supplied test; do not change it). #275 item 5: one data grammar for the
// firmware, the script's fake board and the mock server. Every row of tests/fixtures/import-grammar.tsv (the data
// component as a client sends it, and 200 or 400) goes through what the board does with POST /api/import/d/<n>/<data>:
// url_decode() of the committed firmware/local_components/web_server_idf/utils.cpp (the server decodes the whole path,
// '+' to a space, %XX to a byte), then the firmware's dev3_import_parse_(); the handler answers 400 Bad data when the parse
// fails (checked before the session number) and goes on otherwise. Three generated rows: 256 points (200), 257 points
// (400), 256 points and a trailing ';' (200). Real code (t16_import_grammar_cut.py): HistEntry of data-model.h;
// DEV3_IMPORT_QUEUE, dev3_import_uint_(), dev3_import_point_(), dev3_import_parse_() of nvs-persistence.h; url_decode() of
// utils.cpp. A copy, not a cut: parse_hex_char() and parse_hex(), which url_decode() calls, from ESPHome 2026.4.1
// (esphome/core/helpers.h, the function after INVALID_HEX_CHAR, and esphome/core/helpers.cpp).
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "t16_gr_parse.inc"
namespace esphome {
static constexpr uint8_t INVALID_HEX_CHAR = 255;
constexpr uint8_t parse_hex_char(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  return INVALID_HEX_CHAR;
}
size_t parse_hex(const char *str, size_t length, uint8_t *data, size_t count) {
  size_t chars = std::min(length, 2 * count);
  for (size_t i = 2 * count - chars; i < 2 * count; i++, str++) {
    uint8_t val = parse_hex_char(*str);
    if (val == INVALID_HEX_CHAR)
      return 0;
    data[i >> 1] = (i & 1) ? data[i >> 1] | val : val << 4;
  }
  return chars;
}
namespace web_server_idf {
#include "t16_gr_url.inc"
}  // namespace web_server_idf
}  // namespace esphome
struct Row { const char *data; int status; };
static const Row ROWS[] = {
#include "t16_gr_rows.inc"
};
static int fails = 0;
static int answer(const std::string &sent, int *count) {   // the status that the board's parse gives the data component
  std::string buf = sent;
  esphome::web_server_idf::url_decode(&buf[0]);
  *count = dev3_import_parse_(buf.c_str());
  return *count > 0 ? 200 : 400;
}
static void check(const std::string &sent, const char *label, int want, int want_count) {
  int count = 0;
  const int got = answer(sent, &count);
  if (got == want && (want_count < 0 || count == want_count)) {
    std::printf("ok:   '%s' %d\n", label, got);
  } else {
    std::printf("FAIL: '%s' expected %d got %d (points %d)\n", label, want, got, count);
    fails++;
  }
}
int main() {
  const int n = (int) (sizeof(ROWS) / sizeof(ROWS[0]));
  for (int i = 0; i < n; i++) check(ROWS[i].data, ROWS[i].data, ROWS[i].status, -1);
  std::string many;
  for (int i = 0; i < 256; i++) many += (i ? ";" : "") + std::to_string(1765000800 + i) + ",1";
  check(many, "<256 points>", 200, 256);
  check(many + ";1765999999,1", "<257 points>", 400, -1);
  check(many + ";", "<256 points and a trailing ';'>", 200, 256);
  std::printf("%d rows of the table and 3 generated rows\n", n);
  std::printf(fails ? "T16_IMPORT_GRAMMAR FAIL (%d)\n" : "T16_IMPORT_GRAMMAR PASS: every case\n", fails);
  return fails ? 1 : 0;
}
