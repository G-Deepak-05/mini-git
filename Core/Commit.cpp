#include "Core/Commit.h"
#include <sstream>
#include <stdexcept>

namespace minigit {

std::string Commit::serialize(const CommitData& data) {
    std::ostringstream out;
    out << "tree " << data.tree << '\n';
    for (const auto& p : data.parents) {
        out << "parent " << p << '\n';
    }
    out << "author " << data.authorName << ' ' << data.authorEmail << ' '
        << data.timestamp << '\n';
    out << "message\n\n" << data.message;
    return out.str();
}

CommitData Commit::parse(const std::string& payload) {
    CommitData data;
    std::istringstream in(payload);
    std::string line;

    if (!std::getline(in, line) || line.rfind("tree ", 0) != 0) {
        throw std::runtime_error("Commit::parse: missing tree line");
    }
    data.tree = line.substr(5);

    std::streampos posBeforeLine = in.tellg();
    while (std::getline(in, line)) {
        if (line.rfind("parent ", 0) == 0) {
            data.parents.push_back(line.substr(7));
            posBeforeLine = in.tellg();
            continue;
        }
        break;
    }

    if (line.rfind("author ", 0) != 0) {
        throw std::runtime_error("Commit::parse: missing author line");
    }
    std::string rest = line.substr(7);
    size_t lastSpace = rest.find_last_of(' ');
    size_t secondLastSpace = rest.find_last_of(' ', lastSpace - 1);
    data.authorName = rest.substr(0, secondLastSpace);
    data.authorEmail = rest.substr(secondLastSpace + 1, lastSpace - secondLastSpace - 1);
    data.timestamp = std::stoll(rest.substr(lastSpace + 1));

    std::getline(in, line); // "message" marker
    std::getline(in, line); // blank line
    std::ostringstream messageBody;
    bool first = true;
    while (std::getline(in, line)) {
        if (!first) messageBody << '\n';
        messageBody << line;
        first = false;
    }
    data.message = messageBody.str();

    (void)posBeforeLine;
    return data;
}

std::string Commit::create(ObjectStore& store, const CommitData& data) {
    return store.writeObject(ObjectType::Commit, serialize(data));
}

} // namespace minigit
