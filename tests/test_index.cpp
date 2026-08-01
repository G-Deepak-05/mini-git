#include <doctest/doctest.h>
#include "Core/Index.h"
#include <filesystem>

TEST_CASE("addEntry, save, and a fresh load round-trip entries sorted by path") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.addEntry({"100644", std::string(40, 'b'), 11, 1720000000, "z.txt"});
    index.addEntry({"100644", std::string(40, 'a'), 5, 1720000001, "a.txt"});
    index.save();

    minigit::Index reloaded(path);
    reloaded.load();
    const auto& entries = reloaded.entries();

    REQUIRE(entries.size() == 2);
    CHECK(entries.at("a.txt").sha == std::string(40, 'a'));
    CHECK(entries.at("z.txt").size == 11);

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("removeEntry drops a path and clear empties the index") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index_remove" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.addEntry({"100644", std::string(40, 'a'), 1, 1, "a.txt"});
    index.addEntry({"100644", std::string(40, 'b'), 1, 1, "b.txt"});
    index.removeEntry("a.txt");
    CHECK(index.entries().size() == 1);
    CHECK(index.entries().count("b.txt") == 1);

    index.clear();
    CHECK(index.entries().empty());

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("load on a nonexistent index file yields an empty index, not an error") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index_missing" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.load();
    CHECK(index.entries().empty());
}
