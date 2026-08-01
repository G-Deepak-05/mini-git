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

TEST_CASE("corrupted envelope with no null terminator throws promptly from parsing") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_nul";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Create a malformed envelope with no null terminator (valid zlib, invalid envelope format)
    std::string badEnvelope = "blob 11hello world";  // Missing null between header and payload
    std::string compressed = minigit::zlib_compress(badEnvelope);

    // Write to a synthetic object path (doesn't need to be a real SHA-1)
    std::string fakeId = std::string(40, 'a');
    auto path = dir / "objects" / fakeId.substr(0, 2) / fakeId.substr(2);
    minigit::fileutils::ensureDir(path.parent_path());
    minigit::fileutils::writeFile(path, compressed);

    // Should throw promptly from envelope parsing (no null terminator check at line 72-74)
    // not from retry loop; would take 1+ second if retrying
    CHECK_THROWS_AS(store.readObject(fakeId), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("corrupted envelope with invalid header format throws promptly from parsing") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_header";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Create a malformed envelope with no space in header (valid zlib, invalid envelope)
    // Proper format is "blob 11\0payload", but we use "blob11\0payload" (no space)
    std::string badEnvelope;
    badEnvelope += "blob11";  // No space between type and size
    badEnvelope += '\0';      // Embedded null separator
    badEnvelope += "payload";
    std::string compressed = minigit::zlib_compress(badEnvelope);

    std::string fakeId = std::string(40, 'b');
    auto path = dir / "objects" / fakeId.substr(0, 2) / fakeId.substr(2);
    minigit::fileutils::ensureDir(path.parent_path());
    minigit::fileutils::writeFile(path, compressed);

    // Should throw promptly from header-format validation at line 78-80
    // not from retry loop
    CHECK_THROWS_AS(store.readObject(fakeId), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("corrupted envelope with invalid size throws promptly from parsing") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_corrupt_size";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    // Create a malformed envelope with non-numeric size (valid zlib, invalid envelope)
    // Proper format is "blob 11\0payload", but we use "blob invalid\0payload" (non-numeric size)
    std::string badEnvelope;
    badEnvelope += "blob invalid";  // Space exists but size is non-numeric
    badEnvelope += '\0';            // Embedded null separator
    badEnvelope += "payload";
    std::string compressed = minigit::zlib_compress(badEnvelope);

    std::string fakeId = std::string(40, 'c');
    auto path = dir / "objects" / fakeId.substr(0, 2) / fakeId.substr(2);
    minigit::fileutils::ensureDir(path.parent_path());
    minigit::fileutils::writeFile(path, compressed);

    // Should throw promptly from stoul validation at line 87-91
    // not from retry loop
    CHECK_THROWS_AS(store.readObject(fakeId), std::runtime_error);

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
