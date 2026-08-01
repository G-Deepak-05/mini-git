#include "Core/ObjectStore.h"
#include "Utils/SHA1.h"
#include "Utils/Compression.h"
#include "Utils/FileUtils.h"
#include <stdexcept>

namespace minigit {

std::string objectTypeName(ObjectType type) {
    switch (type) {
        case ObjectType::Blob: return "blob";
        case ObjectType::Tree: return "tree";
        case ObjectType::Commit: return "commit";
    }
    throw std::runtime_error("objectTypeName: unknown type");
}

ObjectType parseObjectType(const std::string& name) {
    if (name == "blob") return ObjectType::Blob;
    if (name == "tree") return ObjectType::Tree;
    if (name == "commit") return ObjectType::Commit;
    throw std::runtime_error("parseObjectType: unknown type '" + name + "'");
}

ObjectStore::ObjectStore(std::filesystem::path minigitDir)
    : objectsDir_(std::move(minigitDir) / "objects") {
    fileutils::ensureDir(objectsDir_);
}

std::filesystem::path ObjectStore::pathForId(const std::string& id) const {
    return objectsDir_ / id.substr(0, 2) / id.substr(2);
}

std::string ObjectStore::writeObject(ObjectType type, const std::string& payload) {
    std::string header = objectTypeName(type) + " " + std::to_string(payload.size());
    std::string envelope = header + '\0' + payload;
    std::string id = sha1_hex(envelope);

    auto path = pathForId(id);
    if (!std::filesystem::exists(path)) {
        std::string compressed = zlib_compress(envelope);
        fileutils::writeFile(path, compressed);
    }
    return id;
}

RawObject ObjectStore::readObject(const std::string& id) const {
    auto path = pathForId(id);
    std::string compressed = fileutils::readFile(path);

    // Decompress in growing steps since we don't store the envelope size
    // separately; start from a reasonable guess and grow until it fits.
    size_t guess = compressed.size() * 4 + 64;
    for (int attempt = 0; attempt < 20; ++attempt) {
        try {
            std::string envelope = zlib_decompress(compressed, guess);
            size_t nul = envelope.find('\0');
            if (nul == std::string::npos) {
                throw std::runtime_error("readObject: corrupt envelope for " + id);
            }
            std::string header = envelope.substr(0, nul);
            size_t space = header.find(' ');
            std::string typeName = header.substr(0, space);
            size_t declaredSize = std::stoul(header.substr(space + 1));
            std::string payload = envelope.substr(nul + 1, declaredSize);
            return RawObject{parseObjectType(typeName), payload};
        } catch (const std::runtime_error&) {
            guess *= 2;
        }
    }
    throw std::runtime_error("readObject: failed to decompress object " + id);
}

bool ObjectStore::exists(const std::string& id) const {
    return std::filesystem::exists(pathForId(id));
}

} // namespace minigit
