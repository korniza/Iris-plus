// The ARQ frames' deflate dictionary, compiled in: generated/zdict.cpp.
#pragma once

#include <cstdint>
#include <span>

namespace qrqdelta::tables {

// Deflate's priming dictionary (qrqdelta/arq/frames.py ZDICT, zdict.bin).
extern const std::span<const std::uint8_t> ZDICT;

}  // namespace qrqdelta::tables
