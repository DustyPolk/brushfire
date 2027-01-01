// Brings brushes from files into the library of the app, and puts them into files.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "app/app.hpp"
#include "files/brushes.hpp"

namespace app {

// Whether a file is one with brushes, by its name. A picture is not one, but it can be made into a brush.
bool is_brush_file(std::string_view path);
bool is_picture_file(std::string_view path);

// A file that is read for the library or written from it: what is in it, or why that could not be done, for people.
struct BrushFile {
    std::string path;
    files::Box box;
    std::string fault;
};
// These can take seconds. What goes wrong is kept with the file.
void read(BrushFile& file);
void write(BrushFile& file);

// What came of files that were imported.
struct Imported {
    size_t files = 0, brushes = 0, singles = 0;  // the last ones are brushes that were alone in their file
    std::string name;     // of the set or the brush that came in last
    bool is_set = false;  // and which of them it was
    std::vector<std::string> faults;    // which files did not come in, and why, for people
    std::vector<std::string> left_out;  // and what is missing from those that did
};
// Puts the brushes of these files into the library and shows them there.
Imported import_brushes(App& app, const std::vector<BrushFile>& files);
// The same with what was in one file. `file` is what that is called, without its ending.
void take_in(App& app, const files::Box& box, const std::string& file, Imported& so_far);
// What came in, and nothing if that is nothing.
std::string summary_of(const Imported& i);
// The same with all that went wrong. Nothing if that is more than anybody reads in passing.
std::string in_short(const Imported& i);
// What stands above a list of all that.
std::string title_of(const Imported& i);

// What a file holds of a brush. It has no sliders beside the recipe, only where they stand when the brush is taken for the first time.
paint::Recipe as_it_stands(const paint::Brush& b);
// What goes into a file for the brush or the set that is to be exported. Without a brush if there is no such one.
files::Box box_for(const App& app, const App::Parcel& parcel);
// A name for that file, without its folder.
std::string file_name_for(const files::Box& box);

}  // namespace app
