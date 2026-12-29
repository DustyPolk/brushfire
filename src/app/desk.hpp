// Holds the app, its window and its files together.
#pragma once

#include <string>

#include "app/app.hpp"
#include "app/input.hpp"
#include "app/view.hpp"

namespace app {

// What a file is picked for.
enum class Picking { Open, Save, Export, Ref };

// Reads one of the usual fonts, or the one that the system names. Throws look::BadFont.
look::Font find_font();

class Desk {
public:
    Desk(look::Font font, int w, int h);  // in a new window. Throws NoWindow

    void take(const SDL_Event& e);  // something happened
    // A file was picked, or none if there is no path.
    void picked(Picking picking, const std::string& path);
    void load(const std::string& path);
    void add_ref_file(const std::string& path);

    View view;
    App app;
    Input input;
    bool over = false;  // the app is done

private:
    void save(const std::string& path);
    void export_to(const std::string& path);

    bool cut_off_ = false;  // it ends without having asked about what is not saved
};

}  // namespace app
