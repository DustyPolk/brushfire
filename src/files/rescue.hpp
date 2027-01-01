// Keeps copies of drawings that are not saved, for when an app ends before it could ask about them: along with the
// session, or by a fault.
//
// Each app has a copy of its own, named after its process. Once that process is gone, the copy is what it left behind, and
// the next app brings the drawing back. Until that app has made a copy of its own, the old one bears both names, as in
// `7-100.8-200.brushfire`. If the app is gone before that, it may have ended over this very drawing. So a copy with two names
// is only tried again when somebody opens it by hand. Otherwise no app could be started any more.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "files/brushes.hpp"
#include "files/format.hpp"

namespace files {

using Moment = std::pair<int64_t, int64_t>;  // seconds and nanoseconds. Together they could be too many for one number

// What there is to do for a copy. It can be done beside the app, which goes on meanwhile.
class Job {
public:
    void run();  // the slow part. It throws nothing: a fault is told when the job comes back
    size_t tiles() const { return loose_.size(); }  // that it has to pack

private:
    friend class Rescue;
    struct Loose {  // a tile that has yet to be packed
        Place at;
        uint64_t rev;
        paint::Pixels pixels;
    };
    // All that tells one copy from another. A mark alone would not do, as it stays the same while a slider moves on.
    struct State {
        uint64_t no;
        paint::Mark mark;
        uint64_t changes;
        size_t at;
        paint::Camera camera;
        bool operator==(const State&) const = default;
    };
    void write();

    std::vector<Loose> loose_;
    Store store_;
    std::optional<Outline> outline_;  // what to write when the tiles are packed. None if some are still missing then
    State state_;
    std::string origin_, file_;
    uint64_t began_ns_ = 0, size_ = 0;
    std::string fault_;
};

// A drawing that an app left behind.
struct Found {
    paint::Drawing drawing;
    paint::Camera camera;
    std::string path;  // the file it belongs to. Empty if it has none, or if that was saved once more since then
    std::string copy;  // the copy it was in
};

class Rescue {
public:
    Rescue() = default;  // makes no copies
    // Keeps them in a folder. `pid` is the number of this process, and `processes` where the system tells about all of them.
    Rescue(std::string folder, int pid, std::string processes = "/proc");

    // When the next copy has to be made. None if the one that is there will do. `no` is the number of the drawing.
    std::optional<uint64_t> due(const paint::Drawing& d, uint64_t no, const paint::Camera& camera) const;
    // The next thing to do for the copy, if it is time for that. The job has to come back through `take` before there is
    // another one. `path` is the drawing's file, if it has one.
    std::optional<Job> next_job(const paint::Drawing& d, uint64_t no, const paint::Camera& camera, const std::string& path, uint64_t now_ns);
    // Tells why there could be no copy, but does not repeat itself.
    std::optional<std::string> take(Job job);
    void forget();                 // the drawing is saved, or nobody wants it
    void hurry() { after_ns_ = 0; }  // the next copy cannot wait, because the app ends

    // Looks for a drawing that was left behind: the one that belongs to the file at `path`, or the latest one if that is
    // empty. The path can also be that of a copy. Throws BadFile if there is one, but it cannot be brought back.
    std::optional<Found> find(const std::string& path) const;
    // The drawing from this copy is shown now, as number `no`. So nobody needs the one that was shown before.
    void brought_back(const std::string& copy, uint64_t no);

    // The brush in the studio is not saved either, so the app keeps a copy of it here as well: where this process has its own, and those
    // that are left behind. An empty path means that no copies are made.
    std::string brush_copy() const { return own_.empty() ? "" : folder_ + "/" + name_ + BRUSH_ENDING; }
    std::vector<std::string> left_brushes() const;

    const Store& store() const { return store_; }  // what is packed already
    // The same of the drawing with this number, to save it with. It is empty while a job is out.
    Store& packed(uint64_t no);

private:
    struct Left {  // a copy whose app is gone
        std::string file;
        Moment at;
        bool tried;  // that app was only about to bring the drawing back
    };
    std::string name_of(const std::string& pid) const;
    std::vector<Left> left_behind() const;
    void drop_former();

    std::string folder_;  // empty if no copies are made
    std::string processes_;
    std::string name_, own_;  // of this process, and its copy
    std::optional<Job::State> kept_;  // what is in that. None if there is no copy
    std::optional<std::pair<uint64_t, std::string>> former_;  // the drawing with this number was brought back from there
    Store store_;
    uint64_t no_ = 0;        // the number of the drawing that the store is from
    uint64_t after_ns_ = 0;  // the next copy is not made before this time
    bool told_ = false;      // it was said already that no copy can be made
};

}  // namespace files
