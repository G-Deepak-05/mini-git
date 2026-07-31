#include <doctest/doctest.h>
#include "Utils/SHA1.h"

TEST_CASE("sha1_hex of empty string matches known vector") {
    CHECK(minigit::sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
}

TEST_CASE("sha1_hex of 'abc' matches known vector") {
    CHECK(minigit::sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
}

TEST_CASE("sha1_hex of a 64-byte-boundary-crossing string matches known vector") {
    std::string input(56, 'a');
    CHECK(minigit::sha1_hex(input) == "c2db330f6083854c99d4b5bfb6e8f29f201be699");
}
