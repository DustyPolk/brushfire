// Reading and writing whole files.
#pragma once

#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace files {

using Bytes = std::vector<uint8_t>;

// Why a file cannot be used, the way it reads after "Could not open NAME: ".
struct BadFile : std::runtime_error {
    using std::runtime_error::runtime_error;
};
// The same with the system's own words for an error number.
[[noreturn]] void fail_with(int error);

Bytes read_file(const std::string& path);

// What the name of a file begins with until all of it is written. The number of the process and one more come after it, and
// the dot keeps it out of lists of drawings.
inline const std::string UNDONE = ".brushfire-";

// All of these put the new file in place of the old one in one step, or leave the old one as it is.
// `write_file` keeps the rights of the old file and follows a link to it. `durable` also waits for the disk.
void write_file(const std::string& path, std::span<const uint8_t> data, bool durable);
// A file that nobody else can read, in a folder that is made if there is none. It waits for the disk.
void write_private(const std::string& path, std::span<const uint8_t> data);

uint64_t memory();  // how many bytes this computer has in all

// Absolute and with links followed, or the path as it is if there is no such file.
std::string real_path(const std::string& path);

}  // namespace files
