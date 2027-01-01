#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
namespace esphome {
inline uint32_t fnv1_hash(const std::string &s) {
  uint32_t h = 2166136261UL;
  for (char c : s) { h *= 16777619UL; h ^= (uint8_t) c; }
  return h;
}
// Counts what it hands out, so a test can hold the load split to a size.
inline size_t stub_allocated = 0;
template<class T> class RAMAllocator {
 public:
  T *allocate(size_t n) { stub_allocated += n * sizeof(T); return static_cast<T *>(malloc(n * sizeof(T))); }
  void deallocate(T *p, size_t n) { stub_allocated -= n * sizeof(T); free(p); }
};
}  // namespace esphome
