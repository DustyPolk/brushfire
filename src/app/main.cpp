// Brushfire: a few brushes, a palette, and a canvas without edges.
#include <signal.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#include "app/brush_files.hpp"
#include "app/desk.hpp"

namespace {

using namespace app;

// How long to wait before looking again whether a file was picked or read, or whether a copy is made.
constexpr uint64_t LOOK_NS = 40'000'000, COPY_LOOK_NS = 4'000'000, FOREVER = std::numeric_limits<uint64_t>::max();
// So long a picture waits for what has happened before it. A brush may need longer for each move than the hand does.
constexpr uint64_t TAKING_NS = 30'000'000;
constexpr uint64_t MOMENT_NS = 300'000'000;  // nobody minds an empty window that long

// Makes the copies of what is not saved beside the app, so that nobody has to wait for the disk.
class Copier {
public:
    explicit Copier(Desk& d) : d_(d) {}
    ~Copier() { if (thread_.joinable()) thread_.join(); }
    Copier(const Copier&) = delete;
    Copier& operator=(const Copier&) = delete;

    bool is_at_it() const { return thread_.joinable(); }

    void keep() {
        if (is_at_it() && !done_) return;
        take();
        if (d_.over || d_.app.is_busy()) return;
        auto job = d_.next_copy(SDL_GetTicksNS());
        if (!job) return;
        job_ = std::move(*job);
        done_ = false;
        try {
            thread_ = std::thread([this] {
                job_.run();
                done_ = true;
            });
        } catch (const std::system_error&) {  // no thread to be had
            job_.run();
            d_.take_copy(std::move(job_));
        }
    }
    void take() {  // waits for the copy that is being made
        if (!is_at_it()) return;
        thread_.join();
        d_.take_copy(std::move(job_));
    }

private:
    Desk& d_;
    files::Job job_;  // belongs to the thread until that is done
    std::atomic<bool> done_ = false;
    std::thread thread_;
};

// How many milliseconds to wait for something to happen. Below 0 there is nothing else to do. `next` is when the screen
// is ready for another picture.
int patience(const Desk& d, const Copier& copier, uint64_t next) {
    const uint64_t now = SDL_GetTicksNS();
    uint64_t wait = FOREVER;
    auto until = [&](uint64_t t) { wait = std::min(wait, t > now ? t - now : 0); };
    if (d.app.is_busy()) until(next);
    if (d.picker) wait = LOOK_NS;
    if (copier.is_at_it()) wait = std::min(wait, COPY_LOOK_NS);
    else if (const auto due = d.copy_due()) until(*due);
    if (d.drafter.is_at_it()) wait = std::min(wait, COPY_LOOK_NS);
    else if (const auto due = d.draft_due()) until(*due);
    if (d.keeper.is_at_it()) wait = std::min(wait, COPY_LOOK_NS);
    else if (const auto due = d.keeper.due()) until(*due);
    if (d.exporter.is_at_it() || (d.importer.is_at_it() && d.can_take_brushes())) wait = std::min(wait, LOOK_NS);
    if (!d.app.note.empty()) until(d.app.note_until);
    if (wait == 0) return 0;
    return wait == FOREVER ? -1 : int(std::min<uint64_t>(wait / 1'000'000 + 1, std::numeric_limits<int>::max()));
}

// The folder for what is not saved yet. Empty if there is no place for it.
std::string state_folder() {
    if (const char* s = std::getenv("XDG_STATE_HOME"); s && *s) return std::string(s) + "/brushfire";
    if (const char* s = std::getenv("HOME"); s && *s) return std::string(s) + "/.local/state/brushfire";
    return "";
}

size_t waiting() { return size_t(std::max(SDL_PeepEvents(nullptr, 0, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST), 0)); }

// How far the times of what the hand does have fallen behind SDL's clock since the start. On Wayland they come from the clock that the
// network keeps right, and SDL's own one is not kept right. If that is a bit too fast, SDL does not make up for it.
uint64_t lag() {
    static int64_t least = std::numeric_limits<int64_t>::max();
    timespec t{};
    ::clock_gettime(CLOCK_MONOTONIC, &t);
    const int64_t ahead = int64_t(SDL_GetTicksNS()) - (int64_t(t.tv_sec) * 1'000'000'000 + t.tv_nsec);
    least = std::min(least, ahead);
    return uint64_t(ahead - least);
}

// Gives what has come into SDL's queue behind the first `known` ones the times at which it happened, see `spread`.
void mend_times(size_t known, uint64_t before, uint64_t now) {
    std::vector<SDL_Event*> all;  // only this thread takes them out, so they stay where they are
    SDL_FilterEvents([](void* to, SDL_Event* e) { return static_cast<std::vector<SDL_Event*>*>(to)->push_back(e), true; }, &all);
    std::vector<uint64_t> times;
    const uint64_t late = lag();
    for (size_t i = 0; i < all.size(); i++) times.push_back(all[i]->common.timestamp + (i < known ? 0 : late));
    times = spread(std::move(times), before, now);
    for (size_t i = 0; i < all.size(); i++) all[i]->common.timestamp = times[i];
}

void show(Desk& d) {
    d.view.draw(d.app);
    d.view.present();
}

// Hundreds of brushes with large pictures take seconds. The window says so meanwhile, and what the user does stays in line.
void open_library(Desk& d) {
    const uint64_t since = SDL_GetTicksNS();
    d.open_library(files::Shelf::usual_folder(), [&] {
        SDL_DelayNS(COPY_LOOK_NS);
        if (SDL_GetTicksNS() < since + MOMENT_NS) return;
        SDL_PumpEvents();
        const View::Size s = d.view.size();
        d.app.resize(s.w, s.h, s.scale);
        d.app.say("Opening your brushes…");
        d.app.tick(SDL_GetTicksNS());
        show(d);
        SDL_DelayNS(LOOK_NS);
    });
    d.app.note.clear();
}

// `paths` are files to begin with: brushes, and a drawing.
void run(std::vector<std::string> paths) {
    Desk d(find_font(), 1280, 800);
    d.rescue = files::Rescue(state_folder(), ::getpid());
    open_library(d);
    const auto rest = std::stable_partition(paths.begin(), paths.end(), is_brush_file);
    if (rest != paths.end()) d.load(*rest);
    else d.bring_back("");
    paths.erase(rest, paths.end());
    if (!paths.empty()) d.import_brushes(paths);
    d.app.tick(SDL_GetTicksNS());
    show(d);
    Copier copier(d);
    uint64_t shown = SDL_GetTicksNS();
    uint64_t asked = shown, known = shown;  // when SDL was asked last what has happened, and up to when the app knows that
    bool late = false;                      // more has happened than there was time for
    while (!d.over) {
        // What the hand does is shown at once, so that the screen always has a fresh picture to take. But two for each
        // that it takes are enough, however often a mouse tells its place. This is before SDL looks what happened, or it
        // would be old news after the pause.
        const uint64_t beat = d.view.beat_ns();
        const bool behind = late || d.app.drawing.is_behind();  // then there is no time to wait
        if (const uint64_t now = SDL_GetTicksNS(), next = shown + beat / 2; !behind && now < next) SDL_DelayNS(next - now);
        const uint64_t before = std::exchange(asked, SDL_GetTicksNS());
        const size_t left = waiting();
        SDL_PumpEvents();
        if (!waiting() && !behind) {
            SDL_WaitEventTimeout(nullptr, patience(d, copier, shown + beat));
            asked = SDL_GetTicksNS();  // what happens while it waits is read at once
        }
        mend_times(left, before, asked);
        const bool stale = waiting() || d.app.is_busy();
        // All of it before the next picture, unless that takes too long. The rest stays in line.
        const uint64_t until = SDL_GetTicksNS() + TAKING_NS;
        late = false;
        SDL_Event e;
        while (!late && SDL_PeepEvents(&e, 1, SDL_PEEKEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) > 0) {
            if (d.has_to_wait(e)) d.app.drawing.tick(known);  // it does not have to wait as long if not every bit is shown
            else {
                SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST);
                d.take(e);
                known = std::max(known, e.common.timestamp);
            }
            late = SDL_GetTicksNS() >= until && waiting();
        }
        if (d.over) break;
        if (!late) known = std::max(known, asked);
        const uint64_t now = SDL_GetTicksNS();
        const bool noted = !d.app.note.empty(), away = d.app.away;
        d.attend();
        d.take_brushes(now);
        d.keep_brushes(now);
        d.app.tick(known);  // whether the hand has moved on since then is not known yet
        // Nothing is drawn while nothing happens.
        if (stale || noted || !d.app.note.empty() || d.app.away != away) {
            show(d);
            shown = SDL_GetTicksNS();
        }
        copier.keep();
    }
    d.picker.reset();
    copier.take();
    d.finish(SDL_GetTicksNS());
    // Nobody waits for files that are still being read. Their thread ends with the app, and until then it needs all that is there.
    if (d.importer.is_at_it()) std::_Exit(0);
}

int complain(const std::string& what) {
    std::fprintf(stderr, "brushfire: %s\n", what.c_str());
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    // The app outlives the terminal it was started from. When the session ends, that goes away first, and the drawing still
    // has to be put away.
    struct sigaction hangup {};
    hangup.sa_handler = [](int) {};
    hangup.sa_flags = SA_RESTART;
    ::sigaction(SIGHUP, &hangup, nullptr);
    try {
        run(std::vector<std::string>(argv + std::min(argc, 1), argv + argc));
    } catch (const NoWindow& e) {
        return complain(e.what());
    } catch (const look::BadFont& e) {
        return complain(std::string("the font ") + e.what());
    }
    return 0;
}
