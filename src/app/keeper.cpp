#include "app/keeper.hpp"

#include <system_error>

#include "app/faults.hpp"

namespace app {

namespace {

constexpr uint64_t REST_NS = 1'000'000'000;    // after the last change. A slider that is pulled changes the library all the time
constexpr uint64_t AGAIN_NS = 20'000'000'000;  // after a fault

}  // namespace

std::vector<std::string> Keeper::open(App& app, const std::string& folder) {
    finish(app);
    shelf_.reset();
    std::vector<std::string> faults;
    const std::string why = fault_of([&] {
        files::Shelf shelf(folder);
        files::Shelf::Loaded loaded = shelf.load(paint::shipped_brushes());
        app.show_library(std::move(loaded.library));
        faults = std::move(loaded.faults);
        if (!folder.empty()) shelf_ = std::move(shelf);
    });
    // Whatever is there stays as it is, so that nothing is lost for good.
    if (!why.empty())
        faults.push_back("The brushes in " + folder + " could not be read: " + why +
                         ". Nothing is saved there now, so what you change is lost when the app closes.");
    seen_ = saved_ = app.library.state();
    told_ = false;
    return faults;
}

void Keeper::keep(App& app, uint64_t now_ns) {
    if (!shelf_ || (works_ && !done_)) return;
    if (works_) {
        take_outcome();
        if (!fault_.empty()) {
            due_ns_ = now_ns + AGAIN_NS;
            if (!told_) app.say("Could not save your brushes: " + fault_);
        }
        told_ = !fault_.empty();
    }
    if (const uint64_t now = app.library.state(); now != seen_) {
        seen_ = now;
        due_ns_ = now_ns + REST_NS;
    }
    if (seen_ == saved_ || now_ns < due_ns_ || app.is_busy()) return;
    copy_ = app.library;
    copied_ = seen_;
    done_ = false;
    works_ = true;
    try {
        thread_ = std::thread([this] { save(); });
    } catch (const std::system_error&) {  // no thread to be had
        save();
    }
}

std::optional<uint64_t> Keeper::due() const { return shelf_ && seen_ != saved_ ? std::optional(due_ns_) : std::nullopt; }

void Keeper::save() {
    fault_ = fault_of([&] { shelf_->save(*copy_); });
    copy_.reset();
    done_ = true;
}

void Keeper::wait() {
    if (thread_.joinable()) thread_.join();
}

void Keeper::take_outcome() {
    wait();
    works_ = false;
    if (fault_.empty()) saved_ = copied_;
}

std::string Keeper::finish(const App& app) {
    if (!shelf_) return {};
    if (works_) take_outcome();
    if (app.library.state() == saved_) return {};
    copy_ = app.library;
    copied_ = app.library.state();
    save();
    take_outcome();
    return fault_;
}

}  // namespace app
