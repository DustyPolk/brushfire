// Property lists: that they say what they hold, and that no broken one does harm.
#include "doctest.h"

#include <cstdio>
#include <random>

#include "plists.hpp"
#include "samples.hpp"

using namespace files;
using samples::fault;
using samples::list_of;
using samples::written;

namespace {

// All of it as text, so that two of them can be compared.
std::string said(const Plist& p) {
    if (const bool* b = p.as<bool>()) return *b ? "yes" : "no";
    if (const double* d = p.as<double>()) {
        char text[32];
        std::snprintf(text, sizeof text, "%.12g", *d);
        return text;
    }
    if (const std::string* s = p.as<std::string>()) return "“" + *s + "”";
    if (const Plist::Link* l = p.as<Plist::Link>()) return "-> " + std::to_string(l->to);
    std::string out;
    if (const Plist::List* list = p.as<Plist::List>()) {
        for (const Plist& one : *list) out += (out.empty() ? "" : ", ") + said(one);
        return "[" + out + "]";
    }
    if (const Plist::Object* all = p.as<Plist::Object>()) {
        for (const auto& [name, one] : *all) out += (out.empty() ? "" : ", ") + name + ": " + said(one);
        return "{" + out + "}";
    }
    return "nothing";
}
Bytes bytes(const std::string& s) { return {s.begin(), s.end()}; }
std::string said_by(const Bytes& data) { return said(parse_plist(data)); }
std::string said_by(const std::string& xml) { return said_by(bytes(xml)); }

const std::string XML_HEAD = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                             "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                             "<plist version=\"1.0\">\n";

}  // namespace

TEST_CASE("a property list says what was written into it") {
    const Plist::List numbers{{0.0}, {-3.0}, {0.25}, {1e300}};
    const Plist::List twenty(20, Plist{1.0});
    const Plist all{Plist::Object{{"name", {"Dry ink"}}, {"on", {true}}, {"off", {false}}, {"none", {}}, {"numbers", {numbers}},
                                  {"twenty", {twenty}}, {"link", {Plist::Link{70000}}}, {"inner", {Plist::Object{{"empty", {Plist::List{}}}}}}}};
    CHECK(said_by(written(all)) == said(all));
    const Plist back = parse_plist(written(all));
    REQUIRE(back.at("inner"));
    CHECK(back.at("inner")->at("empty"));
    CHECK(!back.at("Name"));
    CHECK(!back.at("numbers")->at("name"));
}

TEST_CASE("numbers are read in all their sizes") {
    CHECK(said_by(list_of({{0x10, 200}})) == "200");
    CHECK(said_by(list_of({{0x11, 0xff, 0xfe}})) == "65534");
    CHECK(said_by(list_of({{0x12, 0xff, 0xff, 0xff, 0xff}})) == "4294967295");
    CHECK(said_by(list_of({{0x13, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xfe}})) == "-2");
    CHECK(said_by(list_of({{0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 7}})) == "7");
    CHECK(said_by(list_of({{0x22, 0x3f, 0x40, 0, 0}})) == "0.75");
    CHECK(said_by(list_of({{0x23, 0xbf, 0xe0, 0, 0, 0, 0, 0, 0}})) == "-0.5");
    CHECK(said_by(list_of({{0x80, 9}})) == "-> 9");
}

TEST_CASE("texts come in all letters") {
    CHECK(said_by(list_of({{0x53, 'I', 'n', 'k'}})) == "“Ink”");
    CHECK(said_by(list_of({{0x74, 'W', 0xc3, 0xa4, 'h'}})) == "“Wäh”");
    // Two bytes for each letter, and four for those beyond the first 65536.
    CHECK(said_by(list_of({{0x64, 0, 0xe4, 0x7d, 0xda, 0xd8, 0x3d, 0xde, 0x00}})) == "“ä線\U0001f600”");
    // Half a letter, and bytes that are none.
    CHECK(said_by(list_of({{0x62, 0xd8, 0x3d, 0, 'x'}})) == "“\ufffdx”");
    CHECK(said_by(list_of({{0x52, 'a', 0xff}})) == "“a\ufffd”");
}

TEST_CASE("a property list in XML says the same as a binary one") {
    const std::string xml = XML_HEAD +
                            "<!-- a set of brushes -->\n<dict>\n\t<key>name</key>\n\t<string>Ink &amp; W&#xe4;sh &lt;3</string>\n"
                            "\t<key>brushes</key>\n"
                            "\t<array>\n\t\t<string>8F1C</string>\n\t\t<string></string>\n\t\t<string/>\n\t</array>\n"
                            "\t<key>numbers</key><array><integer>-7</integer><real>0.25</real></array>\n"
                            "\t<key>on</key><true/><key>off</key><false/><key>none</key><array/><key>day</key><date>2020-01-01T00:00:00Z</date>\n"
                            "\t<key>inner</key><dict/>\n</dict>\n</plist>\n";
    CHECK(said_by(xml) == "{name: “Ink & Wäsh <3”, brushes: [“8F1C”, “”, “”], numbers: [-7, 0.25], on: yes, off: no, none: [], day: nothing, "
                          "inner: {}}");
    CHECK(said_by("\xef\xbb\xbf" + xml) == said_by(xml));
}

TEST_CASE("an object of an archive is found by its class, and its keys lead to what they are linked to") {
    const Plist::List table{{"$null"},
                            {Plist::Object{{"$class", {Plist::Link{3}}}}},
                            {Plist::Object{{"$class", {Plist::Link{4}}}, {"size", {0.5}}, {"name", {Plist::Link{5}}}, {"note", {Plist::Link{6}}},
                                           {"maker", {Plist::Link{0}}}, {"place", {Plist::Link{8}}}, {"points", {Plist::Link{7}}},
                                           {"lost", {Plist::Link{99}}}}},
                            {Plist::Object{{"$classname", {"Other"}}}},
                            {Plist::Object{{"$classname", {"Brush"}}}},
                            {"Dry ink"},
                            {Plist::Object{{"NS.string", {"Wet"}}}},
                            {Plist::Object{{"NS.objects", {Plist::List{{Plist::Link{5}}, {Plist::Link{6}}}}}}},
                            {"$null"}};
    const Archive a(written({Plist::Object{{"$version", {100000.0}}, {"$objects", {table}}}}));
    CHECK(!a.find("Pencil"));
    const Plist* brush = a.find("Brush");
    REQUIRE(brush);
    auto said_at = [&](const char* key) { const Plist* p = a.at(*brush, key); return p ? said(*p) : "nullptr"; };
    CHECK(said_at("size") == "0.5");
    CHECK(said_at("name") == "“Dry ink”");
    CHECK(said_at("note") == "“Wet”");
    CHECK(said_at("maker") == "nullptr");
    CHECK(said_at("place") == "nullptr");  // some programs write more than one of these
    CHECK(said_at("lost") == "nullptr");
    CHECK(said_at("nowhere") == "nullptr");
    const auto* points = a.at(*brush, "points")->as<Plist::List>();
    REQUIRE(points);
    REQUIRE(points->size() == 2);
    CHECK(said(*a.behind(&(*points)[1])) == "“Wet”");
}

TEST_CASE("a property list without a table of objects is no archive") {
    CHECK(fault([] { Archive(written({Plist::Object{{"name", {"Inks"}}}})); }) == "it is damaged");
    CHECK(fault([] { Archive(written({"$objects"})); }) == "it is damaged");
}

TEST_CASE("objects that hold themselves or each other are refused") {
    CHECK(fault([] { parse_plist(list_of({{0xa1, 0, 0, 0, 0}})); }) == "it is nested too deeply");
    CHECK(fault([] { parse_plist(list_of({{0xa1, 0, 0, 0, 1}, {0xd1, 0, 0, 0, 2, 0, 0, 0, 0}, {0x51, 'x'}})); }) == "it is nested too deeply");
}

TEST_CASE("a small file that stands for a huge one is refused") {
    // Thirty lists, each of which holds the next one ten times.
    std::vector<Bytes> lists;
    for (uint8_t i = 1; i <= 30; i++) {
        lists.push_back({0xaa});
        for (int k = 0; k < 10; k++) samples::put_high_first(lists.back(), i, 4);
    }
    lists.push_back({0x09});
    CHECK(fault([&] { parse_plist(list_of(lists)); }) == "it is too big");
    // One long text, a thousand times.
    std::vector<Bytes> texts{{0xaf, 0x11, 1000 >> 8, 1000 & 255}, {0x5f, 0x12, 0, 1, 0, 0}};
    for (int k = 0; k < 1000; k++) samples::put_high_first(texts[0], 1, 4);
    texts[1].resize(texts[1].size() + 65536, 'x');
    CHECK(fault([&] { parse_plist(list_of(texts)); }) == "it is too big");
}

TEST_CASE("places and counts beyond the end of a file are refused") {
    const std::string damaged = "it is damaged";
    CHECK(fault([] { parse_plist(list_of({})); }) == damaged);
    CHECK(fault([] { parse_plist(list_of({{0xa1, 0, 0, 0, 1}})); }) == damaged);                                // there is no object 1
    CHECK(fault([] { parse_plist(list_of({{0x5f, 0x13, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}})); }) == damaged);  // a text without end
    CHECK(fault([] { parse_plist(list_of({{0xaf, 0x13, 0x7f, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}})); }) == damaged);  // and a list
    CHECK(fault([] { parse_plist(list_of({{0x6f, 0x13, 0x80, 0, 0, 0, 0, 0, 0, 1}})); }) == damaged);
    CHECK(fault([] { parse_plist(list_of({{0xd1, 0, 0, 0, 1, 0, 0, 0, 1}, {0x09}})); }) == damaged);             // a name that is no text
    CHECK(fault([] { parse_plist(list_of({{0x90}})); }) == damaged);
    CHECK(fault([] { parse_plist(list_of({{0x1f}})); }) == damaged);
    const Bytes good = written({Plist::List{{1.0}, {"x"}}});
    for (size_t back : {26, 25, 24, 17, 16, 9, 8, 1})  // what the end says about sizes, counts and places
        for (uint8_t v : {0x00, 0x7f, 0xff}) {
            Bytes bad = good;
            bad[bad.size() - back] = v;
            if (bad != good) CHECK(fault([&] { said(parse_plist(bad)); }) != "");
        }
}

TEST_CASE("XML that is cut off, closes the wrong tag or brings entities of its own is refused") {
    auto why = [](const std::string& inside) { return fault([&] { parse_plist(bytes(XML_HEAD + inside + "</plist>")); }); };
    CHECK(why("<string>x</string>") == "");
    for (const char* bad : {"", "<string>x", "<string>x</array>", "<array><string>x</string>", "<dict><string>x</string></dict>",
                            "<dict><key>x</key></dict>", "<string>&what;</string>", "<string>&amp</string>", "<string>&#zz;</string>",
                            "<integer>x</integer>", "<real></real>", "<thing/>", "x"})
        CHECK_MESSAGE(why(bad) == "it is damaged", bad);
    std::string deep;
    for (int i = 0; i < 100'000; i++) deep += "<array>";
    CHECK(why(deep) == "it is nested too deeply");
    const std::string own = "<?xml version=\"1.0\"?><!DOCTYPE plist [<!ENTITY a \"aaaaaaaaaa\">]><plist><string>&a;</string></plist>";
    CHECK(fault([&] { parse_plist(bytes(own)); }) == "it is damaged");
    CHECK(fault([] { parse_plist({}); }) == "it is damaged");
}

TEST_CASE("whatever is changed in a property list, it is read or refused") {
    const Bytes binary = written({Plist::Object{{"name", {"Dry ink"}}, {"list", {Plist::List{{1.0}, {0.5}, {true}, {Plist::Link{3}}}}},
                                                {"inner", {Plist::Object{{"a", {"ä"}}, {"b", {}}}}}}});
    const Bytes xml = bytes(XML_HEAD + "<dict><key>name</key><string>A &amp; B</string><key>list</key><array><real>1.5</real><true/></array>"
                                       "</dict></plist>");
    std::mt19937 random(11);
    size_t fine = 0;
    auto try_it = [&](const Bytes& data) { fine += fault([&] { said(parse_plist(data)); }).empty(); };
    for (const Bytes& whole : {binary, xml}) {
        for (size_t n = 0; n < whole.size(); n++) try_it({whole.begin(), whole.begin() + long(n)});
        for (int i = 0; i < 20000; i++) {
            Bytes bad = whole;
            for (unsigned k = 1 + random() % 4; k > 0; k--) bad[random() % bad.size()] = uint8_t(random());
            try_it(bad);
        }
    }
    CHECK(fine > 100);  // the changes are small enough that some of them do no harm
}
