// Runs the app by a script and saves pictures of its window, to check it by eye and by the clock:
// SDL_VIDEODRIVER=offscreen drive SCRIPT
//
// The app gets the same events as from a real hand, and the clock it sees goes by the script. Section 23 of the
// specification lists the commands.
#include <SDL3/SDL.h>
#include <unistd.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "app/desk.hpp"
#include "files/format.hpp"
#include "paint/numbers.hpp"

namespace {

using namespace app;
using paint::whole_number;
using Words = std::vector<std::string>;

constexpr uint64_t FRAME_NS = 6'944'444, EVENT_NS = 1'000'000;
constexpr uint32_t KEY_SHIFT = SDLK_LSHIFT, KEY_ALT = SDLK_LALT;

struct BadScript : std::runtime_error {
    using runtime_error::runtime_error;
};

Words words_of(const std::string& line) {
    Words out;
    std::istringstream in(line);
    for (std::string word; std::getline(in, word, ' ');)
        if (!word.empty()) out.push_back(word);
    return out;
}

bool has(const Words& words, const char* word) { return std::find(words.begin(), words.end(), word) != words.end(); }

double number(const Words& words, size_t i) {
    if (i >= words.size()) throw BadScript("a number is missing");
    const std::string& w = words[i];
    double out = 0;
    const auto [end, error] = std::from_chars(w.data(), w.data() + w.size(), out);
    if (error != std::errc() || end != w.data() + w.size()) throw BadScript(w + " is not a number");
    return out;
}

const std::string& name_in(const Words& words) {
    if (words.size() < 2) throw BadScript("a name is missing");
    return words[1];
}

uint32_t color_in(const Words& words) {
    const std::string& w = name_in(words);
    uint32_t out = 0;
    const auto [end, error] = std::from_chars(w.data(), w.data() + w.size(), out, 16);
    if (w.size() != 6 || error != std::errc() || end != w.data() + w.size()) throw BadScript(w + " is not a color");
    return out;
}

uint32_t key_of(const std::string& name) {
    if (name.size() == 1) return uint8_t(name[0]);
    static const std::pair<const char*, uint32_t> NAMES[] = {
        {"space", KEY_SPACE}, {"tab", KEY_TAB}, {"escape", KEY_ESCAPE}, {"enter", KEY_ENTER}, {"home", KEY_HOME}, {"end", KEY_END},
        {"left", KEY_LEFT}, {"right", KEY_RIGHT}, {"backspace", KEY_BACKSPACE}, {"delete", KEY_DELETE}, {"f11", KEY_F11},
        {"alt", KEY_ALT}, {"shift", KEY_SHIFT}};
    for (const auto& [known, key] : NAMES)
        if (name == known) return key;
    throw BadScript("there is no key " + name);
}

const char* name_of(Wish w) {
    static const char* const NAMES[] = {"Nothing", "Open", "Save", "SaveAs", "Export", "Paste", "AddRef", "StopPicking", "FullScreen", "Quit",
                                        "QuitAnyway", "ImportBrushes", "ExportBrushes", "OpenPicture", "CutPicture"};
    return NAMES[size_t(w)];
}

// A smooth way from b to c, coming from a and going on to d.
double bend(double a, double b, double c, double d, double t) {
    const double t2 = t * t, t3 = t2 * t;
    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3);
}

using Surface = std::unique_ptr<SDL_Surface, Drop<SDL_DestroySurface>>;

class Driver {
public:
    Driver(double w, double h, double scale) : d_(find_font(), whole_number<int>(w), whole_number<int>(h)) {
        // The screen must not be what the clock measures.
        SDL_SetRenderVSync(d_.view.renderer(), 0);
        frame();
        // The first events tell the size the window has here. The script knows better.
        d_.app.resize(w, h, scale);
        frame();
    }

    void act(const Words& words);

private:
    SDL_PenInputFlags tip() const { return eraser_ ? SDL_PEN_INPUT_ERASER_TIP : 0; }
    void send(SDL_Event& e) {
        e.common.timestamp = now_;
        SDL_PushEvent(&e);
    }
    void go(double x, double y, double press);
    void button(bool down, const Words& words);
    void path(const Words& words);
    void wheel(const Words& words);
    void look_at(const Words& words);
    void take_brush(const Words& words);
    void open_studio(const std::string& id);
    void choose_layer(const std::string& name);
    void go_to_corner(const Words& words);
    void key(const Words& words);
    void type(const Words& words);
    void export_to(const Words& words);
    Surface seen();
    void shot(const std::string& path);
    void film();
    void dump(const std::string& path) { files::save(d_.app.drawing, d_.app.upright(), path); }
    [[noreturn]] void leave(const std::string& path);
    void tell();
    void listen();
    void turn();
    void frame();

    Desk d_;
    uint64_t now_ = 1'000'000'000, drawn_ = 1'000'000'000;  // and when the last picture was drawn
    bool quick_ = false;  // draws the window only for `film` and `shot`
    double x_ = 0, y_ = 0;
    bool pen_ = false, eraser_ = false;
    double tilt_ = 0;  // of the pen to the right, in degrees
    // How long the pictures since the last `clock` took to make: all together, and the longest.
    uint64_t frames_ = 0, spent_ns_ = 0, longest_ns_ = 0;
};

void Driver::act(const Words& words) {
    const std::string& what = words[0];
    if (what == "pen") {
        const std::string& how = name_in(words);
        pen_ = how != "off";
        eraser_ = how == "eraser";
        tilt_ = words.size() > 2 ? number(words, 2) : 0;
    } else if (what == "to") go(number(words, 1), number(words, 2), 0);
    else if (what == "down" || what == "up") button(what == "down", words);
    else if (what == "path") path(words);
    else if (what == "wheel") wheel(words);
    else if (what == "key" || what == "hold" || what == "let") key(words);
    else if (what == "text") type(words);
    else if (what == "wait") {
        const uint64_t until = now_ + whole_number<uint64_t>(number(words, 1) * 1e6);
        while (now_ < until) {
            now_ += FRAME_NS;
            frame();
        }
    } else if (what == "shot") shot(name_in(words));
    else if (what == "film") film();
    else if (what == "quick") quick_ = name_in(words) != "off";
    else if (what == "at") {
        const paint::Point p = d_.app.camera.to_window(number(words, 1), number(words, 2));
        go(p.x, p.y, words.size() > 3 ? number(words, 3) : 0);
    } else if (what == "by") go(x_ + number(words, 1), y_ + number(words, 2), 0);
    else if (what == "corner") go_to_corner(words);
    else if (what == "gone") d_.app.pointer.reset();
    else if (what == "look") look_at(words);
    else if (what == "brush") take_brush(words);
    else if (what == "studio") open_studio(name_in(words));
    else if (what == "color") d_.app.choose(color_in(words));
    else if (what == "layer") {
        d_.app.drawing.add_layer();
        d_.app.drawing.rename_layer(d_.app.drawing.layer().id, name_in(words));
    } else if (what == "name") d_.app.drawing.rename_layer(d_.app.drawing.layer().id, name_in(words));
    else if (what == "mark") choose_layer(name_in(words));
    else if (what == "clock") tell();
    else if (what == "open" || what == "save") {
        d_.picked(what == "open" ? Picking::Open : Picking::Save, name_in(words));
        frame();
    } else if (what == "export") export_to(words);
    else if (what == "ref") {
        d_.add_ref_file(name_in(words));
        frame();
    } else if (what == "library") {
        d_.open_library(name_in(words));
        frame();
    } else if (what == "import") {
        std::string files = name_in(words);
        for (size_t i = 2; i < words.size(); i++) files += "\n" + words[i];
        d_.picked(Picking::ImportBrushes, files);
        d_.wait_for_brushes();
        frame();
    } else if (what == "pack") {
        d_.picked(Picking::ExportBrushes, name_in(words));
        d_.wait_for_brushes();
        frame();
    } else if (what == "dump") dump(name_in(words));
    else if (what == "rescue") {
        d_.rescue = files::Rescue(name_in(words), ::getpid());
        d_.bring_back("");
        frame();
    } else if (what == "die") std::_Exit(0);
    else if (what == "leave") leave(name_in(words));
    else throw BadScript("what is " + what + "?");
    // The copies of what is not saved, which the app makes beside its work.
    while (!d_.app.is_busy()) {
        auto job = d_.next_copy(now_);
        if (!job) break;
        job->run();
        d_.take_copy(std::move(*job));
    }
    // And so are the brushes kept, if there is a folder for them.
    d_.keeper.wait();
    d_.keep_brushes(now_);
    d_.keeper.wait();
}

// The pointer goes to a place. `press` is how hard a pen presses there.
void Driver::go(double x, double y, double press) {
    x_ = x;
    y_ = y;
    if (pen_) {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_PEN_MOTION;
        e.pmotion.pen_state = tip();
        e.pmotion.x = float(x);
        e.pmotion.y = float(y);
        send(e);
        for (const auto& [axis, value] : {std::pair{SDL_PEN_AXIS_PRESSURE, press}, std::pair{SDL_PEN_AXIS_XTILT, tilt_}}) {
            SDL_Event a = blank_event();
            a.type = SDL_EVENT_PEN_AXIS;
            a.paxis.pen_state = tip();
            a.paxis.x = float(x);
            a.paxis.y = float(y);
            a.paxis.axis = axis;
            a.paxis.value = float(value);
            send(a);
        }
    } else {
        SDL_Event e = blank_event();
        e.type = SDL_EVENT_MOUSE_MOTION;
        e.motion.x = float(x);
        e.motion.y = float(y);
        send(e);
    }
    now_ += EVENT_NS;
    if (now_ >= drawn_ + FRAME_NS) frame();
}

void Driver::button(bool down, const Words& words) {
    SDL_Event e = blank_event();
    if (pen_) {
        e.type = down ? SDL_EVENT_PEN_DOWN : SDL_EVENT_PEN_UP;
        e.ptouch.pen_state = tip();
        e.ptouch.x = float(x_);
        e.ptouch.y = float(y_);
    } else {
        e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.button = has(words, "middle") ? SDL_BUTTON_MIDDLE : has(words, "right") ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
        e.button.x = float(x_);
        e.button.y = float(y_);
    }
    send(e);
    frame();
}

// Goes smoothly through some places in some milliseconds, beginning where the pointer is.
void Driver::path(const Words& words) {
    const uint64_t steps = std::max<uint64_t>(whole_number<uint64_t>(number(words, 1)), 1);
    std::vector<paint::Point> places{{x_, y_}};
    for (size_t i = 2; i + 1 < words.size(); i += 2) places.push_back({number(words, i), number(words, i + 1)});
    const size_t last = places.size() - 1;
    if (last == 0) throw BadScript("a path goes to at least one place");
    for (uint64_t s = 1; s <= steps; s++) {
        const double t = double(s) / double(steps) * double(last);
        const size_t k = std::min(size_t(t), last - 1);
        const double u = t - double(k);
        const paint::Point a = places[k == 0 ? 0 : k - 1], b = places[k], c = places[k + 1], d = places[std::min(k + 2, last)];
        const double press = std::sin(double(s) / double(steps) * 3.1416) * 0.9 + 0.1;
        go(bend(a.x, b.x, c.x, d.x, u), bend(a.y, b.y, c.y, d.y, u), press);
    }
}

void Driver::wheel(const Words& words) {
    SDL_Event e = blank_event();
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.x = words.size() > 2 ? float(number(words, 2)) : 0;
    e.wheel.y = float(number(words, 1));
    send(e);
    frame();
}

// Shows a place of the canvas in the middle of what the bar leaves free, zoomed and turned by some degrees.
void Driver::look_at(const Words& words) {
    App& a = d_.app;
    a.camera.zoom = std::clamp(number(words, 3), paint::MIN_ZOOM, paint::MAX_ZOOM);
    a.camera.turn_to(0, 0, words.size() > 4 ? number(words, 4) * 3.14159265358979 / 180 : 0);
    const paint::Point seen = a.camera.to_canvas(a.w * a.scale / 2, (a.h + BAR_H) * a.scale / 2);
    a.camera.x += number(words, 1) - seen.x;
    a.camera.y += number(words, 2) - seen.y;
}

void Driver::take_brush(const Words& words) {
    // By its number on the panel, or by its id.
    const std::vector<std::string>& pins = d_.app.library.pins();
    const bool counted = words[1].size() == 1 && words[1][0] >= '1' && size_t(words[1][0] - '1') < pins.size();
    const std::string id = counted ? pins[size_t(words[1][0] - '1')] : words[1];
    if (!d_.app.library.find(id)) throw BadScript("there is no brush " + id);
    d_.app.take(id);
    paint::Brush& b = *d_.app.library.sliders(id);
    b.size = float(number(words, 2));
    b.opacity = float(number(words, 3));
    b.smooth = float(number(words, 4));
    b.hard = float(number(words, 5));
    b.flow = float(number(words, 6));
}

void Driver::open_studio(const std::string& id) {
    App& a = d_.app;
    if (id == "new") a.make_brush(a.library.sets().front().id);
    else if (a.library.find(id)) a.change_brush(id);
    else throw BadScript("there is no brush " + id);
    frame();
}

void Driver::choose_layer(const std::string& name) {
    for (const paint::Layer& l : d_.app.drawing.layers())
        if (l.name == name) return d_.app.drawing.choose(l.id);
    throw BadScript("there is no layer " + name);
}

// To a corner of the box around what is taken up.
void Driver::go_to_corner(const Words& words) {
    const auto box = d_.app.handle_box();
    const auto i = whole_number<size_t>(number(words, 1));
    if (!box || i >= box->size()) throw BadScript("there is no such corner");
    go((*box)[i].x, (*box)[i].y, 0);
}

void Driver::key(const Words& words) {
    const uint32_t code = key_of(name_in(words));
    SDL_Event e = blank_event();
    e.key.key = code;
    if (words[0] != "let") {
        e.type = SDL_EVENT_KEY_DOWN;
        if (has(words, "ctrl")) e.key.mod |= SDL_KMOD_LCTRL;
        if (has(words, "shift") || code == KEY_SHIFT) e.key.mod |= SDL_KMOD_LSHIFT;
        if (has(words, "alt") || code == KEY_ALT) e.key.mod |= SDL_KMOD_LALT;
        send(e);
    }
    if (words[0] != "hold") {
        e.type = SDL_EVENT_KEY_UP;
        e.key.mod = SDL_KMOD_NONE;
        send(e);
    }
    frame();
}

// Types some words. SDL only tells where in the memory they are, so they stay there until the picture is made.
void Driver::type(const Words& words) {
    std::string text;
    for (size_t i = 1; i < words.size(); i++) text += (i > 1 ? " " : "") + words[i];
    SDL_Event e = blank_event();
    e.type = SDL_EVENT_TEXT_INPUT;
    e.text.text = text.c_str();
    send(e);
    frame();
}

void Driver::export_to(const Words& words) {
    d_.app.bare = has(words, "bare");
    d_.app.part.reset();
    if (const size_t i = d_.app.bare ? 3 : 2; words.size() > i) {
        auto whole = [&](size_t k) { return whole_number<int64_t>(number(words, i + k)); };
        d_.app.part = paint::Area{whole(0), whole(1), whole(2), whole(3)};
    }
    d_.picked(Picking::Export, name_in(words));
    frame();
}

// The app ends as if the session did.
void Driver::leave(const std::string& path) {
    SDL_Event e = blank_event();
    e.type = SDL_EVENT_QUIT;
    send(e);
    frame();
    d_.finish(now_);
    dump(path);
    std::_Exit(0);
}

// What the app does before every picture.
void Driver::listen() {
    for (SDL_Event e; SDL_PollEvent(&e);) d_.take(e);
    d_.app.tick(now_);
}

// One picture, as the app makes it.
void Driver::turn() {
    listen();
    d_.view.draw(d_.app);
}

// The same, shown, and how long that took.
void Driver::frame() {
    if (quick_) {
        listen();
        drawn_ = now_;
        return;
    }
    const uint64_t start = SDL_GetTicksNS();
    turn();
    d_.view.present();
    const uint64_t spent = SDL_GetTicksNS() - start;
    drawn_ = now_;
    frames_++;
    spent_ns_ += spent;
    longest_ns_ = std::max(longest_ns_, spent);
}

// A new picture of the window, before it is shown. The strokes in the library come a few at a time, so it waits for all of
// them. None come while something is drawn.
Surface Driver::seen() {
    do turn();
    while (d_.app.is_behind() && !d_.app.drawing.is_drawing());
    Surface s(SDL_RenderReadPixels(d_.view.renderer(), nullptr));
    if (!s) throw BadScript("the window cannot be read");
    return s;
}

void Driver::shot(const std::string& path) {
    const bool good = SDL_SavePNG(seen().get(), path.c_str());
    d_.view.present();
    if (!good) throw BadScript(path + " cannot be written");
}

// The same to the standard output, as red, green and blue without anything around it.
void Driver::film() {
    const Surface s(SDL_ConvertSurface(seen().get(), SDL_PIXELFORMAT_RGB24));
    if (!s) throw BadScript("the window cannot be read");
    for (int y = 0; y < s->h; y++) {
        const char* row = static_cast<const char*>(s->pixels) + size_t(y) * size_t(s->pitch);
        if (std::fwrite(row, 3, size_t(s->w), stdout) != size_t(s->w)) throw BadScript("the film cannot be written");
    }
    d_.view.present();
}

void Driver::tell() {
    const double mean = double(spent_ns_) / double(std::max<uint64_t>(frames_, 1)) / 1e6;
    std::fprintf(stderr, "%llu pictures, %.2f ms each, the longest %.2f ms; wish %s; unsaved %s; note \"%s\"\n", (unsigned long long)frames_, mean,
                 double(longest_ns_) / 1e6, name_of(d_.app.wish), d_.app.is_unsaved() ? "true" : "false", d_.app.note.c_str());
    frames_ = spent_ns_ = longest_ns_ = 0;
}

int complain(const std::string& what) {
    std::fprintf(stderr, "drive: %s\n", what.c_str());
    return 1;
}

int run(const char* script) {
    const files::Bytes bytes = files::read_file(script);
    std::istringstream lines(std::string(bytes.begin(), bytes.end()));
    std::string line;
    std::getline(lines, line);
    size_t n = 1;
    try {
        const Words first = words_of(line);
        if (first.size() != 4 || first[0] != "size") throw BadScript("say the size of the window first");
        Driver r(number(first, 1), number(first, 2), number(first, 3));
        while (std::getline(lines, line)) {
            n++;
            const Words words = words_of(line);
            if (!words.empty() && words[0][0] != '#') r.act(words);
        }
    } catch (const BadScript& e) {
        return complain("line " + std::to_string(n) + ": " + e.what());
    } catch (const files::BadFile& e) {
        return complain("line " + std::to_string(n) + ": " + e.what());
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return complain("which script?");
    try {
        return run(argv[1]);
    } catch (const files::BadFile& e) {
        return complain(std::string(argv[1]) + ": " + e.what());
    } catch (const look::BadFont& e) {
        return complain(std::string("the font ") + e.what());
    } catch (const NoWindow& e) {
        return complain(e.what());
    }
}
