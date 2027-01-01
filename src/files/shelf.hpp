// The folder that the user's brushes are kept in: a list of all of them, and a file for each one that was made or changed.
//
// Several windows of the app may have the same folder. So before a shelf writes the list, it looks whether that is still the
// one it knows, and if not, brings together what both have done (see `together`). It holds a lock on the folder while it does.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "files/brushes.hpp"
#include "files/json.hpp"
#include "files/together.hpp"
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
    // Writes what has changed in the library that came from here, and takes away files of brushes that are gone. A brush that
    // cannot be written does not keep the others from it: it is told, as in "“Sky”: it is too big". Throws BadFile if the
    // list cannot be written.
    std::vector<std::string> save(const paint::Library& library);
    // The library with what others have changed in the folder, if they have. Whoever takes it has saved all of its own before.
    std::optional<paint::Library> renewed();

private:
    using Kept = paint::Library::Kept;
    // Tells one state of a file or a folder from any other: its number on the disk, its size, and when it was changed.
    using Stamp = std::array<int64_t, 4>;
    // A file of a brush that this shelf has read or written.
    struct Seen {
        paint::Make make, origin;
        size_t print;  // of its bytes: only a file that still has them is overwritten or taken away
        Stamp stamp;
        bool whole;    // the library has all that is in it. If not, it is moved aside instead
    };
    class Turn;

    static Stamp stamp_of(const std::string& path);
    std::string path_of(const std::string& name) const { return folder_ + "/" + name; }
    std::pair<Stamp, Stamp> now() const { return {stamp_of(folder_), stamp_of(path_of(LIST))}; }
    const paint::Make* shipped(const std::string& id) const;  // the brush of the app with this id
    bool needs_file(const paint::Entry& e) const;
    bool knows_list() const;
    paint::Library read(std::vector<std::string>& faults);
    std::optional<Json> read_list(std::vector<std::string>& faults);
    Kept with_others(const Kept& mine);
    void write_list(const Kept& all);
    void write_brush(const paint::Entry& e);
    void drop_files();
    void put_away();
    void make_way(const std::string& path, std::optional<size_t> print);

    static constexpr const char* LIST = "library.json";

    std::string folder_;
    std::vector<paint::Library::Shipped> shipped_;
    Kept there_;                          // what the folder has, as far as this shelf knows
    Kept common_;                         // what the library of this window and the folder had in common the last time
    Json::Object strangers_;              // the sliders of brushes that are in the list, but not known here
    std::map<std::string, Seen> written_;  // by the id of the brush
    std::map<std::string, Ids> taken_;    // files that somebody put there, and the brushes that came from them. They are in the library now
    std::optional<std::string> listed_;   // what library.json holds. None if it is not there
    std::string unread_;                  // why that could not be read, if that is so
    bool keeps_list_ = false;             // it holds more than was understood, so it is not to be lost
    std::pair<Stamp, Stamp> seen_{};      // the folder and the list when this shelf last had to do with them
    bool news_ = false;                   // there is more in the folder than the library knows
};

}  // namespace files
