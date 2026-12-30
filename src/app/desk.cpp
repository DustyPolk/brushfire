#include "app/desk.hpp"

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "app/links.hpp"
#include "app/studio.hpp"
#include "files/brushes.hpp"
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

// The font that the system would use. Empty if it cannot tell.
std::string system_font() {
    std::string told;
    // Nothing in this line comes from outside.
    if (FILE* ask = ::popen("fc-match --format='%{file}' sans-serif:fontformat=TrueType 2>/dev/null", "re")) {
        char some[1024];
        for (size_t n; (n = std::fread(some, 1, sizeof some, ask)) > 0;) told.append(some, n);
        ::pclose(ask);
    }
    return told;
}

// What the clipboard has of a type. None if that is nothing, or more than `most` bytes.
std::optional<files::Bytes> clipboard(const char* type, size_t most) {
    if (!SDL_HasClipboardData(type)) return {};
    size_t n = 0;
    const std::unique_ptr<void, Drop<SDL_free>> data(SDL_GetClipboardData(type, &n));
    if (!data || n == 0 || n > most) return {};
    const auto* bytes = static_cast<const uint8_t*>(data.get());
    return files::Bytes(bytes, bytes + n);
}

// The folder a new drawing would go to: the one for pictures, if there is one.
std::string pictures() {
    const char* home = std::getenv("HOME");
    if (!home) return "";
    const std::string folder = (std::filesystem::path(home) / "Pictures").string();
    std::error_code error;
    return std::filesystem::exists(folder, error) ? folder + "/" : "";
}

}  // namespace

look::Font find_font() {
    // The AppImage brings one along.
    const char* const folder = SDL_GetBasePath();
    const std::string own = std::string(folder ? folder : "") + "../share/brushfire/NotoSans-Regular.ttf";
    for (const char* path : {own.c_str(), "/usr/share/fonts/noto/NotoSans-Regular.ttf", "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
                             "/usr/share/fonts/google-noto/NotoSans-Regular.ttf", "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
                             "/usr/share/fonts/TTF/DejaVuSans.ttf"}) {
        try {
            return look::Font(files::read_file(path));
        } catch (const files::BadFile&) {
        } catch (const look::BadFont&) {
        }
    }
    try {
        return look::Font(files::read_file(system_font()));
    } catch (const files::BadFile&) {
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
    // At once, or what comes next may wish for something else.
    if (app.wish != Wish::Nothing) attend();
}

// Does something with a file. If it cannot be done, says `what` and why.
template <class F> bool Desk::managed(const std::string& what, F f) {
    std::string why = "there is not enough memory";
    try {
        f();
        return true;
    } catch (const files::BadFile& e) {
        why = e.what();
    } catch (const std::bad_alloc&) {
    } catch (const std::length_error&) {
    }
    app.say(what + ": " + why);
    return false;
}

void Desk::attend() {
    if (picker && app.wish == Wish::StopPicking) {
        const Picking what = picker->picking;
        picker.reset();
        picked(what, "");
    } else if (picker && picker->is_done()) {
        // Gone before its answer is used, as that may lead to the next one.
        const std::unique_ptr<Picker> done = std::move(picker);
        picked(done->picking, done->answer());
    }
    // One may lead to the next, like saving before the app ends.
    while (app.wish != Wish::Nothing) {
        switch (std::exchange(app.wish, Wish::Nothing)) {
            case Wish::Nothing:
            case Wish::StopPicking: break;
            case Wish::Quit: over = true; break;
            case Wish::FullScreen: view.turn_fullscreen(); break;
            case Wish::Save: app.path.empty() ? pick(Picking::Save) : save(std::string(app.path)); break;
            case Wish::SaveAs: pick(Picking::Save); break;
            case Wish::Open: pick(Picking::Open); break;
            case Wish::Export: pick(Picking::Export); break;
            case Wish::AddRef: pick(Picking::Ref); break;
            case Wish::Paste: paste(); break;
            case Wish::OpenPicture: pick(Picking::Picture); break;
            case Wish::CutPicture: cut_picture(); break;
        }
    }
}

void Desk::pick(Picking what) {
    int error = 0;
    auto p = std::make_unique<Picker>(what, picker_words(what, suggestion(what)), error);
    if (error != 0) {
        app.has_not_saved();
        return app.say(error == ENOENT ? "Install zenity to pick files" : std::string("Could not open the file picker: ") + std::strerror(error));
    }
    app.go_away(true);
    // One at a time, and the newest one counts.
    picker = std::move(p);
}

// The path that the picker begins with.
std::string Desk::suggestion(Picking what) const {
    if (what == Picking::Ref || what == Picking::Picture) return pictures();
    if (what == Picking::Export) {
        return (app.path.empty() ? pictures() + "Untitled" : files::without_ending(app.path)) + ".png";
    }
    if (!app.path.empty()) return app.path;
    return pictures() + (what == Picking::Save ? "Untitled" + files::ENDING : "");
}

// Puts what the clipboard has onto the canvas, as a reference image.
void Desk::paste() {
    for (const char* type : {"image/png", "image/jpeg", "image/jpg", "image/webp", "image/bmp", "image/x-bmp", "image/gif", "image/qoi",
                             "image/x-portable-pixmap"}) {
        const auto bytes = clipboard(type, 64'000'000);
        if (!bytes) continue;
        managed("Could not paste image", [&] {
            files::Decoded d = files::decode_image(*bytes);
            app.place_reference("", d.image.w, d.image.h, std::move(d.image.pixels), std::move(d.raw));
        });
        return;
    }
    if (!paste_files()) app.say("Nothing in the clipboard is an image");
}

// File managers copy a list of files. Says whether there was an image among them.
bool Desk::paste_files() {
    for (const char* type : {"text/uri-list", "text/plain;charset=utf-8", "text/plain"}) {
        const auto bytes = clipboard(type, 65'536);
        if (!bytes) continue;
        bool some = false;
        for (const std::string& path : paths_in({reinterpret_cast<const char*>(bytes->data()), bytes->size()})) {
            try {
                files::Decoded d = files::load_image(path);
                app.place_reference(last_part(path), d.image.w, d.image.h, std::move(d.image.pixels), std::move(d.raw));
                some = true;
            } catch (const files::BadFile&) {
            } catch (const std::bad_alloc&) {
            }
        }
        if (some) return true;
    }
    return false;
}

void Desk::picked(Picking picking, const std::string& path) {
    app.go_away(false);
    if (path.empty()) return app.has_not_saved();
    if (picking == Picking::Open) return load(path);
    if (picking == Picking::Ref) return add_ref_file(path);
    if (picking == Picking::Picture) return take_picture_file(path);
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
    if (bring_back(files::real_path(path))) return;
    managed("Could not open " + last_part(path), [&] {
        files::Opened o = files::open(path);
        app.show(std::move(o.drawing), o.camera, path);
    });
}

void Desk::add_ref_file(const std::string& path) {
    managed("Could not open " + last_part(path), [&] {
        files::Decoded d = files::load_image(path);
        app.place_reference(last_part(path), d.image.w, d.image.h, std::move(d.image.pixels), std::move(d.raw));
    });
}

// Pictures for the brush in the studio, which may have been closed meanwhile.

void Desk::take_picture(const files::Image& image, const std::string& name) {
    if (app.studio) app.studio->take_picture(app.studio->wants_grain() ? files::grain_from(image, name) : files::tip_from(image, name));
}

void Desk::take_picture_file(const std::string& path) {
    managed("Could not open " + last_part(path), [&] { take_picture(files::load_image(path).image, std::filesystem::path(path).stem().string()); });
}

void Desk::cut_picture() {
    app.drawing.settle();
    managed("Could not take a picture from the canvas", [&] {
        // For a grain, what is empty around the paint belongs to it.
        const files::Image image = files::cut_out(app.drawing, !app.studio->wants_grain(), paint::Gray::MOST);
        take_picture(image, app.drawing.layer().name);
    });
}

void Desk::save(const std::string& path) {
    // A stroke that is being made is a part of the drawing.
    app.drawing.settle();
    // Most of it is packed already, for the copy.
    auto write = [&] { files::save(app.drawing, app.upright(), path, rescue.packed(app.drawing_no)); };
    if (managed("Could not save " + last_part(path), write)) app.has_saved(path);
    else app.has_not_saved();
}

void Desk::export_to(const std::string& path) {
    app.drawing.settle();
    const std::string name = last_part(path);
    managed("Could not export " + name, [&] {
        const int shrunk = files::export_picture(app.drawing, path, app.part, app.bare);
        app.say("Exported " + name + (shrunk == 1 ? "" : " at 1/" + std::to_string(shrunk) + " of its size, as it is very big"));
    });
}

// What is not saved

bool Desk::bring_back(const std::string& path) {
    bool some = false;
    managed("Could not bring back the drawing you had not saved", [&] {
        auto found = rescue.find(path);
        if (!found) return;
        app.bring_back(std::move(found->drawing), found->camera, found->path);
        rescue.brought_back(found->copy, app.drawing_no);
        some = true;
    });
    return some;
}

std::optional<uint64_t> Desk::copy_due() const {
    if (!app.is_unsaved()) return {};
    return rescue.due(app.drawing, app.drawing_no, app.upright());
}

std::optional<files::Job> Desk::next_copy(uint64_t now_ns) {
    if (app.is_unsaved()) return rescue.next_job(app.drawing, app.drawing_no, app.upright(), app.path, now_ns);
    rescue.forget();
    return {};
}

void Desk::take_copy(files::Job job) {
    if (const auto why = rescue.take(std::move(job))) app.say("Could not keep a copy of what is not saved: " + *why);
}

void Desk::finish(uint64_t now_ns) {
    if (!cut_off_) return rescue.forget();
    app.let_go();
    rescue.hurry();
    while (auto job = next_copy(now_ns)) {
        job->run();
        take_copy(std::move(*job));
    }
}

}  // namespace app
