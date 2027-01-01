// Text with values in it: that all of JSON is read, that nothing else is, and that what is written comes back.
#include <cfloat>
#include <clocale>
#include <cstring>
#include <random>

#include "doctest.h"
#include "files/json.hpp"
#include "samples.hpp"

using namespace files;
using samples::fault;

namespace {

double number(const Json& j) { return j.as<double>() ? *j.as<double>() : -12345; }
std::string word(const Json& j) { return j.as<std::string>() ? *j.as<std::string>() : "not a string"; }

}  // namespace

TEST_CASE("all kinds of values are read") {
    const Json j = parse_json(" {\"a\": [1, -2.5e2, true, false, null, {}], \"b\": \"x\"}\n");
    const auto& a = *j.at("a")->as<Json::List>();
    REQUIRE(a.size() == 6);
    CHECK(number(a[0]) == 1);
    CHECK(number(a[1]) == -250);
    CHECK(*a[2].as<bool>());
    CHECK(!*a[3].as<bool>());
    CHECK(a[4].as<std::nullptr_t>());
    CHECK(a[5].as<Json::Object>()->empty());
    CHECK(word(*j.at("b")) == "x");
    CHECK(!j.at("c"));
    CHECK(!a[0].at("a"));
}

TEST_CASE("escapes and letters of all lengths are read") {
    CHECK(word(parse_json(R"("\"\\\/\b\f\n\r\t\u0041\u00e4\u20ac\ud83d\ude00")")) == "\"\\/\b\f\n\r\tAä€😀");
    CHECK(word(parse_json("\"Weiß, 線 😀\"")) == "Weiß, 線 😀");
    CHECK(word(parse_json(R"("a\u0000b")")) == std::string("a\0b", 3));
}

TEST_CASE("of a name that is there twice, the last one counts") { CHECK(number(*parse_json(R"({"a": 1, "a": 2})").at("a")) == 2); }

TEST_CASE("what is not JSON is refused") {
    for (const char* bad : {"",        " ",          "{",          "[1,]",       "{\"a\":1,}", "[1] [2]",   "1 2",         "// no\n1",   "/* no */ 1",
                            "NaN",     "Infinity",   "-Infinity",  "+1",         "01",         "1.",        ".5",          "1e",         "-",
                            "tru",     "'a'",        "{a:1}",      "{\"a\" 1}",  "[1 2]",      "\"a",       "\"\\x\"",     "\"\\u12\"",  "\"\\u12g4\"",
                            "\"\t\"",  "\"\n\"",     "\"\\ud800\"", "\"\\udc00\"", "\"\\ud800\\u0041\"", "\"\xff\"",  "\"\xc3\"",    "\"\xc0\xaf\"",
                            "\"\xed\xa0\x80\"",      "\"\xf4\x90\x80\x80\"",     "1e999",      "\"\xe2\x82\"", "{} x"}) {
        CAPTURE(bad);
        CHECK_THROWS_AS(parse_json(bad), BadFile);
    }
    CHECK(fault([] { parse_json("[1,\n2,\n]"); }) == "it is damaged at line 3");
}

TEST_CASE("values are read 64 levels deep and no deeper") {
    const auto nested = [](size_t n) { return std::string(n, '[') + std::string(n, ']'); };
    CHECK_NOTHROW(parse_json(nested(64)));
    CHECK(fault([&] { parse_json(nested(65)); }) == "it is nested too deeply");
    CHECK_THROWS_AS(parse_json(std::string(1'000'000, '[')), BadFile);
}

TEST_CASE("a text with so many values that they would fill the memory is refused") {
    std::string many = "[0";
    for (int i = 0; i < 3'000'000; i++) many += ",0";
    CHECK_THROWS_AS(parse_json(many + "]"), BadFile);
}

TEST_CASE("numbers are written as short as they can be, and come back the same") {
    CHECK(write_json({double(0.1f)}) == "0.1\n");
    CHECK(write_json({0.1}) == "0.1\n");
    CHECK(write_json({30.0}) == "30\n");
    CHECK(write_json({double(-0.07f)}) == "-0.07\n");
    CHECK(write_json({1.0 / 3}) == "0.3333333333333333\n");
    std::mt19937_64 random(1);
    for (int i = 0; i < 100'000; i++) {
        const uint64_t bits = random();
        float f;
        double d;
        std::memcpy(&f, &bits, sizeof f);
        std::memcpy(&d, &bits, sizeof d);
        if (std::isfinite(f)) REQUIRE(float(number(parse_json(write_json({double(f)})))) == f);
        if (std::isfinite(d)) REQUIRE(number(parse_json(write_json({d}))) == d);
    }
    for (float f : {FLT_MAX, FLT_MIN, 7.038531e-26f, 1e-45f}) CHECK(float(number(parse_json(write_json({double(f)})))) == f);
}

TEST_CASE("how numbers are written and read has nothing to do with the language of the computer") {
    const char* const set = std::setlocale(LC_ALL, "de_DE.UTF-8");
    CHECK(write_json({2.5}) == "2.5\n");
    CHECK(number(parse_json("2.5")) == 2.5);
    if (set) std::setlocale(LC_ALL, "C");
}

TEST_CASE("what is written is read again") {
    const Json all{Json::Object{{"name", {std::string("a \"b\" \\ \n\r\t\x01 Weiß 😀")}},
                                {"list", {Json::List{{true}, {nullptr}, {Json::Object{{"x", {1.0}}}}, {Json::List{}}}}},
                                {"empty", {Json::Object{}}}}};
    const std::string text = write_json(all);
    CHECK(write_json(parse_json(text)) == text);
    CHECK(word(*parse_json(text).at("name")) == word(*all.at("name")));
}

TEST_CASE("a name that is no UTF-8 is still written as text that can be read") {
    CHECK(word(parse_json(write_json({std::string("Gr\xfcn")}))) == "Gr\xef\xbf\xbdn");
}
