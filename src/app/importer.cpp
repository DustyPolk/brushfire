#include "app/importer.hpp"

#include <system_error>

#include "app/faults.hpp"

namespace app {

void Importer::add(const std::vector<std::string>& paths) {
    std::vector<BrushFile>& files = next_.emplace_back();
    for (const std::string& path : paths) files.push_back({path, {}, {}});
    if (!works_) begin();
}

void Importer::begin() {
    files_ = std::move(next_.front());
    next_.pop_front();
    done_ = false;
    works_ = true;
    try {
        thread_ = std::thread([this] { read(); });
    } catch (const std::system_error&) {  // no thread to be had
        read();
    }
}

void Importer::read() {
    for (BrushFile& f : files_) f.fault = fault_of([&] { f.box = files::load_brushes(f.path); });
    done_ = true;
}

void Importer::wait() {
    if (thread_.joinable()) thread_.join();
}

std::vector<BrushFile> Importer::take() {
    wait();
    works_ = false;
    std::vector<BrushFile> out = std::move(files_);
    if (!next_.empty()) begin();
    return out;
}

}  // namespace app
