// tests/test_objectstore.cpp
#include <doctest/doctest.h>
#include "Core/ObjectStore.h"
#include "Utils/Compression.h"
#include "Utils/FileUtils.h"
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

TEST_CASE("large, highly-compressible payload exercises retry logic") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_large";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Create a large payload of repeated characters (highly compressible)
    // whose compressed size is much smaller than the decompressed size.
    std::string payload(8192, 'A');  // 8KB of 'A' compresses to ~50 bytes
    std::string id = store.writeObject(minigit::ObjectType::Blob, payload);
    CHECK(id.size() == 40);

    // Read it back; the retry logic must expand the buffer to fit the decompressed content
    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Blob);
    CHECK(obj.payload == payload);
    CHECK(obj.payload.size() == 8192);

    std::filesystem::remove_all(dir);
}

TEST_CASE("corrupted envelope with no null terminator throws promptly") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_nul";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Write a valid object first to create the directory structure
    std::string id = store.writeObject(minigit::ObjectType::Blob, "test");

    // Corrupt the object file by replacing its contents with garbage (no null terminator)
    auto path = dir / "objects" / id.substr(0, 2) / id.substr(2);
    minigit::fileutils::writeFile(path, "garbage_no_null_terminator_here");

    // Attempt to read should throw a clear, non-retried error
    CHECK_THROWS_AS(store.readObject(id), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("corrupted envelope with invalid header format throws promptly") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_header";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Write a valid object first
    std::string id = store.writeObject(minigit::ObjectType::Blob, "test");

    // Overwrite with an envelope that has a null terminator but no space in header
    auto path = dir / "objects" / id.substr(0, 2) / id.substr(2);
    std::string badEnvelope = "blobno_space_here\0payload";
    std::string compressed = minigit::zlib_compress(badEnvelope);
    minigit::fileutils::writeFile(path, compressed);

    // Should throw promptly with clear message, not retry 20 times
    CHECK_THROWS_AS(store.readObject(id), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("corrupted envelope with invalid size throws promptly") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_size";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Write a valid object first
    std::string id = store.writeObject(minigit::ObjectType::Blob, "test");

    // Overwrite with an envelope with invalid size (non-numeric)
    auto path = dir / "objects" / id.substr(0, 2) / id.substr(2);
    std::string badEnvelope = "blob invalid_size\0payload";
    std::string compressed = minigit::zlib_compress(badEnvelope);
    minigit::fileutils::writeFile(path, compressed);

    // Should throw promptly with clear message about invalid size
    CHECK_THROWS_AS(store.readObject(id), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("readObject on nonexistent id throws") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_not_exist";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Try to read an object that was never written
    std::string fakeId = std::string(40, 'a');
    CHECK_THROWS_AS(store.readObject(fakeId), std::runtime_error);

    std::filesystem::remove_all(dir);
}
