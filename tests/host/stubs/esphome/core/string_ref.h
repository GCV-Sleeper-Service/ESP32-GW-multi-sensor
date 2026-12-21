#pragma once
#include <cstddef>
#include <string>
namespace esphome {
class StringRef {
 public:
  StringRef(const char *s, size_t n) : s_(s), n_(n) {}
  bool operator==(const std::string &o) const { return o.size() == n_ && o.compare(0, n_, s_, n_) == 0; }
  const char *c_str() const { return s_; }
  operator std::string() const { return std::string(s_, n_); }
 private:
  const char *s_; size_t n_;
};
}
