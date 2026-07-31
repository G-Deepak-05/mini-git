#pragma once
#include <string>

namespace minigit {
std::string zlib_compress(const std::string& data);
std::string zlib_decompress(const std::string& data, size_t expectedSize);
}
