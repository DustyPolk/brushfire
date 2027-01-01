// Keeps the user's brushes in a folder: loads them when the app starts, and saves them when something has changed.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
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
    // what could not be read, for people. As long as it reads, it calls `meanwhile` over and over.
    std::vector<std::string> open(App& app, const std::string& folder, const std::function<void()>& meanwhile = {});
    // Saves the library beside the app, if it has changed and nothing more has happened to it for a moment. If another window
    // of the app has saved other brushes meanwhile, the app gets those.
    void keep(App& app, uint64_t now_ns);
    void hurry() { due_ns_ = 0; }  // whoever goes on in another window may be faster than that moment
    std::optional<uint64_t> due() const;  // when it is time for that
    bool is_at_it() const { return works_; }
    void wait();  // until what is being saved is saved

    // The app is about to end, so what is not saved yet cannot wait. This saves it beside the app, and says true once there is
    // nothing more to do. `fault` tells then what could not be saved and why, for people, or nothing.
    bool has_finished(const App& app);
    const std::string& fault() const { return fault_; }
    // The same while the app waits. Tells the fault.
    std::string finish(const App& app);

private:
    void renew(App& app);
    void start(const App& app);
    void save();
    void take_outcome();
    bool is_done() const { return seen_ == saved_ && fault_.empty(); }

    std::optional<files::Shelf> shelf_;  // belongs to the thread while it is at it, like the next three
    std::optional<paint::Library> copy_;
    std::string outcome_;                // what could not be saved
    bool listed_ = false;                // all but single brushes was saved
    uint64_t seen_ = 0, saved_ = 0;  // the state of the library when it was looked at last, and that of the one in the folder
    uint64_t copied_ = 0;            // that of the copy
    uint64_t due_ns_ = 0;
    std::string fault_, told_;       // of the last time, and what the user knows of
    std::atomic<bool> done_ = false;
    bool works_ = false;             // nobody has looked yet what came of the last time
    std::thread thread_;
};

}  // namespace app
