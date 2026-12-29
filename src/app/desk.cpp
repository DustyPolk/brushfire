#include "app/desk.hpp"

#include <filesystem>

#include "files/format.hpp"
#include "files/images.hpp"
#include "files/picture.hpp"

namespace app {

namespace {

App app_for(const View& v) {
    const View::Size s = v.size();
    return App(s.w, s.h, s.scale);
}

// On X11, SDL tells the tilt of a pen as a part of what the tablet's driver can tell, which goes up to 64 degrees.
float tilt_unit() {
    const char* driver = SDL_GetCurrentVideoDriver();
    return driver && std::string_view(driver) == "x11" ? 64 : 1;
}

}  // namespace

look::Font find_font() {
    for (const char* path : {"/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
                             "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf"}) {
        try {
            return look::Font(files::read_file(path));
        } catch (const files::BadFile&) {
        }
    }
    throw look::BadFont("is missing: install Noto Sans");
}

Desk::Desk(look::Font font, int w, int h) : view(std::move(font), w, h), app(app_for(view)), input(view.density(), tilt_unit()) {}

void Desk::take(const SDL_Event& e) {
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
        const View::Size s = view.size();
        app.resize(s.w, s.h, s.scale);
        input.density = view.density();
    } else if (e.type == SDL_EVENT_QUIT) over = cut_off_ = true;
    else input.pass(app, e);
}

void Desk::picked(Picking picking, const std::string& path) {
    app.go_away(false);
    if (path.empty()) return app.has_not_saved();
    if (picking == Picking::Open) return load(path);
    if (picking == Picking::Ref) return add_ref_file(path);
    const std::string full = files::with_ending(path, picking == Picking::Export ? ".png" : files::ENDING);
    std::error_code error;
    // The picker has asked about replacing a file, but only under the name that was typed.
    if (full != path && (std::filesystem::exists(full, error) || error)) {
        app.has_not_saved();
        return app.say(last_part(full) + " already exists. Type its whole name to replace it.");
    }
    if (picking == Picking::Export) export_to(full);
    else save(full);
}

void Desk::load(const std::string& path) {
    try {
        files::Opened o = files::open(path);
        app.show(std::move(o.drawing), o.camera, path);
    } catch (const files::BadFile& e) {
        app.say("Could not open " + last_part(path) + ": " + e.what());
    }
}

void Desk::add_ref_file(const std::string& path) {
    try {
        files::Decoded d = files::load_image(path);
        app.place_reference(last_part(path), d.image.w, d.image.h, std::move(d.image.pixels), std::move(d.raw));
    } catch (const files::BadFile& e) {
        app.say("Could not open " + last_part(path) + ": " + e.what());
    }
}

void Desk::save(const std::string& path) {
    // A stroke that is being made is a part of the drawing.
    app.drawing.settle();
    try {
        files::save(app.drawing, app.upright(), path);
    } catch (const files::BadFile& e) {
        app.has_not_saved();
        return app.say("Could not save " + last_part(path) + ": " + e.what());
    }
    app.has_saved(path);
}

void Desk::export_to(const std::string& path) {
    app.drawing.settle();
    const std::string name = last_part(path);
    try {
        const int shrunk = files::export_picture(app.drawing, path, app.part, app.bare);
        app.say("Exported " + name + (shrunk == 1 ? "" : " at 1/" + std::to_string(shrunk) + " of its size, as it is very big"));
    } catch (const files::BadFile& e) {
        app.say("Could not export " + name + ": " + e.what());
    }
}

}  // namespace app
