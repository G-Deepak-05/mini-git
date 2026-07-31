// tests/test_compression.cpp
#include <doctest/doctest.h>
#include "Utils/Compression.h"

TEST_CASE("compress then decompress round-trips arbitrary text") {
    std::string original = "blob 11\0hello world";
    std::string compressed = minigit::zlib_compress(original);
    CHECK(compressed != original);
    std::string restored = minigit::zlib_decompress(compressed, original.size());
    CHECK(restored == original);
}

TEST_CASE("compress then decompress round-trips empty string") {
    std::string compressed = minigit::zlib_compress("");
    std::string restored = minigit::zlib_decompress(compressed, 0);
    CHECK(restored.empty());
}
