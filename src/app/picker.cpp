#include "app/picker.hpp"

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>

#include "files/format.hpp"

namespace app {

Picker::Picker(Picking what, const std::vector<std::string>& words, int& error) : picking(what) {
    int ends[2];
    if (::pipe2(ends, O_CLOEXEC) != 0) {
        error = errno;
        return;
    }
    out_ = ends[0];
    ::fcntl(out_, F_SETFL, O_NONBLOCK);
    std::vector<char*> argv;
    for (const std::string& w : words) argv.push_back(const_cast<char*>(w.c_str()));
    argv.push_back(nullptr);
    posix_spawn_file_actions_t files;
    ::posix_spawn_file_actions_init(&files);
    ::posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_adddup2(&files, ends[1], STDOUT_FILENO);
    ::posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0);
    error = ::posix_spawnp(&child_, argv[0], &files, nullptr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&files);
    ::close(ends[1]);
    if (error != 0) child_ = -1;
}

Picker::~Picker() {
    if (out_ >= 0) ::close(out_);
    if (child_ < 0) return;
    ::kill(child_, SIGKILL);
    while (::waitpid(child_, nullptr, 0) < 0 && errno == EINTR) {}
}

bool Picker::is_done() {
    char some[4096];
    for (;;) {
        const ssize_t n = ::read(out_, some, sizeof some);
        if (n > 0) told_.append(some, size_t(n));
        else if (n == 0) return true;
        else if (errno != EINTR) return errno != EAGAIN;
    }
}

std::string Picker::answer() {
    // It ends by itself now, and may still have to note what was picked.
    while (::waitpid(child_, nullptr, 0) < 0 && errno == EINTR) {}
    child_ = -1;
    // Whether something was picked is told by the answer alone.
    return told_.substr(0, told_.find_last_not_of(" \t\r\n\v\f") + 1);
}

std::vector<std::string> picker_words(Picking what, const std::string& start) {
    static const char* const TITLES[] = {"Open a drawing", "Save the drawing", "Export a picture", "Add a reference image",
                                         "Choose a picture for the brush"};
    std::vector<std::string> out{"zenity", "--file-selection", std::string("--title=") + TITLES[size_t(what)]};
    if (what == Picking::Save || what == Picking::Export) out.push_back("--save");
    if (!start.empty()) out.push_back("--filename=" + start);
    out.push_back(what == Picking::Export ? "--file-filter=PNG pictures | *.png"
                  : what == Picking::Ref || what == Picking::Picture
                      ? "--file-filter=Images | *.png *.jpg *.jpeg *.webp *.bmp *.gif *.qoi *.ppm"
                      : "--file-filter=Brushfire drawings | *" + files::ENDING + " *" + files::OLD_ENDING);
    out.push_back("--file-filter=All files | *");
    return out;
}

}  // namespace app
