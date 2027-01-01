#include "app/keeper.hpp"

#include <system_error>

#include "app/faults.hpp"
#include "app/studio.hpp"
#include "app/worker.hpp"

namespace app {

namespace {

constexpr uint64_t REST_NS = 1'000'000'000;    // after the last change. A slider that is pulled changes the library all the time
constexpr uint64_t AGAIN_NS = 20'000'000'000;  // after a fault

}  // namespace

std::vector<std::string> Keeper::open(App& app, const std::string& folder, const std::function<void()>& meanwhile) {
    finish(app);
    struct Reading {
        std::optional<files::Shelf> shelf;
        std::optional<files::Shelf::Loaded> loaded;
        std::string why;
    };
    Worker<Reading> reader([](Reading& r) { r.why = fault_of([&] { r.loaded = r.shelf->load(paint::shipped_brushes()); }); });
    reader.add({files::Shelf(folder), {}, {}});
    while (meanwhile && !reader.is_done()) meanwhile();
    Reading r = reader.take();
    shelf_ = std::move(r.shelf);
    const bool is_read = r.loaded.has_value();
    app.show_library(is_read ? std::move(r.loaded->library) : paint::Library(paint::shipped_brushes()));
    std::vector<std::string> faults;
    if (is_read) faults = std::move(r.loaded->faults);
    else faults.push_back("The brushes in " + folder + " could not be read: " + r.why);
    if (folder.empty()) shelf_.reset();
    seen_ = saved_ = app.library.state();
    fault_.clear();
    told_.clear();
    return faults;
}

// Another window of the app may have saved other brushes.
void Keeper::renew(App& app) {
    fault_of([&] {
        if (auto other = shelf_->renewed()) app.renew_library(std::move(*other));
    });
    seen_ = saved_ = app.library.state();
}

void Keeper::keep(App& app, uint64_t now_ns) {
    if (!shelf_ || (works_ && !done_)) return;
    if (works_) {
        take_outcome();
        if (!fault_.empty()) due_ns_ = now_ns + AGAIN_NS;
        if (!fault_.empty() && fault_ != told_) app.say(fault_);
        told_ = fault_;
    }
    if (const uint64_t now = app.library.state(); now != seen_) {
        seen_ = now;
        due_ns_ = now_ns + REST_NS;
    }
    if (app.is_busy()) return;
    // What is held, typed, picked a file for or open in the studio is one of the brushes that are there now. Nothing is lost
    // meanwhile, as the shelf brings together what is saved.
    if (is_done() && !app.is_holding() && !app.is_writing() && !app.is_waiting() && !app.studio) renew(app);
    if (!is_done() && now_ns >= due_ns_) start(app);
}

std::optional<uint64_t> Keeper::due() const { return shelf_ && !is_done() ? std::optional(due_ns_) : std::nullopt; }

void Keeper::start(const App& app) {
    copy_ = app.library;
    copied_ = app.library.state();
    done_ = false;
    works_ = true;
    try {
        thread_ = std::thread([this] { save(); });
    } catch (const std::system_error&) {  // no thread to be had
        save();
    }
}

void Keeper::save() {
    std::vector<std::string> brushes;
    const std::string why = fault_of([&] { brushes = shelf_->save(*copy_); });
    listed_ = why.empty();
    outcome_ = !why.empty() ? "Could not save your brushes: " + why : brushes.empty() ? "" : "Could not save " + brushes.front();
    if (const size_t more = brushes.size(); more > 1) outcome_ += ". The same goes for " + std::to_string(more - 1) + " more";
    copy_.reset();
    done_ = true;
}

void Keeper::wait() {
    if (thread_.joinable()) thread_.join();
}

void Keeper::take_outcome() {
    wait();
    works_ = false;
    fault_ = outcome_;
    if (listed_) saved_ = copied_;
}

bool Keeper::has_finished(const App& app) {
    if (!shelf_) return true;
    if (works_ && !done_) return false;
    if (works_) {
        take_outcome();
        told_ = fault_;
        if (!fault_.empty()) return true;
    }
    if (fault_.empty() && app.library.state() == saved_) return true;
    start(app);
    return false;
}

std::string Keeper::finish(const App& app) {
    while (!has_finished(app)) wait();
    return shelf_ ? fault_ : "";
}

}  // namespace app
