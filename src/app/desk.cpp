#include "app/desk.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <sstream>

#include "app/brush_files.hpp"
#include "app/faults.hpp"
#include "app/links.hpp"
#include "app/studio.hpp"
#include "files/brushes.hpp"
#include "files/format.hpp"
#include "files/images.hpp"
#include "files/letters.hpp"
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

// One of the usual folders in the home folder, if it is there: the one for pictures, where a new drawing would go to, or the
// one for downloads.
std::string home_folder(const char* name) {
    const char* home = std::getenv("HOME");
    if (!home) return "";
    const std::string folder = (std::filesystem::path(home) / name).string();
    std::error_code error;
    return std::filesystem::exists(folder, error) ? folder + "/" : "";
}
std::string pictures() { return home_folder("Pictures"); }

std::string folder_of(const std::string& path) { return path.substr(0, path.rfind('/') + 1); }

// How long something may take before a note says what the app is at.
constexpr uint64_t MOMENT_NS = 300'000'000;
// How long it takes at least from one copy of the brush in the studio to the next.
constexpr uint64_t DRAFT_REST_NS = 10'000'000'000;

// Whether something is about to begin with this, and not only to go on or to stop.
bool begins(const SDL_Event& e) {
    return e.type == SDL_EVENT_MOUSE_BUTTON_DOWN || e.type == SDL_EVENT_PEN_DOWN || e.type == SDL_EVENT_PEN_BUTTON_DOWN ||
           e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED;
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

Desk::Desk(look::Font font, int w, int h)
    : view(std::move(font), w, h),
      app(app_for(view)),
      input(view.density(), tilt_unit()),
      importer([](std::vector<BrushFile>& files) { std::for_each(files.begin(), files.end(), read); }),
      exporter(write),
      drafter([](BrushFile& f) { f.fault = fault_of([&] { files::write_private(f.path, files::pack_brushes(f.box)); }); }) {}

void Desk::take(const SDL_Event& e) {
    if (e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED || e.type == SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED) {
        const View::Size s = view.size();
        app.resize(s.w, s.h, s.scale);
        input.density = view.density();
    } else if (e.type == SDL_EVENT_DROP_BEGIN || e.type == SDL_EVENT_DROP_FILE || e.type == SDL_EVENT_DROP_COMPLETE) drop(e.drop);
    else if (e.type == SDL_EVENT_QUIT) over = cut_off_ = true;
    else if (!ends_ || !begins(e)) input.pass(app, e);
    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST) keeper.hurry();
    // At once, or what comes next may wish for something else.
    if (app.wish != Wish::Nothing) attend();
}

bool Desk::has_to_wait(const SDL_Event& e) const {
    return app.drawing.is_behind() && !app.is_holding() && (begins(e) || e.type == SDL_EVENT_KEY_DOWN);
}

// Does something with a file. If it cannot be done, says `what` and why.
template <class F> bool Desk::managed(const std::string& what, F f) {
    const std::string why = fault_of(f);
    if (!why.empty()) app.say(what + ": " + why);
    return why.empty();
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
            case Wish::Quit:
                picker.reset();
                app.go_away(true);
                ends_ = true;
                end();
                break;
            case Wish::QuitAnyway: over = gives_up_ = true; break;
            case Wish::FullScreen: view.turn_fullscreen(); break;
            case Wish::Save: app.path.empty() ? pick(Picking::Save) : save(std::string(app.path)); break;
            case Wish::SaveAs: pick(Picking::Save); break;
            case Wish::Open: pick(Picking::Open); break;
            case Wish::Export: pick(Picking::Export); break;
            case Wish::AddRef: pick(Picking::Ref); break;
            case Wish::Paste: paste(); break;
            case Wish::ImportBrushes: pick(Picking::ImportBrushes); break;
            case Wish::ExportBrushes: pick(Picking::ExportBrushes); break;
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

std::string Desk::suggestion(Picking what) const {
    if (what == Picking::ImportBrushes || what == Picking::ExportBrushes) {
        const std::string folder = brush_folder_.empty() ? home_folder("Downloads") : brush_folder_;
        return what == Picking::ImportBrushes ? folder : folder + file_name_for(box_for(app, app.parcel));
    }
    if (what == Picking::Ref || what == Picking::Picture) return pictures();
    if (what == Picking::Export) {
        return (app.path.empty() ? pictures() + "Untitled" : files::without_ending(app.path)) + ".png";
    }
    if (!app.path.empty()) return app.path;
    return pictures() + (what == Picking::Save ? "Untitled" + files::ENDING : "");
}

// Puts what the clipboard has onto the canvas, as a reference image, or its text into the line that is being typed.
void Desk::paste() {
    if (app.is_writing()) {
        const std::unique_ptr<char, Drop<SDL_free>> text(SDL_GetClipboardText());
        return app.write(text ? files::as_utf8(files::bytes_of(text.get())) : "");
    }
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
    if (picking == Picking::ImportBrushes) {
        std::vector<std::string> paths;
        std::istringstream lines(path);
        for (std::string line; std::getline(lines, line);)
            if (!line.empty()) paths.push_back(line);
        if (!paths.empty()) brush_folder_ = folder_of(paths.back());
        return import_brushes(paths);
    }
    const bool brushes = picking == Picking::ExportBrushes;
    if (brushes) brush_folder_ = folder_of(path);
    // The name of a brush may have a dot in it, so only the right ending is one.
    const std::string full = brushes ? (path.ends_with(files::BRUSH_ENDING) ? path : path + files::BRUSH_ENDING)
                                     : files::with_ending(path, picking == Picking::Export ? ".png" : files::ENDING);
    std::error_code error;
    // The picker has asked about replacing a file, but only under the name that was typed.
    if (full != path && (std::filesystem::exists(full, error) || error)) {
        app.has_not_saved();
        return app.say(last_part(full) + " already exists. Type its whole name to replace it.");
    }
    if (picking == Picking::Export) export_to(full);
    else if (brushes) export_brushes(full);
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

// Brushes

void Desk::open_library(const std::string& folder, const std::function<void()>& meanwhile) {
    const std::vector<std::string> back = folder.empty() ? std::vector<std::string>{} : bring_back_brushes(folder);
    const std::vector<std::string> faults = keeper.open(app, folder, meanwhile);
    std::vector<std::string> lines;
    for (const std::string& id : back)
        if (const paint::Entry* e = app.library.find(id))
            lines.push_back(quoted(e->brush.make->name) + " is in the library now, in the set " + quoted(app.library.set_of(id)->name));
    const char* const title = lines.empty() ? "Some of your brushes could not be read" : "Brought back what you had not saved in the studio";
    lines.insert(lines.end(), faults.begin(), faults.end());
    if (!lines.empty()) app.tell(Report::of(title, lines, view.font()));
}

// Brushes that were open in the studio when an app was killed. The library finds them in its folder, like any others that somebody
// puts there. Gives their ids.
std::vector<std::string> Desk::bring_back_brushes(const std::string& folder) {
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    for (const std::string& file : rescue.left_brushes()) {
        const std::string id = "unsaved-" + fs::path(file).stem().string(), to = folder + "/" + id + files::BRUSH_ENDING;
        std::error_code e;
        fs::create_directories(folder, e);
        if (e || fs::exists(to, e)) continue;
        fs::rename(file, to, e);
        if (e == std::errc::cross_device_link && fs::copy_file(file, to, e)) fs::remove(file, e);
        if (!e) out.push_back(id);
    }
    return out;
}

void Desk::import_brushes(const std::vector<std::string>& paths) {
    if (paths.empty()) return;
    // Whoever drops files does not type any more. The library ends that, and keeps what was typed.
    if (app.is_writing()) app.open_library();
    std::vector<BrushFile> files;
    for (const std::string& path : paths) files.push_back({path, {}, {}});
    importer.add(std::move(files));
}

void Desk::take_brushes(uint64_t now_ns) {
    if (exporter.is_done()) return say_what_was_written();
    if (importer.is_done() && can_take_brushes()) return put_brushes_in();
    if (!importer.is_at_it() && !exporter.is_at_it()) return;
    const std::string what = importer.is_at_it() ? "Opening brushes…" : "Exporting brushes…";
    if (!at_brushes_since_) at_brushes_since_ = now_ns;
    if (now_ns >= *at_brushes_since_ + MOMENT_NS && (app.note.empty() || app.note == what)) app.say(what);
}

void Desk::wait_for_brushes() {
    while (exporter.is_at_it()) say_what_was_written();
    while (importer.is_at_it()) put_brushes_in();
}

void Desk::put_brushes_in() {
    const Imported i = app::import_brushes(app, importer.take());
    at_brushes_since_.reset();
    const std::string all = in_short(i);
    app.say(all.empty() ? summary_of(i) : all);
    std::vector<std::string> lines = i.faults;
    lines.insert(lines.end(), i.left_out.begin(), i.left_out.end());
    if (all.empty() && !lines.empty()) app.tell(Report::of(title_of(i), lines, view.font()));
}

void Desk::export_brushes(const std::string& path) {
    // The file gets them as they are now, whatever becomes of them while it is written.
    files::Box box = box_for(app, app.parcel);
    if (!box.brushes.empty()) exporter.add({path, std::move(box), {}});
}

void Desk::say_what_was_written() {
    const BrushFile f = exporter.take();
    at_brushes_since_.reset();
    // Whoever is about to leave has to see that.
    if (ends_ && !f.fault.empty()) stay();
    const std::string name = last_part(f.path), what = f.box.name.empty() ? f.box.brushes.front().recipe.name : f.box.name;
    app.say(f.fault.empty() ? "Exported " + quoted(what) + " as " + name : "Could not export " + name + ": " + f.fault);
}

// Files are dropped on the window. Brushes come in wherever that is. A picture may be meant for something else, so it only
// becomes a brush on the library.
void Desk::drop(const SDL_DropEvent& e) {
    if (e.type == SDL_EVENT_DROP_BEGIN) return dropped_.clear();
    if (e.type == SDL_EVENT_DROP_FILE && e.data) return dropped_.push_back(e.data);
    if (e.type != SDL_EVENT_DROP_COMPLETE) return;
    std::vector<std::string> paths = std::exchange(dropped_, {});
    if (paths.empty() || app.is_waiting()) return;
    // In the studio it is for the brush that is open.
    if (app.studio && is_picture_file(paths.front())) return take_picture_file(paths.front());
    const auto f = app.frame(Panel::Library);
    const double units = view.density() / app.scale;
    if (!f || !f->has(double(e.x) * units, double(e.y) * units)) {
        const bool pictures = std::any_of(paths.begin(), paths.end(), is_picture_file);
        std::erase_if(paths, [](const std::string& p) { return !is_brush_file(p); });
        if (paths.empty()) return app.say(pictures ? "Drop pictures on the open library to make brushes of them"
                                                   : "Only brushes and pictures can be dropped here");
    }
    import_brushes(paths);
}

// What is not saved

// Ends the app if all files with brushes are written, and asks if those of the library cannot be.
void Desk::end() {
    if (exporter.is_at_it() || !keeper.has_finished(app)) return;
    stay();
    if (keeper.fault().empty()) over = true;
    else app.has_not_saved_brushes(keeper.fault());
}

void Desk::stay() {
    ends_ = false;
    saving_since_.reset();
    app.go_away(false);
}

std::optional<uint64_t> Desk::draft_due() const {
    if (!app.studio || !app.studio->is_changed() || app.studio->brush().make == drafted_ || rescue.brush_copy().empty()) return {};
    return draft_after_ns_;
}

void Desk::keep_draft(uint64_t now_ns) {
    if (drafter.is_at_it() && !drafter.is_done()) return;
    if (drafter.is_at_it()) drafter.take();
    if (const auto due = draft_due(); due && now_ns >= *due && !app.is_busy()) {
        drafted_ = app.studio->brush().make;
        draft_after_ns_ = now_ns + DRAFT_REST_NS;
        drafter.add({rescue.brush_copy(), {{}, {{as_it_stands(app.studio->brush()), {}}}, {}}, {}});
    }
    // Once the studio is closed, the brush is in the library, which has to be saved as well.
    if (drafted_ && !(app.studio && app.studio->is_changed()) && !keeper.due() && !keeper.is_at_it()) drop_draft();
}

void Desk::drop_draft() {
    drafter.wait();
    std::error_code ignored;
    if (drafted_) std::filesystem::remove(rescue.brush_copy(), ignored);
    drafted_.reset();
}

void Desk::keep_brushes(uint64_t now_ns) {
    if (!ends_) {
        keeper.keep(app, now_ns);
        return keep_draft(now_ns);
    }
    if (!saving_since_) saving_since_ = now_ns;
    const std::string saving = "Saving brushes…";
    if (now_ns >= *saving_since_ + MOMENT_NS && app.note != saving) app.say(saving);
    end();
}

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
    app.let_go();
    // The drawing goes first. A session that ends does not wait for long, and many brushes take a while.
    if (cut_off_) {
        rescue.hurry();
        while (auto job = next_copy(now_ns)) {
            job->run();
            take_copy(std::move(*job));
        }
    } else rescue.forget();
    if (!gives_up_) {
        if (const std::string why = keeper.finish(app); !why.empty()) std::fprintf(stderr, "brushfire: %s\n", why.c_str());
        else drop_draft();
    }
    // Whoever exports brushes and then closes the window wants the file as well.
    while (exporter.is_at_it())
        if (const BrushFile f = exporter.take(); !f.fault.empty())
            std::fprintf(stderr, "brushfire: could not export %s: %s\n", f.path.c_str(), f.fault.c_str());
}

}  // namespace app
