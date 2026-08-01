#include <doctest/doctest.h>
#include "Core/Blob.h"
#include "Core/ObjectStore.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("createFromFile stores file bytes as a blob and returns its id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_blob";
    std::filesystem::remove_all(dir);
    minigit::fileutils::writeFile(dir / "workdir" / "a.txt", "file contents");
    minigit::ObjectStore store(dir / ".minigit");

    std::string id = minigit::blob::createFromFile(store, dir / "workdir" / "a.txt");
    auto obj = store.readObject(id);

    CHECK(obj.type == minigit::ObjectType::Blob);
    CHECK(obj.payload == "file contents");

    std::filesystem::remove_all(dir);
}
