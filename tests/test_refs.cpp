#include <doctest/doctest.h>
#include "Core/Refs.h"
#include <filesystem>

TEST_CASE("createBranch then resolveBranch returns the commit sha") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.createBranch("main", std::string(40, 'a'));
    auto resolved = refs.resolveBranch("main");
    REQUIRE(resolved.has_value());
    CHECK(*resolved == std::string(40, 'a'));

    std::filesystem::remove_all(dir);
}

TEST_CASE("resolveBranch on an unknown branch returns nullopt") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_unknown";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);
    CHECK_FALSE(refs.resolveBranch("nope").has_value());
    std::filesystem::remove_all(dir);
}

TEST_CASE("updateBranch moves an existing branch pointer, listBranches sees it, deleteBranch removes it") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_update";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.createBranch("main", std::string(40, 'a'));
    refs.updateBranch("main", std::string(40, 'b'));
    CHECK(*refs.resolveBranch("main") == std::string(40, 'b'));

    refs.createBranch("feature", std::string(40, 'c'));
    auto branches = refs.listBranches();
    CHECK(branches.size() == 2);

    refs.deleteBranch("feature");
    CHECK(refs.listBranches().size() == 1);

    std::filesystem::remove_all(dir);
}

TEST_CASE("HEAD defaults to attached-to-branch and can be moved or detached") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_head";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.setHeadToBranch("main");
    auto head = refs.getHead();
    CHECK_FALSE(head.detached);
    CHECK(head.value == "main");

    refs.setHeadDetached(std::string(40, 'd'));
    head = refs.getHead();
    CHECK(head.detached);
    CHECK(head.value == std::string(40, 'd'));

    std::filesystem::remove_all(dir);
}
