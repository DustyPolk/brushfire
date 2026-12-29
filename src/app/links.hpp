// The files that a text from the clipboard leads to: a list of links from a file manager, or plain paths.
#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace app {

std::vector<std::string> paths_in(std::string_view text);

}  // namespace app
