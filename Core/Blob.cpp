#include "Core/Blob.h"
#include "Utils/FileUtils.h"

namespace minigit::blob {

std::string createFromFile(ObjectStore& store, const std::filesystem::path& filePath) {
    std::string content = fileutils::readFile(filePath);
    return store.writeObject(ObjectType::Blob, content);
}

} // namespace minigit::blob
