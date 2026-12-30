// The folder that the user's brushes are kept in: a list of all of them, and a file for each one that was made or changed.
#pragma once

#include <map>
#include <string>
#include <vector>

#include "files/brushes.hpp"
#include "paint/library.hpp"

namespace files {

class Shelf {
public:
    // What is in a folder. If there is no folder yet, there is nothing in it. An empty path keeps nothing at all.
    explicit Shelf(std::string folder) : folder_(std::move(folder)) {}
    static std::string usual_folder();  // by XDG_DATA_HOME, or in the home folder. Empty if there is none

    struct Loaded {
        paint::Library library;
        std::vector<std::string> faults;  // files that could not be read, for people. They stay where they are
    };
    // Brushes that came with the app are in there too, the way the user left them.
    Loaded load(const std::vector<paint::Library::Shipped>& shipped);
    // Writes what has changed since the last time, and takes away files of brushes that are gone. Throws BadFile.
    void save(const paint::Library& library);

private:
    std::string folder_;
    std::map<std::string, paint::Make> written_;  // what each file holds, by the id of its brush
};

}  // namespace files
