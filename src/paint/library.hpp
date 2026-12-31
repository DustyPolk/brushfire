// The user's brushes: in sets, as the library shows them. It knows no files.
#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "paint/brush.hpp"

namespace paint {

// A brush whose recipe is another one now. Its sliders stay, unless they begin elsewhere now or cannot stand there.
Brush adapted(Brush b, const Make& make);

// A brush that the user has.
struct Entry {
    std::string id;         // small letters, digits and dashes. It never changes, and files are named by it
    Brush brush;            // what it is like now, and how its sliders were left
    Make origin;            // what "Reset" makes of it: as it came, or as it was when its reset point was set
    bool built_in = false;  // it came with the app, so it can be brought back
    bool is_changed() const { return !(*brush.make == *origin); }
};
struct Set {
    std::string id, name;
    std::vector<std::string> brushes = {};  // by their ids
    bool operator==(const Set&) const = default;
};

class Library {
public:
    static constexpr size_t MOST_PINS = 9, MOST_RECENT = 8;

    struct Shipped { std::string id, set; Make make; };  // a brush that comes with the app, and the name of its set
    // With these brushes, of which the first ones are pinned. There has to be one at least.
    explicit Library(std::vector<Shipped> shipped, size_t pins = 6);

    const std::vector<Set>& sets() const { return sets_; }
    const Set* set(std::string_view id) const;             // nullptr if there is none, like all of these
    const Set* set_of(std::string_view brush) const;
    const Entry* find(std::string_view id) const;
    size_t count() const { return entries_.size(); }       // never 0
    // The brushes with all of these words in their name or in that of their set, in the order of the sets.
    std::vector<std::string> search(std::string_view words) const;

    // Those that are always at hand: in the Brush panel, and on the keys 1 to 9.
    const std::vector<std::string>& pins() const { return pins_; }
    bool is_pinned(std::string_view id) const;
    bool pin(std::string_view id, bool on);        // says false if there are too many
    void move_pin(std::string_view id, size_t to);
    const std::vector<std::string>& recent() const { return recent_; }  // the last one first
    void use(std::string_view id);                 // puts it there

    // All of these leave alone what they do not know.
    std::string add(const Recipe& recipe, std::string_view set, std::optional<size_t> at = {});  // gives its id. In the first set if there is no such one
    std::string copy(std::string_view id);         // next to it, with the next number
    void change(std::string_view id, const Recipe& recipe);  // what the studio saves
    void reset(std::string_view id);
    void set_origin(std::string_view id);          // from now on "Reset" leads here
    void rename(std::string_view id, const std::string& name);
    bool remove(std::string_view id);              // says false if there is no other one
    void move(std::string_view id, std::string_view set, size_t to);
    Brush* sliders(std::string_view id);           // to change size, opacity and so on, but not what it is like
    std::string add_set(const std::string& name, std::optional<size_t> at = {});
    void rename_set(std::string_view id, const std::string& name);
    bool remove_set(std::string_view id);          // with its brushes. Says false if there would be none left
    void move_set(std::string_view id, size_t to);
    // What was removed last comes back to where it was. Says whether there was something.
    bool bring_back();
    std::optional<std::string> removed_last() const;  // the name of that, if there is something
    void remember(const Library& before) { gone_ = before.gone_; }  // what was removed from that one can come back to this one
    // All brushes that came with the app and are not there any more. Says how many came back.
    size_t bring_back_shipped();
    size_t missing() const;                        // so many would

    uint64_t state() const;                        // another number after any change that is worth saving

    // For whoever keeps it in files.
    struct Kept {
        std::vector<Entry> entries;
        std::vector<Set> sets;
        std::vector<std::string> pins, recent;
        std::vector<std::string> removed;          // of the brushes that came with the app, those that the user does not want
        uint64_t next = 1;                         // new ids are numbered from here
    };
    Kept kept() const;
    // Whatever does not fit together is mended: brushes in no set go to one named "Found", unknown ids are dropped, and
    // brushes that are new in this version of the app come into their sets.
    static Library of(Kept kept, std::vector<Shipped> shipped);

private:
    struct Gone {
        std::optional<Set> set;     // a whole set, and where it was
        size_t at = 0;
        std::vector<Entry> entries;
        std::string from;           // or one brush, and the set that it was in
        std::vector<std::string> pins;
    };
    Library() = default;
    Set* open_set(std::string_view id);
    void ship(const Shipped& s);
    std::string fresh_id(const std::string& kind);
    void forget(std::string_view id);

    std::vector<Shipped> shipped_;
    std::vector<Set> sets_;
    std::map<std::string, Entry, std::less<>> entries_;
    std::vector<std::string> pins_, recent_;
    std::set<std::string, std::less<>> removed_;
    std::vector<Gone> gone_;
    uint64_t next_ = 1, state_ = 0;
};

// The brushes that come with the app, set by set.
std::vector<Library::Shipped> shipped_brushes();

}  // namespace paint
