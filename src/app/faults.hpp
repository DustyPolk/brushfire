// What goes wrong with files and with memory, in words for people.
#pragma once

#include <exception>
#include <new>
#include <stdexcept>
#include <string>

namespace app {

// Does something that may not work out. Tells why it did not, or nothing.
template <class F> std::string fault_of(F f) {
    try {
        f();
        return {};
    } catch (const std::bad_alloc&) {
    } catch (const std::length_error&) {
    } catch (const std::exception& e) {
        return e.what();
    }
    return "there is not enough memory";
}

}  // namespace app
