// A thing that is changed again and again before it is done, with the way back to what it was before each change.
#pragma once

#include <optional>
#include <utility>
#include <vector>

namespace paint {

template <class T> struct Tries {
    T now;
    std::optional<T> held = {};  // what it was when the hand took hold of it
    std::vector<T> back = {}, forth = {};

    // Makes it into another one, which can be taken back. Says whether that is a change.
    bool change(T to) {
        if (to == now) return false;
        back.push_back(std::exchange(now, std::move(to)));
        forth.clear();
        return true;
    }
    // The hand goes on with it. However often it does that before it lets go, it is one change.
    template <class F> void pull(F&& pulled) {
        if (!held) held = now;
        now = pulled(*held);
    }
    void let_go() {
        if (!held) return;
        T to = std::exchange(now, std::move(*held));
        held.reset();
        change(std::move(to));
    }
    // Goes back to what it was before its last change, or forth again. Says whether it did.
    bool turn(bool go_back) {
        auto& from = go_back ? back : forth;
        if (from.empty()) return false;
        T was = std::exchange(now, std::move(from.back()));
        from.pop_back();
        (go_back ? forth : back).push_back(std::move(was));
        return true;
    }
    bool can_redo() const { return !held && !forth.empty(); }
};

}  // namespace paint
