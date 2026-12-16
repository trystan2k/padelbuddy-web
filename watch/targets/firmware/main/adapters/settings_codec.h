#pragma once

// Binary record for the one persisted blob. Little-endian:
//   "PBS1" | u16 codecVersion=1 | i32 schemaVersion | i32 brightness | i32 dimBrightness |
//   i32 dimAfterSec | i32 sleepAfterSec | u8 len + locale | u8 len + mode | u32 crc32
// The CRC covers every byte before it. The codec only frames and checks integrity; it
// never validates ranges. core::sanitize() stays the only validator.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "core/settings.h"

namespace padel::firmware {

inline constexpr std::uint16_t kSettingsCodecVersion = 1;
inline constexpr std::size_t kSettingsMaxStringBytes = 16;

// nullopt when a string is too long, holds NUL or is not valid UTF-8.
std::optional<std::vector<std::uint8_t>> encodeSettings(const core::StoredSettings& record);
// nullopt on any framing, version, length, UTF-8 or CRC problem.
std::optional<core::StoredSettings> decodeSettings(const std::vector<std::uint8_t>& bytes);

std::uint32_t crc32(const std::uint8_t* data, std::size_t size);

}  // namespace padel::firmware
