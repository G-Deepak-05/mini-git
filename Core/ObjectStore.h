#pragma once
#include <string>
#include <filesystem>

namespace minigit {

enum class ObjectType { Blob, Tree, Commit };

std::string objectTypeName(ObjectType type);
ObjectType parseObjectType(const std::string& name);

struct RawObject {
    ObjectType type;
    std::string payload;
};

class ObjectStore {
public:
    explicit ObjectStore(std::filesystem::path minigitDir);

    std::string writeObject(ObjectType type, const std::string& payload);
    RawObject readObject(const std::string& id) const;
    bool exists(const std::string& id) const;

private:
    std::filesystem::path objectsDir_;
    std::filesystem::path pathForId(const std::string& id) const;
};

} // namespace minigit
