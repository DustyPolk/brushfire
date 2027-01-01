// Our own brush files, and the way into those of other programs.
#include "files/brushes.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>

#include "files/json.hpp"
#include "files/letters.hpp"
#include "files/zip.hpp"

namespace files {

namespace {

constexpr int VERSION = 1;
constexpr const char* LIST = "brushes.json";
constexpr size_t MOST_BRUSHES = 512;
// Bytes of brushes.json. With the longest texts that are read, in 512 brushes that all have a second one and another one to go back to, it
// gets 48 MB long. So whatever was read can be written, and read again.
constexpr size_t MOST_TEXT = 64u << 20;
constexpr size_t MOST_UNPACKED = 512u << 20;  // all pictures of a file together
constexpr size_t MOST_WORK = 2048u << 20;     // bytes and pixels that are unpacked to get them
constexpr size_t MOST_PICTURE = 64u << 20;    // bytes or pixels of one that comes in, before it is made smaller

[[noreturn]] void damaged() { throw BadFile("it is damaged"); }

// Counts down the room that the pictures of one file may take.
void take_room(size_t& left, size_t n) {
    if (n > left) throw BadFile("its pictures are too big");
    left -= n;
}

// Writing

class Writer {
public:
    Json brush(const paint::Recipe& r) {
        Json::Object out{{"name", {r.name}}};
        if (!r.maker.empty()) out.push_back({"maker", {r.maker}});
        if (!r.note.empty()) out.push_back({"note", {r.note}});
        out.push_back({"settings", settings(r)});
        if (!(r.pressure == paint::Bend{})) {
            Json::List knots;
            for (const paint::Bend::Knot& k : r.pressure.knots()) knots.push_back({Json::List{{double(k.x)}, {double(k.y)}}});
            out.push_back({"pressure", {std::move(knots)}});
        }
        if (r.tip) out.push_back({"tip", picture(*r.tip)});
        if (r.grain) out.push_back({"grain", picture(*r.grain)});
        if (r.second) out.push_back({"second", brush(*r.second)});
        return {std::move(out)};
    }

    // The parts of the file with the pictures.
    std::vector<Part> pictures() const {
        std::vector<Bytes> files = encode_gray_pngs(pixels_);
        std::vector<Part> out;
        for (size_t i = 0; i < files.size(); i++) out.push_back({name_of(i), std::move(files[i]), true});
        return out;
    }

private:
    static std::string name_of(size_t picture) { return "pictures/" + std::to_string(picture) + ".png"; }
    static Json settings(const paint::Recipe& r) {
        static const paint::Recipe usual;
        Json::Object out;
        for (const paint::Setting& s : paint::settings()) {
            const float v = s.get(r);
            if (v == s.get(usual)) continue;
            Json value{double(v)};
            if (s.unit == paint::Unit::Switch) value = {v != 0};
            if (s.unit == paint::Unit::Choice) value = {std::string(s.choices[size_t(v)])};
            out.push_back({s.key, std::move(value)});
        }
        return {std::move(out)};
    }

    // A picture that is there already is not written again.
    Json picture(const paint::Gray& g) {
        const auto [number, is_new] = numbers_.try_emplace(g.print(), pixels_.size());
        if (is_new) pixels_.push_back({uint32_t(g.w()), uint32_t(g.h()), g.pixels()});
        // Whoever reads it makes one picture for each name that a file of pixels goes by.
        if (named_.insert({g.print(), g.name()}).second) take_room(room_, size_t(g.w()) * size_t(g.h()));
        return {Json::Object{{"file", {name_of(number->second)}}, {"name", {g.name()}}}};
    }

    std::map<uint64_t, size_t> numbers_;
    std::vector<GrayPixels> pixels_;  // of the brushes, which have to stay where they are
    std::set<std::pair<uint64_t, std::string>> named_;
    size_t room_ = MOST_UNPACKED;
};

// Reading

std::string text_at(const Json& from, std::string_view name, std::string otherwise = {}) {
    const Json* v = from.at(name);
    const std::string* s = v ? v->as<std::string>() : nullptr;
    return s ? *s : otherwise;
}

// A number that a float can hold. What is wrong with it is mended by whoever it is for.
float narrow(double d) { return float(std::clamp(d, -1e30, 1e30)); }

void read_settings(paint::Recipe& r, const Json& from) {
    const auto* all = from.as<Json::Object>();
    if (!all) return;
    for (const auto& [key, value] : *all) {
        const paint::Setting* s = paint::setting(key);
        if (!s) continue;
        if (s->unit == paint::Unit::Switch) {
            if (const bool* b = value.as<bool>()) s->set(r, *b ? 1.0f : 0.0f);
        } else if (s->unit == paint::Unit::Choice) {
            const std::string* word = value.as<std::string>();
            for (size_t i = 0; word && i < s->choices.size(); i++)
                if (*word == s->choices[i]) s->set(r, float(i));
        } else if (const double* d = value.as<double>()) {
            s->set(r, narrow(*d));
        }
    }
    // A slider cannot end before it begins.
    r.most_size = std::max(r.most_size, r.least_size);
    r.most_opacity = std::max(r.most_opacity, r.least_opacity);
}

paint::Bend read_bend(const Json& from) {
    std::vector<paint::Bend::Knot> knots;
    if (const auto* list = from.as<Json::List>())
        for (const Json& item : *list) {
            const auto* pair = item.as<Json::List>();
            if (!pair || pair->size() != 2) continue;
            const double *x = (*pair)[0].as<double>(), *y = (*pair)[1].as<double>();
            if (x && y) knots.push_back({narrow(*x), narrow(*y)});
        }
    return paint::Bend(std::move(knots));
}

class Unpacker {
public:
    Unpacker(const Zip& zip, std::vector<std::string>& left_out) : zip_(zip), left_out_(left_out) {}

    paint::Recipe brush(const Json& from) {
        paint::Recipe r = part(from);
        if (const Json* v = from.at("second")) r.second = std::make_shared<const paint::Recipe>(part(*v));
        return r;
    }

private:
    // All but a second brush, which has none of its own.
    paint::Recipe part(const Json& from) {
        if (!from.as<Json::Object>()) damaged();
        paint::Recipe r;
        r.name = as_name(text_at(from, "name", r.name));
        r.maker = as_name(text_at(from, "maker"));
        r.note = as_note(text_at(from, "note"));
        if (const Json* v = from.at("settings")) read_settings(r, *v);
        if (const Json* v = from.at("pressure")) r.pressure = read_bend(*v);
        if (const Json* v = from.at("tip")) r.tip = picture(*v, "tip", r.name);
        if (const Json* v = from.at("grain")) r.grain = picture(*v, "grain", r.name);
        return r;
    }

    // None if it cannot be had, which is said.
    paint::Picture picture(const Json& from, const char* what, const std::string& brush_name) {
        const std::string file = text_at(from, "file"), name = as_name(text_at(from, "name"));
        if (const auto found = made_.find({file, name}); found != made_.end()) return found->second;
        const std::string lost = std::string("The ") + what + " of “" + brush_name + "” ";
        auto leave = [&](const std::string& why) {
            if (std::find(left_out_.begin(), left_out_.end(), lost + why) == left_out_.end()) left_out_.push_back(lost + why);
            return paint::Picture{};
        };
        if (!zip_.has(file)) return leave("is missing");
        const paint::Picture& its = unpacked(file, name);
        if (!its) return leave("could not be read");
        take_room(room_, its->pixels().size());
        paint::Picture& made = made_[{file, name}] = its;
        if (its->name() != name) made = std::make_shared<const paint::Gray>(its->w(), its->h(), its->pixels(), name);
        return made;
    }

    // The picture in one part of the file, which is unpacked once, whatever names it goes by. None if it cannot be read.
    const paint::Picture& unpacked(const std::string& file, const std::string& name) {
        const auto [at, is_new] = unpacked_.try_emplace(file);
        if (!is_new) return at->second;
        // Many parts may lie at the same place of the file, so the work has an end as well. Each counts as the biggest until its size is known,
        // and a damaged one does so for good.
        take_room(work_, std::min(zip_.size_of(file), MOST_PICTURE) + MOST_PICTURE);
        try {
            GrayImage image = decode_gray_png(zip_.read(file, MOST_PICTURE), MOST_PICTURE);
            work_ += MOST_PICTURE - image.pixels.size();
            at->second = picture_of(image.w, image.h, std::move(image.pixels), name);
        } catch (const BadFile&) {}
        return at->second;
    }

    const Zip& zip_;
    std::vector<std::string>& left_out_;
    std::map<std::string, paint::Picture> unpacked_;
    std::map<std::pair<std::string, std::string>, paint::Picture> made_;  // by the part of the file and the name
    size_t work_ = MOST_WORK, room_ = MOST_UNPACKED;
};

bool is_ours(std::span<const uint8_t> data) { return is_zip(data) && Zip(data).has(LIST); }

// Other programs know no brush that makes up the pressure of a mouse. Without it, those that go by the pressure would paint with a mouse as
// under the heaviest hand. A pen feels nothing of it.
Box for_a_mouse(Box box) {
    const paint::Setting& made_up = *paint::setting("mouse_pressure");
    for (Kept& k : box.brushes)
        if (!made_up.idle(k.recipe)) made_up.put(k.recipe, 1);
    return box;
}

}  // namespace

Bytes pack_brushes(const Box& box) {
    if (box.brushes.size() > MOST_BRUSHES) throw BadFile("there are more than 512 brushes");
    Writer writer;
    Json::List brushes;
    for (const Kept& k : box.brushes) {
        Json brush = writer.brush(k.recipe);
        if (k.origin) std::get<Json::Object>(brush.is).push_back({"origin", writer.brush(*k.origin)});
        brushes.push_back(std::move(brush));
    }
    Json::Object all{{"brushfire", {double(VERSION)}}};
    if (!box.name.empty()) all.push_back({"set", {box.name}});
    all.push_back({"brushes", {std::move(brushes)}});
    const std::string text = write_json({std::move(all)});
    std::vector<Part> parts = writer.pictures();
    parts.insert(parts.begin(), {LIST, {text.begin(), text.end()}});
    return zip(parts);
}

Box unpack_brushes(std::span<const uint8_t> data) {
    if (!is_zip(data)) throw BadFile("it is not a Brushfire brush file");
    const Zip zip(data);
    if (!zip.has(LIST)) throw BadFile("it is not a Brushfire brush file");
    const Bytes text = zip.read(LIST, MOST_TEXT);
    const Json all = parse_json({reinterpret_cast<const char*>(text.data()), text.size()});
    const Json* version = all.at("brushfire");
    const double* number = version ? version->as<double>() : nullptr;
    if (!number || !(*number >= 1)) throw BadFile("it is not a Brushfire brush file");
    if (*number > VERSION) throw BadFile("it was made by a newer version of Brushfire");
    const Json* list = all.at("brushes");
    const auto* brushes = list ? list->as<Json::List>() : nullptr;
    if (!brushes) damaged();
    if (brushes->empty()) throw BadFile("there is no brush in it");
    if (brushes->size() > MOST_BRUSHES) throw BadFile("it has more than 512 brushes");
    Box box;
    box.name = as_name(text_at(all, "set"));
    Unpacker unpacker(zip, box.left_out);
    for (const Json& from : *brushes) {
        Kept kept{unpacker.brush(from), {}};
        if (const Json* origin = from.at("origin")) kept.origin = unpacker.brush(*origin);
        box.brushes.push_back(std::move(kept));
    }
    return box;
}

Box open_brushes(std::span<const uint8_t> data, const std::string& called) {
    const std::string name = as_name(called);
    if (is_ours(data)) return unpack_brushes(data);
    if (is_procreate(data)) return for_a_mouse(from_procreate(data, name));
    if (is_photoshop(data)) return for_a_mouse(from_photoshop(data, name));
    if (is_gimp(data)) return for_a_mouse(from_gimp(data, name));
    Decoded picture;
    try {
        picture = decode_image(data);
    } catch (const BadFile& bad) {
        if (std::string_view(bad.what()) != "the image format is not supported") throw;
        throw BadFile("it is neither a brush file nor a PNG, JPEG, WebP, BMP, or GIF picture");
    }
    paint::Recipe r = paint::new_brush();
    if (!name.empty()) r.name = name;
    r.spacing = 0.1f;
    r.tip = tip_from(picture.image, r.name);
    return {{}, {{std::move(r), {}}}, {}};
}

Box load_brushes(const std::string& path) { return open_brushes(read_file(path), std::filesystem::path(path).stem().string()); }

}  // namespace files
