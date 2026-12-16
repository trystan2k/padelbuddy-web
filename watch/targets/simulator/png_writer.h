#pragma once

#include <cstdint>
#include <string>

namespace padel::sim {

// Write an XRGB8888 frame as an RGB PNG (stored deflate; no compression dependency).
bool writePng(const std::string& path, const std::uint8_t* xrgb, std::uint32_t width, std::uint32_t height,
              std::uint32_t strideBytes);

}  // namespace padel::sim
