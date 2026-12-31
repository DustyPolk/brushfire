// Brushes of Procreate: that they come out as brushes that paint alike, and that no broken file does harm.
#include "doctest.h"

#include <array>
#include <limits>
#include <random>

#include "files/brushes.hpp"
#include "files/zip.hpp"
#include "plists.hpp"
#include "samples.hpp"

using namespace files;
using paint::Recipe;
using samples::fault;

namespace {

using Values = Plist::Object;
using Lines = std::vector<std::string>;

// The settings of a brush the way Procreate keeps them: numbers beside their names, and all else as objects that they link to.
Bytes settings(Values values) {
    Plist::List table{{"$null"}, {}, {Values{{"$classname", {"SilicaBrush"}}}}};
    auto away = [&](Plist p) {
        table.push_back(std::move(p));
        return Plist{Plist::Link{table.size() - 1}};
    };
    for (auto& [name, value] : values) {
        if (value.as<std::string>()) value = away(value);
        if (const auto* points = value.as<Plist::List>()) {
            Plist::List links;
            for (const Plist& p : *points) links.push_back(away(p));
            value = away({Values{{"points", away({Values{{"NS.objects", {links}}}})}}});
        }
    }
    values.push_back({"$class", {Plist::Link{2}}});
    table[1] = {std::move(values)};
    return samples::written({Values{{"$archiver", {"NSKeyedArchiver"}}, {"$objects", {table}}}});
}
Plist curve(const Lines& points) {
    Plist::List list;
    for (const std::string& p : points) list.push_back({p});
    return {list};
}

Bytes png(uint32_t w, uint32_t h, const std::vector<uint8_t>& gray, uint8_t alpha = 255) {
    Bytes px;
    for (uint8_t v : gray) px.insert(px.end(), {v, v, v, alpha});
    return encode_png(w, h, px);
}

std::vector<Part> parts(const std::string& folder, Values values, std::vector<Part> pictures = {}) {
    std::vector<Part> out{{folder + "Brush.archive", settings(std::move(values))}};
    for (Part& p : pictures) out.push_back({folder + p.name, std::move(p.data)});
    return out;
}
Bytes brush(Values values, std::vector<Part> pictures = {}) { return zip(parts("", std::move(values), std::move(pictures))); }

Box opened(std::span<const uint8_t> file) { return from_procreate(file, "My file"); }
Recipe read(Values values, std::vector<Part> pictures = {}) {
    Box box = opened(brush(std::move(values), std::move(pictures)));
    REQUIRE(box.brushes.size() == 1);
    return box.brushes[0].recipe;
}
Lines lost(Values values, std::vector<Part> pictures = {}) { return opened(brush(std::move(values), std::move(pictures))).left_out; }

Lines names_in(const Box& box) {
    Lines out;
    for (const Kept& k : box.brushes) out.push_back(k.recipe.name);
    return out;
}

// How many pixels of the canvas the picture of a grain is wide, for a brush of this size.
float tile(const Recipe& r, float size) { return float(r.grain->w()) * r.grain_scale * (1 + r.grain_zoom * (size / 256 - 1)); }

const Part TIP{"Shape.png", png(2, 2, {255, 0, 0, 128})};
const Part GRAIN{"Grain.png", png(4, 4, std::vector<uint8_t>(16, 200))};

}  // namespace

TEST_CASE("a brush of Procreate keeps its name, its maker and what means the same in both programs") {
    const Bytes file = brush({{"name", {"Dry ink"}}, {"authorName", {"Somebody"}}, {"plotSmoothing", {0.3}}, {"shapeRotation", {-1.0}},
                              {"shapeCount", {0.25}}, {"dynamicsJitterSize", {0.4}}, {"dynamicsPressureSize", {0.5}},
                              {"dynamicsPressureOpacityTransfer", {0.6}}, {"dynamicsPressureOpacity", {0.7}}, {"shapeFlipXJitter", {true}},
                              {"oriented", {true}}});
    CHECK(is_procreate(file));
    const Box box = opened(file);
    CHECK(box.name == "");
    CHECK(box.left_out.empty());
    REQUIRE(box.brushes.size() == 1);
    CHECK(!box.brushes[0].origin);
    const Recipe& r = box.brushes[0].recipe;
    CHECK(r.name == "Dry ink");
    CHECK(r.maker == "Somebody");
    CHECK(r.smooth == 0.3f);
    CHECK(r.rotation == -1);
    CHECK(r.count == 4);
    CHECK(r.size_jitter == 0.4f);
    CHECK(r.pressure_size == 0.5f);
    CHECK(r.pressure_opacity == 0.6f);
    CHECK(r.pressure_flow == 0.7f);
    CHECK(r.flip_x);
    CHECK(!r.flip_y);
    CHECK(r.upright);
}

TEST_CASE("a brush that says nothing about itself is a round one that can be used") {
    const Recipe r = read({});
    CHECK(!r.name.empty());
    CHECK(!r.tip);
    CHECK(!r.grain);
    CHECK(!r.second);
    CHECK(r.hard == 1);
    CHECK(r.size >= 10);
    CHECK(r.size <= 120);
    CHECK(r.opacity == 1);
    CHECK(r.flow == 1);
    CHECK(r.spacing < 0.1f);
    CHECK(lost({}).empty());
}

TEST_CASE("the stamps of a brush are as far apart as in Procreate") {
    // Measured on strokes that Procreate painted. The files of 2015 say nothing about a rule.
    CHECK(read({{"plotSpacing", {0.55077}}}).spacing == doctest::Approx(0.5756).epsilon(0.002));
    CHECK(read({{"plotSpacing", {1.00639}}}).spacing == doctest::Approx(1.0427).epsilon(0.002));
    CHECK(read({{"plotSpacing", {0.414}}, {"plotSpacingVersion", {1.0}}}).spacing == doctest::Approx(0.6).epsilon(0.02));
    CHECK(read({{"plotSpacing", {0.844}}, {"plotSpacingVersion", {1.0}}}).spacing == doctest::Approx(1.19).epsilon(0.02));
}

TEST_CASE("older files have one number for the jitter to all sides") {
    const Recipe old = read({{"plotJitter", {1.0}}});
    CHECK(old.lateral_jitter > 0.5f);
    CHECK(old.linear_jitter == old.lateral_jitter);
    const Recipe both = read({{"plotJitter", {1.0}}, {"plotJitterLongitudinal", {0.0}}});
    CHECK(both.lateral_jitter == old.lateral_jitter);
    CHECK(both.linear_jitter == 0);
    CHECK(lost({{"name", {"Spray"}}, {"plotJitter", {7.9}}}) == Lines{"Its stamps are not thrown as far to the sides"});
}

TEST_CASE("the sliders of a brush go as far as in Procreate, and start where it can be used") {
    // A size of a quarter is that of a slider in its middle, as the files keep the squares.
    const Recipe r = read({{"minSize", {0.125}}, {"maxSize", {0.5}}, {"paintSize", {0.25}}, {"minOpacity", {0.2}}, {"maxOpacity", {0.6}},
                           {"paintOpacity", {0.5}}});
    CHECK(r.least_size == 32);
    CHECK(r.most_size == 128);
    CHECK(r.size == 80);
    CHECK(r.least_opacity == doctest::Approx(0.2));
    CHECK(r.most_opacity == doctest::Approx(0.6));
    CHECK(r.opacity == doctest::Approx(0.4));
    // Made for a canvas of ten thousand pixels.
    const Recipe huge = read({{"maxSize", {16.0}}, {"paintSize", {1.0}}});
    CHECK(huge.most_size == 500);
    CHECK(huge.size <= 150);
    CHECK(lost({{"name", {"Huge"}}, {"maxSize", {2.0}}}) == Lines{"Sizes above 500 px were left out"});
    CHECK(lost({{"name", {"Large"}}, {"maxSize", {1.9}}}).empty());
    // Somebody left the slider at its end.
    CHECK(read({{"paintOpacity", {0.001}}}).opacity >= 0.05f);
}

TEST_CASE("a brush whose opacity is limited lays less with each stamp") {
    CHECK(read({{"dynamicsGlazedFlow", {0.5}}}).flow == doctest::Approx(0.1768).epsilon(0.001));
    CHECK(read({{"minOpacity", {0.5}}, {"maxOpacity", {0.5}}}).flow == doctest::Approx(0.1768).epsilon(0.001));
    CHECK(read({{"dynamicsGlazeFlow", {0.5}}}).flow == doctest::Approx(0.1768).epsilon(0.001));  // as older files call it
}

TEST_CASE("a tip paints where its picture is bright, or where it is dark if it is inverted") {
    using Gray = std::vector<uint8_t>;
    CHECK(read({}, {TIP}).tip->pixels() == Gray{255, 0, 0, 128});
    CHECK(read({{"shapeInverted", {true}}}, {TIP}).tip->pixels() == Gray{0, 255, 255, 127});
    // What can be seen through does not paint, whatever color is behind it.
    CHECK(read({}, {{"Shape.png", png(2, 1, {255, 255}, 0)}}).tip->pixels() == Gray{0, 0});
    CHECK(read({{"shapeInverted", {true}}}, {{"Shape.png", png(2, 1, {0, 0}, 0)}}).tip->pixels() == Gray{0, 0});
}

TEST_CASE("a tip that was turned in Procreate comes turned") {
    using Gray = std::vector<uint8_t>;
    const Part wide{"Shape.png", png(3, 2, {10, 20, 30, 40, 50, 60})};
    auto turned = [&](double how) { return read({{"shapeOrientation", {how}}}, {wide}).tip; };
    CHECK(turned(1)->pixels() == Gray{10, 20, 30, 40, 50, 60});
    CHECK(turned(2)->pixels() == Gray{60, 50, 40, 30, 20, 10});
    CHECK(turned(3)->w() == 2);
    CHECK(turned(3)->pixels() == Gray{30, 60, 20, 50, 10, 40});
    CHECK(turned(4)->w() == 2);
    CHECK(turned(4)->pixels() == Gray{40, 10, 50, 20, 60, 30});
}

TEST_CASE("a big tip gets smaller, as no brush is as wide, and a big grain keeps its size") {
    const Bytes picture = png(1500, 2, std::vector<uint8_t>(3000, 200));
    const Recipe r = read({}, {{"Shape.png", picture}, {"Grain.png", picture}});
    CHECK(r.tip->w() == 1024);
    CHECK(r.grain->w() == 1500);
}

TEST_CASE("a tip whose pixels are to stay sharp is made of big squares") {
    const Values pixel{{"name", {"Pixel"}}, {"shapeFilter", {false}}};
    const paint::Picture tip = read(pixel, {TIP}).tip;
    REQUIRE(tip->w() >= 256);
    REQUIRE(tip->w() == tip->h());
    const size_t w = size_t(tip->w());
    for (size_t y = 0; y < w; y++)
        for (size_t x = 0; x < w; x++) REQUIRE(tip->pixels()[y * w + x] == std::array{255, 0, 0, 128}[(y * 2 / w) * 2 + x * 2 / w]);
    CHECK(lost(pixel, {TIP}) == Lines{"Its hard pixel edges come out smooth"});
}

TEST_CASE("the circles that Procreate has itself are round tips, from hard to soft") {
    auto hard = [](const char* name) { return read({{"bundledShapePath", {name}}}).hard; };
    CHECK(hard("Brush-Preset-Hard.png") == 1);
    CHECK(hard("Brush-Preset-Medium-Hard.png") < 1);
    CHECK(hard("Brush-Preset-Medium.png") < hard("Brush-Preset-Medium-Hard.png"));
    CHECK(hard("Brush-Preset-Soft.png") == 0);
    CHECK(lost({{"bundledShapePath", {"Brush-Preset-Soft.png"}}, {"bundledGrainPath", {"Brush-Preset-Blank.png"}}}).empty());
}

TEST_CASE("a picture that only Procreate has is told, unless the file brings it along") {
    const Values values{{"name", {"Old rock"}}, {"bundledShapePath", {"Rock-1.png"}}, {"bundledGrainPath", {"Paper-3.png"}}};
    const Lines left = lost(values);
    REQUIRE(left.size() == 2);
    CHECK(left[0].starts_with("Its tip is a picture that only Procreate has"));
    CHECK(left[1].starts_with("Its grain is a picture that only Procreate has"));
    const std::vector<Part> pictures{{"Rock-1.png", TIP.data}, {"Paper-3.png", GRAIN.data}};
    CHECK(lost(values, pictures).empty());
    CHECK(read(values, pictures).tip->w() == 2);
    CHECK(read(values, pictures).grain->w() == 4);
}

TEST_CASE("a grain is as big on the canvas as in Procreate") {
    const std::vector<Part> pictures{{"Grain.png", png(64, 64, std::vector<uint8_t>(64 * 64, 90))}};
    // One that lies still, by the pixels of its picture.
    const Recipe still = read({{"textureApplication", {1.0}}, {"textureScale", {2.0}}, {"textureZoom", {0.0}}}, pictures);
    CHECK(!still.grain_moves);
    CHECK(tile(still, 50) == doctest::Approx(64 * 2 / 1.414));
    CHECK(tile(still, 500) == doctest::Approx(64 * 2 / 1.414));
    // One that moves: always the same, or 1.41 times as wide as the brush.
    const Recipe cropped = read({{"textureScale", {0.5}}, {"textureZoom", {1.0}}}, pictures);
    CHECK(cropped.grain_moves);
    CHECK(tile(cropped, 50) == doctest::Approx(181));
    CHECK(tile(cropped, 500) == doctest::Approx(181));
    const Recipe grows = read({{"textureScale", {0.5}}, {"textureZoom", {0.0}}}, pictures);
    CHECK(tile(grows, 100) == doctest::Approx(0.5 * 141.4).epsilon(0.001));
    CHECK(tile(grows, 400) == doctest::Approx(0.5 * 565.6).epsilon(0.001));
}

TEST_CASE("a grain cuts as deep and in the same way as in Procreate") {
    const Recipe r = read({{"textureInverted", {true}}, {"grainDepth", {0.8}}, {"grainDepthMinimum", {0.2}}, {"textureContrast", {-0.4}},
                           {"grainBlendMode", {10.0}}, {"grainBlendModeExtended", {27.0}},
                           {"dynamicsPressureGrainDepthCurve", curve({"{0, 1}", "{1, 0}"})}}, {GRAIN});
    CHECK(r.grain_inverted);
    CHECK(r.grain->pixels()[0] == 200);
    CHECK(r.grain_depth == 0.8f);
    CHECK(r.grain_depth_least == doctest::Approx(0.25));  // a part of the depth
    CHECK(r.grain_depth_pressure == -1);
    CHECK(r.grain_contrast == -0.4f);
    CHECK(r.grain_cut == paint::Cut::Height);  // the newer key counts
}

TEST_CASE("the ways of rendering are told by three switches, or by one number in older files") {
    using paint::Glaze;
    auto by_switches = [](bool most, bool steady, bool blends, double water) {
        return read({{"renderingMaxTransfer", {most}}, {"renderingModulatedTransfer", {steady}}, {"renderingRecursiveMixing", {blends}},
                     {"dynamicsMix", {water}}}).glaze;
    };
    CHECK(by_switches(true, false, false, 0) == Glaze::Light);
    CHECK(by_switches(true, true, false, 0) == Glaze::Uniform);
    CHECK(by_switches(false, false, false, 0) == Glaze::Intense);
    CHECK(by_switches(false, true, false, 0) == Glaze::Heavy);
    CHECK(by_switches(false, true, true, 0.5) == Glaze::UniformBlending);
    CHECK(by_switches(false, false, true, 0.5) == Glaze::IntenseBlending);
    auto by_number = [](double type, double water) { return read({{"dynamicsRenderType", {type}}, {"dynamicsMix", {water}}}).glaze; };
    CHECK(by_number(1, 0.5) == Glaze::Intense);
    CHECK(by_number(2, 0.5) == Glaze::Light);
    CHECK(by_number(3, 0.5) == Glaze::IntenseBlending);
}

TEST_CASE("a brush that blends covers like a dry one as long as there is no water in its paint") {
    const Values blends{{"name", {"Oil"}}, {"renderingRecursiveMixing", {true}}, {"dynamicsLoad", {0.25}}, {"dynamicsPressureMix", {0.0}},
                        {"dynamicsWetAccumulation", {0.9}}};
    CHECK(read(blends).glaze == paint::Glaze::Intense);
    CHECK(lost(blends).empty());
    Values wet = blends;
    wet.insert(wet.end(), {{"dynamicsMix", {0.75}}, {"dynamicsMixSoftening", {0.5}}, {"wetEdgesAmount", {0.8}}});
    const Recipe r = read(wet);
    CHECK(r.glaze == paint::Glaze::IntenseBlending);
    CHECK(r.dilution == 0.5f);  // so the paint is about as clear as with the same water in a glaze
    CHECK(r.grade == -0.5f);
    CHECK(r.wet_edges == 0);  // previews of wet paint show none
    CHECK(r.charge == 0.25f);
    CHECK(r.pull == 0.9f);
    CHECK(r.attack == 1);  // a new brush of Procreate has 0 there, and covers all the same
    CHECK(lost(wet).empty());
    wet.insert(wet.end(), {{"burntEdgesAmount", {0.5}}, {"blendMode", {2.0}}});
    CHECK(lost(wet) == Lines{"“Blend mode” does nothing in wet paint"});
}

TEST_CASE("water in a glaze makes the stroke clearer, however much its stamps add up") {
    const Recipe r = read({{"renderingModulatedTransfer", {true}}, {"dynamicsMix", {0.75}}, {"paintOpacity", {0.8}}});
    CHECK(r.glaze == paint::Glaze::Heavy);
    CHECK(r.opacity == doctest::Approx(0.4));
    CHECK(r.most_opacity == 1);  // whoever wants it as strong as without water can have that
    CHECK(r.flow == 1);
    CHECK(read({{"renderingMaxTransfer", {true}}, {"dynamicsMix", {1.0}}}).opacity >= 0.1f);
    CHECK(lost({{"name", {"Wash"}}, {"renderingMaxTransfer", {true}}, {"dynamicsMix", {0.4}}}) ==
          Lines{"It does not mix with the paint on the canvas"});
}

TEST_CASE("wet edges take as much off the rim of a stroke as in the previews") {
    CHECK(read({{"wetEdgesAmount", {0.8}}}).wet_edges == doctest::Approx(0.4));
    CHECK(read({{"wetEdgesAmount", {0.001}}}).wet_edges == 0);  // which the slider shows as 0 %
}

TEST_CASE("a brush that ProCraft wrote paints as it does there") {
    const Plist straight = curve({"{0, 0}", "{1, 1}"});
    const Values values{{"dynamicsPressureOverall", straight}, {"dynamicsPressureOpacity", {0.6}}, {"textureApplication", {1.0}},
                        {"textureScale", {0.25}}};
    const std::vector<Part> pictures{{"Grain.png", png(64, 64, std::vector<uint8_t>(64 * 64, 90))}};
    // A light hand leaves less, and the grain is bigger.
    const Recipe r = read(values, pictures);
    CHECK(r.pressure_flow == 0.6f);
    CHECK(r.pressure_opacity == 0.6f);
    CHECK(tile(r, 50) == doctest::Approx(32));
    // In all files that Procreate wrote itself there is a color.
    Values own = values;
    own.push_back({"color", {std::string(16, 'x')}});
    CHECK(read(own, pictures).pressure_flow == 0.6f);
    CHECK(read(own, pictures).pressure_opacity == 0);
    CHECK(tile(read(own, pictures), 50) == doctest::Approx(16 / 1.414));
}

TEST_CASE("the newest name of a blend mode counts") {
    CHECK(read({{"blendMode", {2.0}}}).tone == paint::Tone::Screen);
    CHECK(read({{"blendMode", {2.0}}, {"extendedBlend", {8.0}}}).tone == paint::Tone::LinearBurn);
    CHECK(read({{"blendMode", {2.0}}, {"extendedBlend", {8.0}}, {"extendedBlend2", {34.0}}}).tone == paint::Tone::Darken);
    CHECK(read({{"burntEdgesAmount", {0.5}}}).burnt_tone == paint::Tone::Multiply);
    CHECK(read({{"burntEdgesAmount", {0.5}}, {"burntEdgesBlendMode", {11.0}}}).burnt_tone == paint::Tone::Overlay);
    CHECK(lost({{"name", {"Ghost"}}, {"extendedBlend2", {18.0}}}) == Lines{"Painting behind what is there was left out"});
    CHECK(lost({{"name", {"New"}}, {"extendedBlend2", {77.0}}}) == Lines{"A blend mode that is not known here was left out"});
}

TEST_CASE("the taper for the pen counts before the one for a finger") {
    // A stroke of 500 px, of which half gets thin, with a brush of 100 px. Most of its width is there after 0.7 of that.
    const Values size{{"maxSize", {100 / 256.0}}, {"paintSize", {1.0}}, {"taperEndLength", {0.5}}, {"taperSize", {1.0}}};
    const Recipe finger = read(size);
    CHECK(finger.taper_start == 0);
    CHECK(finger.taper_end == doctest::Approx(1.75));
    CHECK(finger.taper_size == 1);
    Values both = size;
    both.insert(both.end(), {{"pencilTaperStartLength", {0.25}}, {"pencilTaperSize", {0.5}}, {"pencilTaperShape", {1.0}}});
    const Recipe pen = read(both);
    CHECK(pen.taper_start == doctest::Approx(0.875));
    CHECK(pen.taper_end == 0);
    CHECK(pen.taper_size == 0.5f);
    CHECK(pen.taper_tip == 1);
    // Long ends that get neither thinner nor clearer are none.
    CHECK(read({{"pencilTaperStartLength", {0.5}}, {"pencilTaperSize", {0.0}}}).taper_start == 0);
}

TEST_CASE("the curve of a setting works on what the curve of the brush makes of the pressure") {
    const Plist low = curve({"{0.000000, 0.000000}", "{0.500000, 0.250000}", "{1.000000, 1.000000}"});
    const Plist high = curve({"{1, 1}", "{0.25, 0.75}", "{0, 0}"});  // in any order
    const Values values{{"dynamicsPressureSize", {1.0}}, {"dynamicsPressureOverall", low}, {"dynamicsPressureSizeCurve", high}};
    CHECK(read({values[0], values[1]}).pressure.at(0.5f) == doctest::Approx(0.25));
    CHECK(read({values[0], values[2]}).pressure.at(0.25f) == doctest::Approx(0.75));
    CHECK(read(values).pressure.at(0.5f) == doctest::Approx(0.75).epsilon(0.05));
    CHECK(read({values[2]}).pressure.is_straight());  // the size does not go by the pressure at all
    CHECK(read({{"dynamicsPressureOverall", curve({})}}).pressure.is_straight());
    CHECK(read({{"dynamicsPressureOverall", curve({"nonsense", "{0.5}", "{nan, 1}", ""})}}).pressure.is_straight());
    // With more knots than ours can have, its ends stay where they are.
    Lines many;
    for (int i = 0; i <= 40; i++) many.push_back("{" + std::to_string(i / 40.0) + ", " + std::to_string(1 - i / 40.0) + "}");
    const paint::Bend falls = read({{"dynamicsPressureOverall", curve(many)}}).pressure;
    for (float x : {0.0f, 0.3f, 0.5f, 1.0f}) CHECK(falls.at(x) == doctest::Approx(1 - x).epsilon(0.02));
}

TEST_CASE("a brush of Procreate that goes by the pressure feels a mouse as well") {
    auto felt = [](const Bytes& file) { return open_brushes(file, "Ink").brushes.at(0).recipe.mouse_pressure; };
    CHECK(felt(brush({{"dynamicsPressureSize", {0.5}}})) == 1);
    CHECK(felt(brush({{"dynamicsPressureOpacity", {0.5}}})) == 1);
    CHECK(felt(brush({{"dynamicsTiltSize", {0.5}}, {"dynamicsSpeedSize", {0.5}}})) == 0);
    std::vector<Part> two = parts("", {});
    two.push_back(parts("Sub01/", {{"dynamicsPressureSize", {0.5}}})[0]);
    CHECK(felt(zip(two)) == 1);
}

TEST_CASE("flat tips stand as in Procreate, and pressure and tilt flatten them alike") {
    const Recipe nib = read({{"shapeRoundness", {0.3}}, {"shapeAngle", {-1.5707963}}});
    CHECK(nib.roundness == 0.3f);
    CHECK(nib.angle == doctest::Approx(90));
    CHECK(read({{"shapeAngle", {-4.712389}}}).angle == doctest::Approx(-90));
    CHECK(read({{"dynamicsPressureShapeRoundnessMinimum", {0.4}}}).pressure_roundness == doctest::Approx(0.6));  // flat under a light hand
    CHECK(read({{"dynamicsPressureShapeRoundness", {0.4}}}).pressure_roundness == doctest::Approx(-0.6));        // and under a heavy one
    CHECK(read({{"dynamicsTiltShapeRoundness", {0.4}}}).tilt_roundness == doctest::Approx(0.6));                 // flat if the pen is tilted
    CHECK(read({{"shapeAzimuth", {true}}}).turned_by == paint::Turner::Lean);
    CHECK(lost({{"name", {"Nib"}}, {"shapeAzimuth", {true}}, {"shapeRoll", {true}}}) == Lines{"What the twist of the pen does was left out"});
}

TEST_CASE("the tilt counts from the angle that the brush says") {
    // 90° is a pen that stands upright. At the angle itself, half of it counts.
    auto half = [](Values values) { return 90 - (read(std::move(values)).tilt_from + 15); };
    CHECK(half({{"dynamicsTiltSize", {1.0}}, {"dynamicsTiltAngle", {0.5}}}) == doctest::Approx(45));
    CHECK(half({{"dynamicsTiltSize", {1.0}}, {"dynamicsTiltAngle", {0.1}}, {"sizeTiltAngle", {0.6}}}) == doctest::Approx(54));
    CHECK(half({{"dynamicsTiltSize", {1.0}}, {"dynamicsTiltAngle", {0.5}}, {"sizeTiltAngle", {0.1}}}) == doctest::Approx(45));
}

TEST_CASE("a second brush comes along, with its own tip and at its own size") {
    const Values one{{"name", {"Rough edge"}}, {"maxSize", {0.5}}, {"dualBlendMode", {20.0}}};
    const Values two{{"name", {"Grit"}}, {"maxSize", {1.5}}, {"plotSpacing", {0.6}}, {"plotSpacingVersion", {1.0}}};
    std::vector<Part> all = parts("", one, {{"Shape.png", png(2, 2, {1, 2, 3, 4})}});
    for (Part& p : parts("Sub01/", two, {TIP})) all.push_back(std::move(p));
    const Box box = opened(zip(all));
    REQUIRE(names_in(box) == Lines{"Rough edge"});
    CHECK(box.left_out.empty());
    const Recipe& r = box.brushes[0].recipe;
    REQUIRE(r.second);
    CHECK(r.tip->pixels()[0] == 1);
    CHECK(r.second->tip->pixels()[0] == 255);
    CHECK(r.second->spacing > 0.8f);
    CHECK(r.second_size == doctest::Approx(3));
    CHECK(r.second_cut == paint::Cut::HardMix);
    // Two brushes that lie on each other like layers cannot do so here where only the second one paints.
    all[0].data = settings({{"name", {"Rough edge"}}});
    const Box normal = opened(zip(all));
    CHECK(normal.brushes[0].recipe.second_cut == paint::Cut::Screen);
    CHECK(normal.left_out == Lines{"Its second brush only shows where the first one paints"});
}

TEST_CASE("how a brush was when it was last reset does not count") {
    std::vector<Part> all = parts("Reset/", {{"name", {"Old"}}}, {TIP});
    for (Part& p : parts("", {{"name", {"New"}}})) all.push_back(std::move(p));
    for (Part& p : parts("Reset/Sub01/", {{"name", {"Older"}}})) all.push_back(std::move(p));
    const Box box = opened(zip(all));
    CHECK(names_in(box) == Lines{"New"});
    CHECK(!box.brushes[0].recipe.tip);
    CHECK(!box.brushes[0].recipe.second);
}

TEST_CASE("a set comes with its name and in its order, and tells which of its brushes cannot be read") {
    std::vector<Part> all;
    for (const char* name : {"A", "B", "C", "D", "E"})
        for (Part& p : parts(std::string(name) + "-1234/", {{"name", {std::string("Ink ") + name}}}, {TIP})) all.push_back(std::move(p));
    all[3].data = {1, 2, 3};                         // the tip of B
    all[6].data.resize(all[6].data.size() / 2);      // the settings of D
    const Plist::List order{{"D-1234"}, {"C-1234"}, {"nowhere"}, {"B-1234"}, {"A-1234"}, {"C-1234"}};
    all.push_back({"brushset.plist", samples::written({Values{{"name", {"My inks"}}, {"brushes", {order}}}})});
    const Bytes file = zip(all);
    CHECK(is_procreate(file));
    const Box box = opened(file);
    CHECK(box.name == "My inks");
    CHECK(names_in(box) == Lines{"Ink C", "Ink A", "Ink E"});  // one that the list does not know comes last
    REQUIRE(box.left_out.size() == 2);
    CHECK(box.left_out[0] == "The whole brush: it is damaged (“Brush 1”)");
    CHECK(box.left_out[1] == "The whole brush: the image format is not supported (“Ink B”)");
}

TEST_CASE("the list of a set may be in XML, and the brushes come without it too") {
    std::vector<Part> all;
    for (const char* name : {"A", "B"})
        for (Part& p : parts(std::string("Set/") + name + "/", {{"name", {name}}})) all.push_back(std::move(p));
    const std::string xml = "<?xml version=\"1.0\"?><plist version=\"1.0\"><dict><key>brushes</key>"
                            "<array><string>B</string><string>A</string></array>"
                            "<key>name</key><string>Ink &amp; Wash</string></dict></plist>";
    all.push_back({"Set/brushset.plist", {xml.begin(), xml.end()}});
    Box box = opened(zip(all));
    CHECK(box.name == "Ink & Wash");
    CHECK(names_in(box) == Lines{"B", "A"});
    CHECK(box.left_out.empty());
    all.back().data.resize(100);
    box = opened(zip(all));
    CHECK(box.name == "My file");
    CHECK(names_in(box) == Lines{"A", "B"});
    CHECK(box.left_out == Lines{"The name of the set and the order of its brushes could not be read"});
}

TEST_CASE("a set may be a file full of brush files, and what macOS puts into it is passed over") {
    Bytes cut = brush({{"name", {"Cut"}}});
    cut.resize(cut.size() / 2);
    const Bytes set = zip({{"Pack/Two.brush", brush({{"name", {"Second"}}})},
                           {"Pack/One.brush", brush({})},
                           {"__MACOSX/Pack/._One.brush", {0, 5, 22, 7}},
                           {"Pack/._Two.brush", {0, 5, 22, 7}},
                           {"__MACOSX/Pack/Brush.archive", {1, 2, 3}},
                           {"Pack/.DS_Store", {1, 2, 3}},
                           {"Pack/Cut.brush", cut},
                           {"Pack/Empty.brush", zip({})}});
    CHECK(is_procreate(set));
    const Box box = opened(set);
    CHECK(box.name == "My file");
    CHECK(names_in(box) == Lines{"Second", "One"});  // one without a name of its own is called like its file
    CHECK(box.left_out == Lines{"Cut.brush could not be read: it is damaged", "Empty.brush could not be read: there is no brush in it"});
    // Files in files, but not without end.
    Bytes deep = brush({{"name", {"Deep"}}});
    CHECK(names_in(opened(zip({{"a.brushset", zip({{"b.brush", deep}})}}))) == Lines{"Deep"});
    for (int i = 0; i < 10; i++) deep = zip({{"x.brush", deep}});
    CHECK(fault([&] { opened(deep); }) == "it is nested too deeply");
}

TEST_CASE("the first 512 brushes of a file are read, and it is told if there are more") {
    // Broken ones count too.
    std::vector<Part> all{{"A/Brush.archive", {1, 2, 3}}};
    for (int i = 1; i < 512; i++) all.push_back(parts("B" + std::to_string(i) + "/", {})[0]);
    CHECK(opened(zip(all)).brushes.size() == 511);
    CHECK(opened(zip(all)).left_out.size() == 1);
    all.push_back(parts("C/", {})[0]);
    all.push_back({"D.brush", brush({})});
    const Box box = opened(zip(all));
    CHECK(box.brushes.size() == 511);
    CHECK(box.left_out == Lines{"Only the first 512 brushes were read", "The whole brush: it is damaged (“Brush 1”)"});
}

TEST_CASE("brushes of a set that have the same grain share one picture") {
    std::vector<Part> all;
    for (const char* name : {"A", "B"})
        for (Part& p : parts(std::string(name) + "/", {{"name", {name}}}, {GRAIN})) all.push_back(std::move(p));
    const Box box = opened(zip(all));
    CHECK(box.brushes[0].recipe.grain.get() == box.brushes[1].recipe.grain.get());
}

TEST_CASE("the pictures of a file get 512 MB, and the brushes that would need more are left out and told in one line") {
    Bytes grain = encode_gray_png(2048, 2048, Bytes(2048 * 2048, 200));
    std::vector<Part> all;
    for (int i = 100; i < 231; i++) {
        const std::string name = std::to_string(i);
        grain.push_back(0);  // behind the end of the picture, so that it is another file
        std::vector<Part> pictures;
        if (i < 230) pictures.push_back({"Grain.png", grain});
        for (Part& p : parts(name + "/", {{"name", {name}}}, pictures)) all.push_back(std::move(p));
    }
    const Box box = opened(zip(all));
    CHECK(box.brushes.size() == 129);
    CHECK(box.brushes.back().recipe.name == "230");
    CHECK(box.left_out == Lines{"The whole brush: its pictures need too much memory (“228”, “229”)"});
}

TEST_CASE("what a brush loses is told in words, each thing once") {
    const Plist straight = curve({"{0, 0}", "{1, 1}"});
    const Values values{{"name", {"Pencil"}}, {"metallicAmount", {0.5}}, {"blendGammaCorrect", {true}}, {"dynamicsTiltGradation", {0.2}},
                        {"shapeCount", {0.5}}, {"dynamicsPressureStampCountCurve", straight}, {"shapeScatter", {0.5}},
                        {"dynamicsPressureShapeScatterCurve", straight}, {"dynamicsPressureCharge", straight}, {"dynamicsRollSize", {0.3}},
                        {"dynamicsRollOpacity", {0.3}}, {"dynamicsPressureSize", {0.5}}, {"dynamicsPressureOpacity", {0.5}},
                        {"dynamicsPressureOpacityCurve", curve({"{0, 0}", "{0.5, 0.2}", "{1, 1}"})}};
    CHECK(lost(values, {TIP, {"Metallic.png", GRAIN.data}}) ==
          Lines{"The softer edge of a tilted pen was left out", "What the twist of the pen does was left out",
                "Pressure does not change “Angle jitter”, “Count”", "Its curves for the pressure were made into one",
                "Blending by luminance was left out", "3D materials were left out"});
}

TEST_CASE("what several brushes of a set lack is told once, with the names of the first ones") {
    std::vector<Part> all;
    for (const char* name : {"A", "B", "C", "D", "E"})
        for (Part& p : parts(std::string(name) + "/", {{"name", {std::string("Wash ") + name}}, {"dynamicsMix", {0.4}}, {"blendGammaCorrect", {name[0] == 'C'}}}))
            all.push_back(std::move(p));
    CHECK(opened(zip(all)).left_out == Lines{"It does not mix with the paint on the canvas (“Wash A”, “Wash B”, “Wash C” and 2 more)",
                                             "Blending by luminance was left out (“Wash C”)"});
}

TEST_CASE("what does nothing in Procreate either is not told") {
    const Plist straight = curve({"{0, 0}", "{1, 1}"});
    CHECK(lost({{"dynamicsMixSoftening", {0.5}}, {"dynamicsWetAccumulation", {0.9}}, {"hoverPressure", {0.3}}, {"roughnessAmount", {0.5}},
                {"taperVersion", {0.0}}, {"textureScale", {3.0}}, {"dynamicsPressureAttackCurve", straight},
                {"dynamicsPressureGrainScaleCurve", straight}, {"dynamicsPressurePlotJitterCurve", straight},
                {"dynamicsPressureStampCountCurve", straight}, {"wetEdgesAmount", {0.0004}}}).empty());
}

TEST_CASE("names of folders and brushes may be odd") {
    const Lines folders{"../../etc/", "/", "a//b/", "C:\\Brushes/", "\xff\xfe/", std::string(300, 'x') + "/"};
    for (const std::string& folder : folders) {
        const Box box = opened(zip(parts(folder, {{"name", {"Ink"}}}, {TIP})));
        CHECK(names_in(box) == Lines{"Ink"});
        CHECK(box.brushes[0].recipe.tip);
    }
    CHECK(read({{"name", {" Two\nlines\t"}}}).name == "Two lines");
    CHECK(read({{"name", {"線の\U0001f58c"}}}).name == "線の\U0001f58c");
    std::string umlauts;
    for (int i = 0; i < 5000; i++) umlauts += "ä";
    const std::string shorter = read({{"name", {umlauts}}}).name;
    CHECK(shorter.size() < 1000);
    CHECK(umlauts.starts_with(shorter));
    CHECK(shorter.size() % 2 == 0);
}

TEST_CASE("only files with brushes of Procreate in them are taken for such") {
    CHECK(!is_procreate({}));
    CHECK(!is_procreate(TIP.data));
    CHECK(!is_procreate(zip({{"brushes.json", {'{', '}'}}, {"pictures/0.png", TIP.data}})));
    CHECK(!is_procreate(zip({{"__MACOSX/._Brush.archive", {1}}})));
    CHECK(fault([] { opened(TIP.data); }) == "it is damaged");
    CHECK(fault([] { opened(zip({{"notes.txt", {'x'}}})); }) == "there is no brush in it");
    const Bytes other = samples::written({Values{{"$objects", {Plist::List{{"$null"}}}}}});
    CHECK(fault([&] { opened(zip({{"Brush.archive", other}})); }) == "there is no brush in it");
}

TEST_CASE("a picture that says it is bigger than any brush needs is refused before room is taken for it") {
    Bytes liar = png(4, 4, std::vector<uint8_t>(16, 255));
    for (size_t at : {18, 22}) liar[at] = 0xea, liar[at + 1] = 0x60;  // 60000 by 60000 pixels
    CHECK(!fault([&] { opened(brush({}, {{"Shape.png", liar}})); }).empty());
    CHECK(!fault([&] { opened(brush({}, {{"Grain.png", liar}})); }).empty());
}

TEST_CASE("numbers beyond all reason are kept within the limits") {
    const double endless = std::numeric_limits<double>::infinity();
    const double all[] = {std::numeric_limits<double>::quiet_NaN(), endless, -endless, 1e300, -1e300, 1e-300, -1, 0, 0.5, 1, 3, 99};
    std::mt19937 random(7);
    for (int i = 0; i < 300; i++) {
        Values values;
        for (const char* key : {"plotSpacing", "plotSpacingVersion", "plotJitter", "plotSpacingJitter", "plotSpacingSpeed", "minSize", "maxSize",
                                "paintSize", "minOpacity", "maxOpacity", "paintOpacity", "dynamicsGlazedFlow", "pencilTaperStartLength",
                                "pencilTaperSize", "pencilTaperShape", "taperEndLength", "taperSize", "shapeOrientation", "shapeCount",
                                "shapeAngle", "shapeScatter", "shapeRoundness", "grainOrientation", "textureScale", "textureApplication",
                                "textureZoom", "grainDepth", "grainDepthMinimum", "grainBlendMode", "dynamicsMix", "dynamicsRenderType",
                                "dynamicsLoad", "dynamicsPressureMix", "dynamicsMixSoftening", "alphaThreshold", "alphaThresholdAmount",
                                "extendedBlend2", "burntEdgesBlendMode", "burntEdgesAmount", "dynamicsPressureBleed",
                                "dynamicsPressureShapeRoundnessMinimum", "dynamicsTiltSize", "dynamicsTiltAngle"})
            values.push_back({key, {all[random() % std::size(all)]}});
        const Recipe r = read(values, {TIP, GRAIN});
        for (const paint::Setting& s : paint::settings())
            CHECK_MESSAGE((s.get(r) >= s.least && s.get(r) <= s.most), s.key << " is " << s.get(r));
        CHECK(r.size >= r.least_size);
        CHECK(r.size <= r.most_size);
    }
}

TEST_CASE("a brush that was cut off or changed is read or refused, and nothing worse") {
    const Values values{{"name", {"Dry ink"}}, {"dynamicsPressureSize", {0.5}}, {"dynamicsPressureSizeCurve", curve({"{0, 0}", "{1, 1}"})}};
    const Bytes inner = settings(values), whole = brush(values, {TIP, GRAIN});
    for (size_t n = 0; n < whole.size(); n++) CHECK(!fault([&] { opened({whole.data(), n}); }).empty());
    // A ZIP file knows when a part was changed. So the settings and the pictures are changed before they get into one.
    std::mt19937 random(13);
    auto harmed = [&](Bytes data) {
        for (unsigned n = 1 + random() % 3; n > 0; n--) data[random() % data.size()] = uint8_t(random());
        return data;
    };
    size_t fine = 0;
    for (int i = 0; i < 3000; i++) {
        fine += fault([&] { opened(harmed(whole)); }).empty();
        fine += fault([&] { opened(zip({{"Brush.archive", harmed(inner)}, {"Shape.png", harmed(TIP.data)}})); }).empty();
    }
    CHECK(fine > 0);
}
