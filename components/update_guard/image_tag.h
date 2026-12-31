#pragma once
// Which board and version an image is for, at a fixed place in it (right after ESP-IDF's own
// description), so the signature covers it. The manifest on the web says the same, but isn't signed.
// tools/sign_release.py reads it too, so change both together.

#include <cstdint>
#include <cstring>

namespace esphome::update_guard {

static const uint32_t IMAGE_TAG_MAGIC = 0x4352414F;  // "OARC"
static const uint32_t IMAGE_TAG_OFFSET = 24 + 8 + 256;  // image header, segment header, esp_app_desc_t

struct ImageTag {
  uint32_t magic;
  char board[24];
  char version[16];
};
static_assert(sizeof(ImageTag) == 44, "the tag's size must not change");

// Whether a downloaded image is what the manifest said it is, for this board.
inline bool tag_matches(const ImageTag &t, const char *board, const char *version) {
  return t.magic == IMAGE_TAG_MAGIC && strncmp(t.board, board, sizeof(t.board)) == 0 &&
         strncmp(t.version, version, sizeof(t.version) - 1) == 0;
}

}  // namespace esphome::update_guard
