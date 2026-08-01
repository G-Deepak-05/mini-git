#include <doctest/doctest.h>
#include "Core/DiffEngine.h"

TEST_CASE("identical content produces only Equal lines") {
    auto result = minigit::diffText("a\nb\nc", "a\nb\nc");
    CHECK_FALSE(result.binary);
    for (auto& line : result.lines) {
        CHECK(line.op == minigit::DiffOp::Equal);
    }
    CHECK(result.lines.size() == 3);
}

TEST_CASE("a single changed line produces a Delete of the old line and an Insert of the new one") {
    auto result = minigit::diffText("a\nb\nc", "a\nX\nc");
    REQUIRE(result.lines.size() == 4);
    CHECK(result.lines[0].op == minigit::DiffOp::Equal);
    CHECK(result.lines[0].text == "a");
    CHECK(result.lines[1].op == minigit::DiffOp::Delete);
    CHECK(result.lines[1].text == "b");
    CHECK(result.lines[2].op == minigit::DiffOp::Insert);
    CHECK(result.lines[2].text == "X");
    CHECK(result.lines[3].op == minigit::DiffOp::Equal);
    CHECK(result.lines[3].text == "c");
}

TEST_CASE("content containing a NUL byte is reported as binary with no line diff") {
    std::string withNul = std::string("abc") + '\0' + "def";
    auto result = minigit::diffText(withNul, "abc");
    CHECK(result.binary);
    CHECK(result.lines.empty());
}

TEST_CASE("appending a line at the end shows as a trailing Insert") {
    auto result = minigit::diffText("a\nb", "a\nb\nc");
    REQUIRE(result.lines.size() == 3);
    CHECK(result.lines[2].op == minigit::DiffOp::Insert);
    CHECK(result.lines[2].text == "c");
}
