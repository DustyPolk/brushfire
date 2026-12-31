// Holds the app, its window and its files together.
#pragma once

#include <memory>
#include <optional>
#include <string>

#include "app/app.hpp"
#include "app/input.hpp"
#include "app/keeper.hpp"
#include "app/picker.hpp"
#include "app/view.hpp"
#include "files/images.hpp"
#include "files/rescue.hpp"

namespace app {

// Reads one of the usual fonts, or the one that the system names. Throws look::BadFont.
look::Font find_font();

class Desk {
public:
    Desk(look::Font font, int w, int h);  // in a new window. Throws NoWindow

    void take(const SDL_Event& e);  // something happened
    void attend();                  // looks whether a file was picked, and does what the app wishes for
    // A file was picked, or none if there is no path. Those with brushes may be several, each on a line of its own.
    void picked(Picking picking, const std::string& path);
    std::string suggestion(Picking picking) const;  // the path that the picker begins with
    void load(const std::string& path);  // or what was not saved of it when an app ended too early
    void add_ref_file(const std::string& path);
    // The brushes come from this folder, and are kept there from now on. Without it they are gone when the app ends.
    void open_library(const std::string& folder);
    void import_brushes(const std::vector<std::string>& paths);
    void take_picture_file(const std::string& path);  // for the brush in the studio

    // What is not saved.

    // Shows a drawing that an app left behind: the one that belongs to a file, or the latest one if there is no path. Says
    // whether there was one.
    bool bring_back(const std::string& path);
    std::optional<uint64_t> copy_due() const;  // when the copy has to be made again
    std::optional<files::Job> next_copy(uint64_t now_ns);
    void take_copy(files::Job job);
    // The app ends. If it could not ask any more, the next one has to bring back what is not saved, and else nobody needs a
    // copy.
    void finish(uint64_t now_ns);

    View view;
    App app;
    Input input;
    files::Rescue rescue;
    Keeper keeper;
    std::unique_ptr<Picker> picker;
    bool over = false;  // the app is done

private:
    template <class F> bool managed(const std::string& what, F f);
    void pick(Picking picking);
    void save(const std::string& path);
    void export_to(const std::string& path);
    void export_brushes(const std::string& path);
    void drop(const SDL_DropEvent& e);
    void take_picture(const files::Image& image, const std::string& name);
    void cut_picture();
    void paste();
    bool paste_files();

    bool cut_off_ = false;  // it ends without having asked about what is not saved
    std::vector<std::string> dropped_;  // files that are dropped on the window, until all of them are
    std::string brush_folder_;          // that brushes were picked from last, or put into. It ends with a slash
};

}  // namespace app
