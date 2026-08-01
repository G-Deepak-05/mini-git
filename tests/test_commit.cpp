#include <doctest/doctest.h>
#include "Core/Commit.h"
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("Commit::serialize then Commit::parse round-trips a root commit") {
    minigit::CommitData data;
    data.tree = std::string(40, 'a');
    data.parents = {};
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000000;
    data.message = "Initial commit";

    std::string payload = minigit::Commit::serialize(data);
    minigit::CommitData parsed = minigit::Commit::parse(payload);

    CHECK(parsed.tree == data.tree);
    CHECK(parsed.parents.empty());
    CHECK(parsed.authorName == data.authorName);
    CHECK(parsed.authorEmail == data.authorEmail);
    CHECK(parsed.timestamp == data.timestamp);
    CHECK(parsed.message == data.message);
}

TEST_CASE("Commit::parse recovers two parents for a merge commit") {
    minigit::CommitData data;
    data.tree = std::string(40, 'b');
    data.parents = {std::string(40, '1'), std::string(40, '2')};
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000001;
    data.message = "Merge branch 'feature'";

    auto parsed = minigit::Commit::parse(minigit::Commit::serialize(data));
    REQUIRE(parsed.parents.size() == 2);
    CHECK(parsed.parents[0] == std::string(40, '1'));
    CHECK(parsed.parents[1] == std::string(40, '2'));
}

TEST_CASE("Commit::create stores the commit and returns a readable id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_commit_create";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    minigit::CommitData data;
    data.tree = std::string(40, 'c');
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000002;
    data.message = "Added login page";

    std::string id = minigit::Commit::create(store, data);
    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Commit);

    std::filesystem::remove_all(dir);
}
