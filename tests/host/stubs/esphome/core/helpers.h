#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#define ESPHOME_ALWAYS_INLINE __attribute__((always_inline))
#define ESPDEPRECATED(msg, when) __attribute__((deprecated(msg)))
namespace esphome {
template<typename T> using optional = std::optional<T>;
template<typename T, size_t N> class StaticVector {
 public:
  void push_back(const T &v) { if (n_ < N) a_[n_++] = v; }
  const T *begin() const { return a_.data(); }
  const T *end() const { return a_.data() + n_; }
 private:
  std::array<T, N> a_{}; size_t n_{0};
};
}
