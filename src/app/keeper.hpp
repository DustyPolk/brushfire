// Keeps the user's brushes in a folder: loads them when the app starts, and saves them when something has changed.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "app/app.hpp"
#include "files/shelf.hpp"

namespace app {

class Keeper {
public:
    Keeper() = default;  // keeps nothing
    ~Keeper() { wait(); }
    Keeper(const Keeper&) = delete;
    Keeper& operator=(const Keeper&) = delete;

    // Gives the app the brushes that are in a folder, and keeps them there from now on. An empty path keeps nothing. Tells
    // what could not be read, for people.
    std::vector<std::string> open(App& app, const std::string& folder);
    // Saves the library beside the app, if it has changed and nothing more has happened to it for a moment. If another window
    // of the app has saved other brushes meanwhile, the app gets those.
    void keep(App& app, uint64_t now_ns);
    void hurry() { due_ns_ = 0; }  // whoever goes on in another window may be faster than that moment
    std::optional<uint64_t> due() const;  // when it is time for that
    bool is_at_it() const { return works_; }
    void wait();  // until what is being saved is saved
    // The app ends, so what is not saved yet cannot wait. Tells why it could not be saved, or nothing.
    std::string finish(const App& app);

private:
    void renew(App& app);
    void save();
    void take_outcome();

    std::string folder_;
    std::optional<files::Shelf> shelf_;
    uint64_t seen_ = 0, saved_ = 0;  // the state of the library when it was looked at last, and that of the one in the folder
    uint64_t due_ns_ = 0;
    bool told_ = false;              // that it cannot be saved
    // These belong to the thread while it is at it.
    std::optional<paint::Library> copy_;
    uint64_t copied_ = 0;            // its state
    std::string fault_;
    std::optional<std::filesystem::file_time_type> changed_;  // when the folder was changed last, as far as this app knows
    std::atomic<bool> done_ = false;
    bool works_ = false;             // nobody has looked yet what came of the last time
    std::thread thread_;
};

}  // namespace app
