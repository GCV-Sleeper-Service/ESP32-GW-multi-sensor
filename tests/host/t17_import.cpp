// R17 (v7.7.3.3) host test t17_import. #303: the first import after a boot gets a random session number, never 0; later ones
// count on; a late request from before a restart does not match. Real code (t17_import_cut.py): data-model.h,
// nvs-persistence.h and deferred-management.h, whole. Each boot is a process of its own, so RAM is fresh, as on a board.
#include <sys/wait.h>
#include <unistd.h>
#include "t17_idf.h"
#define time t17_time
#include "t17_im_data-model.inc"
#include "t17_im_nvs-persistence.inc"
#include "t17_im_deferred-management.inc"
#undef time
static constexpr uint32_t N = 1800000000u;   // a valid clock
static uint32_t session() { return dev3_import_get_(nullptr, nullptr).session; }
static uint32_t open_import(int device = 0) {   // as a begin request does; the task is not under test
  const uint8_t admitted = dev3_import_admit_(device, 0, 0);
  if (admitted != DEV3_ADMIT_OK) { CHECK(false, "the import is admitted: %u", (unsigned) admitted); return 0; }
  return session();
}
static uint32_t again(uint32_t rnd) { dev3_import_end_(false, 0); g_esp_random_next = rnd; return open_import(1); }
// Runs one boot; gives back what the boot returns. The board draws the number <rnd>.
static uint32_t boot(uint32_t rnd, const std::function<uint32_t()> &what) {
  int fd[2];
  if (pipe(fd) != 0) std::exit(1);
  std::fflush(stdout);
  const pid_t child = fork();
  if (child == 0) {
    fails = 0; g_now = N; g_dev3_lock = xSemaphoreCreateMutex(); g_esp_random_next = rnd;
    uint32_t answer[2] = {what(), 0};
    answer[1] = (uint32_t) fails;
    std::fflush(stdout);
    _exit(write(fd[1], answer, sizeof answer) == sizeof answer ? 0 : 1);
  }
  close(fd[1]);
  uint32_t answer[2] = {0, 1};
  int status = 0;
  const bool whole = read(fd[0], answer, sizeof answer) == sizeof answer;
  close(fd[0]); waitpid(child, &status, 0);
  if (!whole || status != 0) { CHECK(false, "a boot ended early: status %d", status); return 0; }
  fails += (int) answer[1];
  return answer[0];
}
static const char POINT[] = "1799990000,21.5";
static uint8_t push(uint32_t s) { int queued = -1; return dev3_import_push_(s, POINT, 5, &queued); }
int main() {
  int bad = 0, cases = 0;
  auto end_case = [&](const char *name) { cases++; if (fails) bad++; std::printf("CASE %s: %s\n", name, fails ? "FAILED" : "passed"); const int f = fails; fails = 0; return f; };
  int all = 0;
  { const uint32_t numbers[] = {0x9e3779b9u, 2u, 1u, 4294967295u};
    for (uint32_t r : numbers) { const uint32_t s = boot(r, [] { return open_import(); }); CHECK(s == r, "the first import after a boot gets the drawn number: %u, not %u", (unsigned) r, (unsigned) s); }
    all += end_case("1 first number is random"); }
  { const uint32_t s = boot(0, [] { return open_import(); });
    CHECK(s == 1, "a drawn 0 gives 1: %u", (unsigned) s);
    boot(77, [] { CHECK(open_import() == 77 && push(0) == DEV3_PUSH_NONE && !dev3_import_finish_(0), "0 never matches an open import"); return 0u; });
    all += end_case("2 never 0"); }
  { boot(1000, [] {
      const uint32_t a = open_import(), b = again(5000), c = again(0), d = again(1000);
      CHECK(a == 1000 && b == 1001 && c == 1002 && d == 1003, "later imports count on, whatever is drawn: %u %u %u %u", (unsigned) a, (unsigned) b, (unsigned) c, (unsigned) d);
      return 0u; });
    all += end_case("3 later ones +1"); }
  { boot(4294967294u, [] {
      const uint32_t a = open_import(), b = again(9), c = again(9), d = again(9);
      CHECK(a == 4294967294u && b == 4294967295u && c == 1 && d == 2, "past the last number 0 is skipped: %u %u %u %u", (unsigned) a, (unsigned) b, (unsigned) c, (unsigned) d);
      return 0u; });
    all += end_case("4 no 0 at the wrap"); }
  { const uint32_t old = boot(0xc0000001u, [] { const uint32_t s = open_import(); CHECK(push(s) == DEV3_PUSH_QUEUED, "a request of the open import is queued"); return s; });
    boot(0x1234567u, [old] {
      CHECK(push(old) == DEV3_PUSH_NONE && !dev3_import_finish_(old), "before the first import a late request matches nothing");
      const uint32_t s = open_import();
      CHECK(s != old, "the new import has another number: %u, before the restart %u", (unsigned) s, (unsigned) old);
      CHECK(push(old) == DEV3_PUSH_NONE, "late data of the earlier boot is refused");
      bool reserved = false; uint32_t queued = 9; dev3_import_get_(&reserved, &queued);
      CHECK(reserved && queued == 0, "and nothing of it is queued: %u", (unsigned) queued);
      CHECK(!dev3_import_finish_(old) && dev3_import_get_(nullptr, nullptr).state == DEV3_IMP_OPEN, "a late finish does not end the new import");
      CHECK(push(s) == DEV3_PUSH_QUEUED && dev3_import_finish_(s), "the new import's own requests match");
      return 0u; });
    all += end_case("5 a late request of an earlier boot"); }
  { boot(0xfffffff0u, [] {
      g_critical = 0; const uint32_t s = open_import();
      char text[32]; std::snprintf(text, sizeof text, "%u/%s", (unsigned) s, POINT);
      const char *rest = nullptr; const uint32_t parsed = dev3_import_session_of_(text, &rest);
      CHECK(s == 0xfffffff0u && parsed == s && rest != nullptr && std::strcmp(rest, POINT) == 0, "a number of 10 digits comes back from the path");
      CHECK(g_critical == 0 && g_esp_random_outside, "the number is drawn outside the critical section");
      return 0u; });
    all += end_case("6 ten digits, drawn outside the critical section"); }
  std::printf("%d of %d cases failed\n", bad, cases);
  std::printf(all ? "T17_IMPORT FAIL (%d)\n" : "T17_IMPORT PASS: every case\n", all);
  return all ? 1 : 0;
}
