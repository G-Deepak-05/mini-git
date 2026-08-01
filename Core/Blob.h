#pragma once
#include "Core/ObjectStore.h"
#include <filesystem>
#include <string>

namespace minigit::blob {
std::string createFromFile(ObjectStore& store, const std::filesystem::path& filePath);
}
