#include <doctest/doctest.h>
#include "Core/Tree.h"
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("Tree::build sorts entries by name and Tree::parse recovers them") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_tree";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::vector<minigit::TreeEntry> entries = {
        {"100644", "blob", std::string(40, 'b'), "readme.md"},
        {"040000", "tree", std::string(40, 't'), "src"},
        {"100644", "blob", std::string(40, 'a'), "main.cpp"},
    };

    std::string id = minigit::Tree::build(store, entries);
    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Tree);

    auto parsed = minigit::Tree::parse(obj.payload);
    REQUIRE(parsed.size() == 3);
    CHECK(parsed[0].name == "main.cpp");
    CHECK(parsed[1].name == "readme.md");
    CHECK(parsed[2].name == "src");
    CHECK(parsed[2].mode == "040000");
}

TEST_CASE("Tree::build is deterministic regardless of input order") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_tree_determinism";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::vector<minigit::TreeEntry> a = {
        {"100644", "blob", std::string(40, '1'), "z.txt"},
        {"100644", "blob", std::string(40, '2'), "a.txt"},
    };
    std::vector<minigit::TreeEntry> b = {
        {"100644", "blob", std::string(40, '2'), "a.txt"},
        {"100644", "blob", std::string(40, '1'), "z.txt"},
    };

    CHECK(minigit::Tree::build(store, a) == minigit::Tree::build(store, b));
}

TEST_CASE("Tree::flatten recursively walks nested subtrees into a flat path->sha map") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_tree_flatten";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::string rootShaId(40, 'a');
    std::string nestedShaId(40, 'b');
    std::string deepShaId(40, 'c');

    // src/deep/deep.txt
    std::vector<minigit::TreeEntry> deepEntries = {
        {"100644", "blob", deepShaId, "deep.txt"},
    };
    std::string deepTreeId = minigit::Tree::build(store, deepEntries);

    // src/{nested.txt, deep/}
    std::vector<minigit::TreeEntry> srcEntries = {
        {"100644", "blob", nestedShaId, "nested.txt"},
        {"040000", "tree", deepTreeId, "deep"},
    };
    std::string srcTreeId = minigit::Tree::build(store, srcEntries);

    // root: {readme.md, src/}
    std::vector<minigit::TreeEntry> rootEntries = {
        {"100644", "blob", rootShaId, "readme.md"},
        {"040000", "tree", srcTreeId, "src"},
    };
    std::string rootTreeId = minigit::Tree::build(store, rootEntries);

    auto flat = minigit::Tree::flatten(store, rootTreeId);

    REQUIRE(flat.size() == 3);
    CHECK(flat.at("readme.md") == rootShaId);
    CHECK(flat.at("src/nested.txt") == nestedShaId);
    CHECK(flat.at("src/deep/deep.txt") == deepShaId);
    // Directory entries must not appear in the flattened result.
    CHECK(flat.count("src") == 0);
    CHECK(flat.count("src/deep") == 0);
}
