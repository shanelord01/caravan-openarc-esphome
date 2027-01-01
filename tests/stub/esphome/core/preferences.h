#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>
namespace esphome {
// What a unit keeps in flash. Survives a "restart" (a new LoadSplit) within a test.
inline std::map<uint32_t, std::vector<uint8_t>> stub_flash;
inline std::map<uint32_t, std::vector<uint8_t>> stub_synced;  // what is left after a power cut
inline uint32_t stub_flash_writes = 0;
class ESPPreferenceObject {
 public:
  uint32_t key{0};
  template<typename T> bool save(const T *v) {
    auto *p = reinterpret_cast<const uint8_t *>(v);
    stub_flash[key] = std::vector<uint8_t>(p, p + sizeof(T));
    stub_flash_writes++;
    return true;
  }
  template<typename T> bool load(T *v) {
    auto it = stub_flash.find(key);
    if (it == stub_flash.end() || it->second.size() != sizeof(T)) return false;
    memcpy(static_cast<void *>(v), it->second.data(), sizeof(T));
    return true;
  }
};
class ESPPreferences {
 public:
  template<typename T> ESPPreferenceObject make_preference(uint32_t key, bool = false) {
    ESPPreferenceObject o;
    o.key = key;
    return o;
  }
  bool full{false};
  bool sync() {
    if (!this->full)
      stub_synced = stub_flash;
    return !this->full;
  }
};
inline ESPPreferences stub_preferences;
inline ESPPreferences *global_preferences = &stub_preferences;
}  // namespace esphome
