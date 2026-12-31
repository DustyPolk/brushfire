// A file picker that is open. It is a program of its own, `zenity`, so the window stays alive meanwhile, and the app can end it.
#pragma once

#include <sys/types.h>

#include <string>
#include <vector>

namespace app {

enum class Picking { Open, Save, Export, Ref, ImportBrushes, ExportBrushes, Picture };  // what a file is picked for

class Picker {
public:
    // Starts the program. `error` is why that failed, as the system numbers it, or 0.
    Picker(Picking what, const std::vector<std::string>& words, int& error);
    ~Picker();  // ends it, if it still runs
    Picker(const Picker&) = delete;
    Picker& operator=(const Picker&) = delete;

    bool is_done();         // whether it has answered
    std::string answer();   // the path that was picked, or nothing. If there can be more, each one is on a line of its own
    const Picking picking;

private:
    pid_t child_ = -1;
    int out_ = -1;
    std::string told_;
};

// What to call for a file. `start` is the path that it begins with, if there is one.
std::vector<std::string> picker_words(Picking what, const std::string& start);

}  // namespace app
