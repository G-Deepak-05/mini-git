// tests/test_fileutils.cpp
#include <doctest/doctest.h>
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("writeFile then readFile round-trips content, creating parent dirs") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_fileutils";
    std::filesystem::remove_all(dir);
    auto file = dir / "nested" / "a.txt";

    minigit::fileutils::writeFile(file, "hello");
    CHECK(minigit::fileutils::readFile(file) == "hello");

    std::filesystem::remove_all(dir);
}

TEST_CASE("listFilesRecursive finds nested files, sorted, relative paths") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_listfiles";
    std::filesystem::remove_all(dir);
    minigit::fileutils::writeFile(dir / "b.txt", "b");
    minigit::fileutils::writeFile(dir / "sub" / "a.txt", "a");

    auto files = minigit::fileutils::listFilesRecursive(dir);
    std::vector<std::string> rel;
    for (auto& p : files) rel.push_back(p.string());
    std::sort(rel.begin(), rel.end());

    REQUIRE(rel.size() == 2);
    CHECK(rel[0] == "b.txt");
    CHECK(rel[1] == std::string("sub") + "/" + "a.txt");

    std::filesystem::remove_all(dir);
}
