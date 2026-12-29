#include "files/disk.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <climits>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <utility>

namespace files {

namespace {

struct Fd {
    int fd;
    explicit Fd(int n) : fd(n) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd() { if (fd >= 0) ::close(fd); }
    bool close() { return ::close(std::exchange(fd, -1)) == 0; }
};

std::string folder_of(const std::string& path) {
    size_t slash = path.rfind('/');
    return slash == std::string::npos ? "." : slash == 0 ? "/" : path.substr(0, slash);
}

// Where a new file has to go so that links to the old one stay links. Also for a link to a file that is not there yet.
std::string behind_links(std::string path) {
    for (int hops = 0; hops < 40; hops++) {
        struct stat s;
        if (::lstat(path.c_str(), &s) != 0 || !S_ISLNK(s.st_mode)) return path;
        char to[PATH_MAX];
        ssize_t n = ::readlink(path.c_str(), to, sizeof to);
        if (n <= 0 || n == ssize_t(sizeof to)) return path;
        std::string target(to, size_t(n));
        path = target[0] == '/' ? target : folder_of(path) + "/" + target;
    }
    fail_with(ELOOP);
}

void write_all(int fd, std::span<const uint8_t> data) {
    while (!data.empty()) {
        ssize_t n = ::write(fd, data.data(), std::min<size_t>(data.size(), 1u << 30));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail_with(errno);
        data = data.subspan(size_t(n));
    }
}

// Writes a new file beside the old one, and renames it. `like` gives its rights if there is an old one.
void replace(const std::string& path, std::span<const uint8_t> data, mode_t mode, const struct stat* like, bool durable) {
    static std::atomic<unsigned> count = 0;
    const std::string folder = folder_of(path);
    const std::string fresh = folder + "/" + UNDONE + std::to_string(::getpid()) + "-" + std::to_string(count++);
    ::unlink(fresh.c_str());  // from a process that had this number before, and crashed
    try {
        Fd f(::open(fresh.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode));
        if (f.fd < 0) fail_with(errno);
        if (like) {
            // Whoever may not give files away keeps them.
            if ((like->st_uid != ::geteuid() || like->st_gid != ::getegid()) && ::fchown(f.fd, like->st_uid, like->st_gid) != 0) {}
            if (::fchmod(f.fd, like->st_mode & 07777) != 0) fail_with(errno);
        }
        write_all(f.fd, data);
        if (durable && ::fsync(f.fd) != 0) fail_with(errno);
        // Folders on other computers may only tell now that they had no room. The old file is still there.
        if (!f.close()) fail_with(errno);
        if (::rename(fresh.c_str(), path.c_str()) != 0) fail_with(errno);
    } catch (...) {
        ::unlink(fresh.c_str());
        throw;
    }
    if (!durable) return;
    // The new name has to get to the disk as well. The file is whole either way.
    Fd d(::open(folder.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC));
    if (d.fd >= 0) ::fsync(d.fd);
}

}  // namespace

void fail_with(int error) { throw BadFile(std::strerror(error)); }

Bytes read_file(const std::string& path) {
    // Pipes would wait here for somebody to write, and devices may never end.
    Fd f(::open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NONBLOCK));
    if (f.fd < 0) fail_with(errno);
    struct stat s;
    if (::fstat(f.fd, &s) != 0) fail_with(errno);
    if (S_ISDIR(s.st_mode)) fail_with(EISDIR);
    if (!S_ISREG(s.st_mode)) throw BadFile("it is not a file");
    if (uint64_t(s.st_size) > memory()) throw BadFile("it is too large");
    Bytes out;
    size_t have = 0;
    // One byte more than there should be, to see the end.
    out.resize(size_t(std::max<off_t>(s.st_size, 0)) + 1);
    for (;;) {
        if (have == out.size()) out.resize(out.size() * 2 + 4096);
        ssize_t n = ::read(f.fd, out.data() + have, out.size() - have);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail_with(errno);
        if (n == 0) break;
        have += size_t(n);
    }
    out.resize(have);
    return out;
}

void write_file(const std::string& path, std::span<const uint8_t> data, bool durable) {
    const std::string at = behind_links(path);
    struct stat old;
    const bool there = ::stat(at.c_str(), &old) == 0;
    if (there && S_ISDIR(old.st_mode)) fail_with(EISDIR);
    replace(at, data, 0644, there && S_ISREG(old.st_mode) ? &old : nullptr, durable);
}

void write_private(const std::string& path, std::span<const uint8_t> data) {
    std::error_code e;
    std::filesystem::create_directories(folder_of(path), e);
    if (e) fail_with(e.value());
    replace(path, data, 0600, nullptr, true);
}

uint64_t memory() { return uint64_t(::sysconf(_SC_PHYS_PAGES)) * uint64_t(::sysconf(_SC_PAGESIZE)); }

std::string real_path(const std::string& path) {
    char* p = ::realpath(path.c_str(), nullptr);
    if (!p) return path;
    std::string out = p;
    std::free(p);
    return out;
}

}  // namespace files
