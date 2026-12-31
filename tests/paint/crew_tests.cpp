#include "doctest.h"
#include "paint/crew.hpp"

#include <atomic>
#include <thread>
#include <vector>

using namespace paint;

TEST_CASE("work that is shared out is all done, and each part once") {
    for (size_t n : {0u, 1u, 2u, 7u, 1000u}) {
        std::vector<std::atomic<int>> done(n);
        for (int i = 0; i < 50; i++) share_out(n, [&](size_t part) { done[part]++; });
        bool each = true;
        for (const std::atomic<int>& times : done) each = each && times == 50;
        CHECK(each);
    }
}

TEST_CASE("two who share out work at the same time do not get into each other's way") {
    std::vector<std::atomic<int>> here(300), there(300);
    std::thread other([&] {
        for (int i = 0; i < 200; i++) share_out(there.size(), [&](size_t part) { there[part]++; });
    });
    for (int i = 0; i < 200; i++) share_out(here.size(), [&](size_t part) { here[part]++; });
    other.join();
    bool each = true;
    for (size_t i = 0; i < here.size(); i++) each = each && here[i] == 200 && there[i] == 200;
    CHECK(each);
}

TEST_CASE("a part of the work may share out work itself") {
    std::vector<std::atomic<int>> done(400);
    share_out(20, [&](size_t part) { share_out(20, [&](size_t i) { done[20 * part + i]++; }); });
    bool each = true;
    for (const std::atomic<int>& times : done) each = each && times == 1;
    CHECK(each);
}
