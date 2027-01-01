#pragma once
#include <cstdio>
namespace esphome { inline bool stub_log = false; }
#define STUB_LOG(tag, ...) do { if (esphome::stub_log) { printf("  [%s] ", tag); printf(__VA_ARGS__); printf("\n"); } } while (0)
#define ESP_LOGE STUB_LOG
#define ESP_LOGD STUB_LOG
#define ESP_LOGI STUB_LOG
#define ESP_LOGW STUB_LOG
#define ESP_LOGCONFIG STUB_LOG
#define LOG_SENSOR(prefix, type, obj) do {} while (0)
