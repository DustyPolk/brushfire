// What readers of foreign brushes cannot take over, for people to read.
#pragma once

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace files {

// Many brushes of a set often lack the same, and that is told once.
struct Lost {
    std::string brush;  // the one that is read right now
    std::vector<std::pair<std::string, std::vector<std::string>>> things;  // and which brushes have lost each of them

    void add(const std::string& thing) {
        auto it = std::find_if(things.begin(), things.end(), [&](const auto& t) { return t.first == thing; });
        if (it == things.end()) it = things.insert(it, {thing, {}});
        if (it->second.empty() || it->second.back() != brush) it->second.push_back(brush);
    }
    // For people: a line for each thing. If there are several brushes, it says which ones.
    std::vector<std::string> lines(bool several) const {
        constexpr size_t NAMED = 3;
        std::vector<std::string> out;
        for (const auto& [thing, brushes] : things) {
            std::string line = thing;
            if (several) {
                for (size_t i = 0; i < std::min(brushes.size(), NAMED); i++) line += (i == 0 ? " (“" : ", “") + brushes[i] + "”";
                line += brushes.size() > NAMED ? " and " + std::to_string(brushes.size() - NAMED) + " more)" : ")";
            }
            out.push_back(line);
        }
        return out;
    }
};

}  // namespace files
