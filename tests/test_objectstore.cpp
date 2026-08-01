// tests/test_objectstore.cpp
#include <doctest/doctest.h>
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("writeObject then readObject round-trips a blob payload") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::string id = store.writeObject(minigit::ObjectType::Blob, "hello world");
    CHECK(id.size() == 40);
    CHECK(store.exists(id));

    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Blob);
    CHECK(obj.payload == "hello world");

    std::filesystem::remove_all(dir);
}

TEST_CASE("identical content produces the same object id (deduplication)") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_dedupe";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::string id1 = store.writeObject(minigit::ObjectType::Blob, "same content");
    std::string id2 = store.writeObject(minigit::ObjectType::Blob, "same content");
    CHECK(id1 == id2);

    std::filesystem::remove_all(dir);
}

TEST_CASE("exists returns false for an unknown id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_missing";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);
    CHECK_FALSE(store.exists(std::string(40, '0')));
    std::filesystem::remove_all(dir);
}
