// Holds the app, its window and its files together.
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "app/app.hpp"
#include "app/brush_files.hpp"
#include "app/input.hpp"
#include "app/keeper.hpp"
#include "app/picker.hpp"
#include "app/view.hpp"
#include "app/worker.hpp"
#include "files/images.hpp"
#include "files/rescue.hpp"

namespace app {

// Reads one of the usual fonts, or the one that the system names. Throws look::BadFont.
look::Font find_font();

class Desk {
public:
    Desk(look::Font font, int w, int h);  // in a new window. Throws NoWindow

    void take(const SDL_Event& e);  // something happened
    // Whether this has to wait until the last shape is painted. What the user does next mostly sets that down first, and to paint the
    // rest of it at once would hold up the window, with a slow brush for seconds.
    bool has_to_wait(const SDL_Event& e) const;
    void attend();                  // looks whether a file was picked, and does what the app wishes for
    // A file was picked, or none if there is no path. Those with brushes may be several, each on a line of its own.
    void picked(Picking picking, const std::string& path);
    std::string suggestion(Picking picking) const;  // the path that the picker begins with
    void load(const std::string& path);  // or what was not saved of it when an app ended too early
    void add_ref_file(const std::string& path);
    // The brushes come from this folder, and are kept there from now on. Without it they are gone when the app ends.
    // `meanwhile` is called over and over as long as they are being read.
    void open_library(const std::string& folder, const std::function<void()>& meanwhile = {});
    void import_brushes(const std::vector<std::string>& paths);  // begins to read them beside the app
    // Brushes that come in open the library. Nobody wants that while drawing a line, typing a name or answering a question.
    bool can_take_brushes() const { return !app.is_holding() && !app.is_writing() && !app.is_waiting() && !app.drawing.is_behind(); }
    // Takes in those that are read by now, and says which files with brushes are written. If either takes a while, a note says that too.
    void take_brushes(uint64_t now_ns);
    void wait_for_brushes();  // until all of that is done, whatever the user is doing
    void take_picture_file(const std::string& path);  // for the brush in the studio

    // What is not saved.

    // Shows a drawing that an app left behind: the one that belongs to a file, or the latest one if there is no path. Says
    // whether there was one.
    bool bring_back(const std::string& path);
    std::optional<uint64_t> copy_due() const;  // when the copy has to be made again
    std::optional<files::Job> next_copy(uint64_t now_ns);
    void take_copy(files::Job job);
    std::optional<uint64_t> draft_due() const;  // the same for the copy of the brush in the studio
    // Keeps the brushes in their folder. When the app is about to end, it does so once they are saved, and says that it is at
    // it if that takes a while. If they cannot be saved, it asks what to do.
    void keep_brushes(uint64_t now_ns);
    // The app ends. If it could not ask any more, the next one has to bring back what is not saved, and else nobody needs a
    // copy.
    void finish(uint64_t now_ns);

    View view;
    App app;
    Input input;
    files::Rescue rescue;
    Worker<std::vector<BrushFile>> importer;  // reads files that are to come in together
    Worker<BrushFile> exporter;
    Worker<BrushFile> drafter;  // makes that copy
    Keeper keeper;
    std::unique_ptr<Picker> picker;
    bool over = false;  // the app is done

private:
    template <class F> bool managed(const std::string& what, F f);
    std::vector<std::string> bring_back_brushes(const std::string& folder);
    void keep_draft(uint64_t now_ns);
    void drop_draft();
    void end();
    void stay();
    void pick(Picking picking);
    void save(const std::string& path);
    void export_to(const std::string& path);
    void export_brushes(const std::string& path);
    void put_brushes_in();
    void say_what_was_written();
    void drop(const SDL_DropEvent& e);
    void take_picture(const files::Image& image, const std::string& name);
    void cut_picture();
    void paste();
    bool paste_files();

    bool cut_off_ = false;   // it ends without having asked about what is not saved
    bool ends_ = false;      // as soon as the brushes are saved
    bool gives_up_ = false;  // it ends although the brushes cannot be saved
    std::optional<uint64_t> saving_since_;  // while it ends, as far as anybody has looked
    std::vector<std::string> dropped_;  // files that are dropped on the window, until all of them are
    std::string brush_folder_;          // that brushes were picked from last, or put into. It ends with a slash
    paint::Make drafted_;               // the brush in the studio, as the copy has it. None if there is no copy
    uint64_t draft_after_ns_ = 0;       // the next one is not made before this time
    std::optional<uint64_t> at_brushes_since_;  // reading or writing them, as far as anybody has looked
};

}  // namespace app
