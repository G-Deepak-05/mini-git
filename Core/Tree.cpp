#include "Core/Tree.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace minigit {

std::string Tree::build(ObjectStore& store, std::vector<TreeEntry> entries) {
    std::sort(entries.begin(), entries.end(),
              [](const TreeEntry& a, const TreeEntry& b) { return a.name < b.name; });

    std::ostringstream out;
    for (const auto& e : entries) {
        out << e.mode << ' ' << e.type << ' ' << e.sha << '\t' << e.name << '\n';
    }
    return store.writeObject(ObjectType::Tree, out.str());
}

std::vector<TreeEntry> Tree::parse(const std::string& payload) {
    std::vector<TreeEntry> entries;
    std::istringstream in(payload);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        size_t sp1 = line.find(' ');
        size_t sp2 = line.find(' ', sp1 + 1);
        size_t tab = line.find('\t', sp2 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos || tab == std::string::npos) {
            throw std::runtime_error("Tree::parse: malformed line '" + line + "'");
        }
        TreeEntry e;
        e.mode = line.substr(0, sp1);
        e.type = line.substr(sp1 + 1, sp2 - sp1 - 1);
        e.sha = line.substr(sp2 + 1, tab - sp2 - 1);
        e.name = line.substr(tab + 1);
        entries.push_back(std::move(e));
    }
    return entries;
}

} // namespace minigit
