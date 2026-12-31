// The folder that the user's brushes are kept in: a list of all of them, and a file for each one that was made or changed.
#pragma once

#include <map>
#include <optional>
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
    // A file of a brush that this shelf has read or written.
    struct Seen {
        paint::Make make, origin;
        size_t print;  // of its bytes: only a file that still has them is overwritten or taken away
        bool whole;    // or some of what is in it could not be read, and it is moved aside instead
    };
    std::string path_of(const std::string& name) const { return folder_ + "/" + name; }
    void make_way(const std::string& path, std::optional<size_t> print) const;

    std::string folder_;
    std::map<std::string, paint::Make> shipped_;  // the brushes of the app, by their ids
    std::map<std::string, Seen> written_;         // by the id of the brush
    std::vector<std::string> taken_;              // files that somebody put there, whose brushes are in the library now
    std::string listed_;                          // what library.json holds, as far as this shelf knows
    bool keeps_list_ = false;                     // library.json holds more than was understood, so it is not to be lost
};

}  // namespace files
