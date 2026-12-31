// Reads files with brushes beside the app, as that can take seconds.
#pragma once

#include <atomic>
#include <deque>
#include <string>
#include <thread>
#include <vector>

#include "app/brush_files.hpp"

namespace app {

class Importer {
public:
    Importer() = default;
    ~Importer() { wait(); }
    Importer(const Importer&) = delete;
    Importer& operator=(const Importer&) = delete;

    // Files whose brushes are to come in together. They wait until all that were given before are read.
    void add(const std::vector<std::string>& paths);
    bool is_at_it() const { return works_; }
    bool is_done() const { return works_ && done_; }  // the files that came first are read
    void wait();                                      // until they are
    std::vector<BrushFile> take();                    // gives them away, and goes on with the next ones

private:
    void begin();
    void read();

    std::deque<std::vector<BrushFile>> next_;
    std::vector<BrushFile> files_;  // belongs to the thread while it is at it
    std::atomic<bool> done_ = false;
    bool works_ = false;            // nobody has taken those files yet
    std::thread thread_;
};

}  // namespace app
