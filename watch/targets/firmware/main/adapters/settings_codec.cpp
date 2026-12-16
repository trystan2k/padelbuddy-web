#include "adapters/settings_codec.h"

#include <array>
#include <string>

namespace padel::firmware {

namespace {

constexpr std::array<std::uint8_t, 4> kMagic = {'P', 'B', 'S', '1'};
constexpr std::size_t kFixedBytes = 4 + 2 + 4 * 5;  // magic, codec version, five i32
constexpr std::size_t kCrcBytes = 4;

void putU16(std::vector<std::uint8_t>& out, std::uint16_t v) {
  out.push_back(static_cast<std::uint8_t>(v & 0xFF));
  out.push_back(static_cast<std::uint8_t>(v >> 8));
}

void putU32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int shift = 0; shift < 32; shift += 8) {
    out.push_back(static_cast<std::uint8_t>((v >> shift) & 0xFF));
  }
}

std::uint32_t getU32(const std::uint8_t* p) {
  return static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

// Strict UTF-8: no overlong forms, no surrogates, nothing above U+10FFFF, no NUL.
bool validText(const std::string& s) {
  if (s.size() > kSettingsMaxStringBytes) {
    return false;
  }
  std::size_t i = 0;
  while (i < s.size()) {
    const auto c = static_cast<std::uint8_t>(s[i]);
    std::size_t extra = 0;
    std::uint32_t cp = 0;
    if (c == 0) {
      return false;
    } else if (c < 0x80) {
      cp = c;
    } else if (c >= 0xC2 && c <= 0xDF) {
      extra = 1;
      cp = c & 0x1F;
    } else if (c >= 0xE0 && c <= 0xEF) {
      extra = 2;
      cp = c & 0x0F;
    } else if (c >= 0xF0 && c <= 0xF4) {
      extra = 3;
      cp = c & 0x07;
    } else {
      return false;
    }
    if (i + extra >= s.size() && extra != 0) {
      return false;  // truncated sequence
    }
    for (std::size_t k = 1; k <= extra; ++k) {
      const auto cc = static_cast<std::uint8_t>(s[i + k]);
      if ((cc & 0xC0) != 0x80) {
        return false;
      }
      cp = (cp << 6) | (cc & 0x3F);
    }
    if ((extra == 2 && cp < 0x800) || (extra == 3 && cp < 0x10000) || cp > 0x10FFFF ||
        (cp >= 0xD800 && cp <= 0xDFFF)) {
      return false;
    }
    i += extra + 1;
  }
  return true;
}

void putText(std::vector<std::uint8_t>& out, const std::string& s) {
  out.push_back(static_cast<std::uint8_t>(s.size()));
  out.insert(out.end(), s.begin(), s.end());
}

}  // namespace

std::uint32_t crc32(const std::uint8_t* data, std::size_t size) {
  std::uint32_t crc = 0xFFFFFFFFu;
  for (std::size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

std::optional<std::vector<std::uint8_t>> encodeSettings(const core::StoredSettings& record) {
  if (!validText(record.locale) || !validText(record.preferredMode)) {
    return std::nullopt;
  }
  std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
  putU16(out, kSettingsCodecVersion);
  putU32(out, static_cast<std::uint32_t>(record.schemaVersion));
  putU32(out, static_cast<std::uint32_t>(record.brightnessPercent));
  putU32(out, static_cast<std::uint32_t>(record.dimBrightnessPercent));
  putU32(out, static_cast<std::uint32_t>(record.dimAfterSec));
  putU32(out, static_cast<std::uint32_t>(record.sleepAfterSec));
  putText(out, record.locale);
  putText(out, record.preferredMode);
  putU32(out, crc32(out.data(), out.size()));
  return out;
}

std::optional<core::StoredSettings> decodeSettings(const std::vector<std::uint8_t>& bytes) {
  // Smallest frame: fixed part, two empty strings, CRC.
  if (bytes.size() < kFixedBytes + 2 + kCrcBytes) {
    return std::nullopt;
  }
  const std::uint8_t* p = bytes.data();
  for (std::size_t i = 0; i < kMagic.size(); ++i) {
    if (p[i] != kMagic[i]) {
      return std::nullopt;
    }
  }
  const auto version = static_cast<std::uint16_t>(p[4] | (p[5] << 8));
  if (version != kSettingsCodecVersion) {
    return std::nullopt;
  }

  core::StoredSettings record;
  record.schemaVersion = static_cast<std::int32_t>(getU32(p + 6));
  record.brightnessPercent = static_cast<std::int32_t>(getU32(p + 10));
  record.dimBrightnessPercent = static_cast<std::int32_t>(getU32(p + 14));
  record.dimAfterSec = static_cast<std::int32_t>(getU32(p + 18));
  record.sleepAfterSec = static_cast<std::int32_t>(getU32(p + 22));

  std::size_t at = kFixedBytes;
  const std::size_t end = bytes.size() - kCrcBytes;
  std::string* fields[2] = {&record.locale, &record.preferredMode};
  for (std::string* field : fields) {
    if (at >= end) {
      return std::nullopt;
    }
    const std::size_t len = p[at++];
    if (len > kSettingsMaxStringBytes || at + len > end) {
      return std::nullopt;
    }
    field->assign(reinterpret_cast<const char*>(p + at), len);
    at += len;
  }
  if (at != end || getU32(p + end) != crc32(p, end)) {
    return std::nullopt;
  }
  if (!validText(record.locale) || !validText(record.preferredMode)) {
    return std::nullopt;
  }
  return record;
}

}  // namespace padel::firmware
