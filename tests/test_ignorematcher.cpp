#include <doctest/doctest.h>
#include "Utils/IgnoreMatcher.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("wildcard pattern without a slash matches basenames at any depth") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore1" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());
    minigit::fileutils::writeFile(path, "*.obj\n# a comment\n\n");

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK(matcher.isIgnored("foo.obj"));
    CHECK(matcher.isIgnored("src/nested/foo.obj"));
    CHECK_FALSE(matcher.isIgnored("readme.md"));

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("trailing-slash directory pattern ignores the directory and everything under it") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore2" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());
    minigit::fileutils::writeFile(path, "build/\n");

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK(matcher.isIgnored("build/output.bin"));
    CHECK(matcher.isIgnored("nested/build/x.txt"));
    CHECK_FALSE(matcher.isIgnored("buildscript.sh"));

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("loadFromFile on a missing .minigitignore ignores nothing") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore_missing" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK_FALSE(matcher.isIgnored("anything.txt"));
}
