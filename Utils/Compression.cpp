#include "Utils/Compression.h"
#include <zlib.h>
#include <stdexcept>
#include <vector>

namespace minigit {

std::string zlib_compress(const std::string& data) {
    uLongf boundLen = compressBound(static_cast<uLong>(data.size()));
    std::vector<Bytef> buffer(boundLen);
    uLongf actualLen = boundLen;
    int result = compress2(buffer.data(), &actualLen,
                            reinterpret_cast<const Bytef*>(data.data()),
                            static_cast<uLong>(data.size()),
                            Z_BEST_COMPRESSION);
    if (result != Z_OK) {
        throw std::runtime_error("zlib_compress failed with code " + std::to_string(result));
    }
    return std::string(reinterpret_cast<char*>(buffer.data()), actualLen);
}

std::string zlib_decompress(const std::string& data, size_t expectedSize) {
    if (expectedSize == 0) {
        return std::string();
    }
    std::vector<Bytef> buffer(expectedSize);
    uLongf actualLen = static_cast<uLongf>(expectedSize);
    int result = uncompress(buffer.data(), &actualLen,
                             reinterpret_cast<const Bytef*>(data.data()),
                             static_cast<uLong>(data.size()));
    if (result != Z_OK) {
        throw std::runtime_error("zlib_decompress failed with code " + std::to_string(result));
    }
    return std::string(reinterpret_cast<char*>(buffer.data()), actualLen);
}

} // namespace minigit
