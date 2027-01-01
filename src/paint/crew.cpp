#include "paint/crew.hpp"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <system_error>
#include <thread>
#include <vector>

namespace paint {

namespace {

constexpr unsigned MOST = 8;  // threads. More of them would mostly wait for the memory

class Crew {
public:
    Crew() {
        const unsigned all = std::min(std::thread::hardware_concurrency(), MOST);
        try {
            while (threads_.size() + 1 < all) threads_.emplace_back([this] { stand_by(); });
        } catch (const std::system_error&) {}  // those that are there have to do
    }
    ~Crew() {
        {
            const std::lock_guard lock(mutex_);
            over_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : threads_) t.join();
    }
    Crew(const Crew&) = delete;
    Crew& operator=(const Crew&) = delete;

    void share_out(size_t n, const std::function<void(size_t)>& f) {
        {
            const std::lock_guard lock(mutex_);
            f_ = &f, n_ = n, next_ = 0;
            round_++;
        }
        wake_.notify_all();
        for (size_t i; (i = next_++) < n;) f(i);
        std::unique_lock lock(mutex_);
        f_ = nullptr;  // whoever wakes up only now comes too late
        rest_.wait(lock, [&] { return at_work_ == 0; });
    }

private:
    void stand_by() {
        uint64_t seen = 0;
        std::unique_lock lock(mutex_);
        for (;;) {
            wake_.wait(lock, [&] { return over_ || (f_ && round_ != seen); });
            if (over_) return;
            seen = round_;
            const std::function<void(size_t)>& f = *f_;
            const size_t n = n_;
            at_work_++;
            lock.unlock();
            for (size_t i; (i = next_++) < n;) f(i);
            lock.lock();
            if (--at_work_ == 0) rest_.notify_one();
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_, rest_;
    const std::function<void(size_t)>* f_ = nullptr;  // the work, as long as there may be some left
    size_t n_ = 0;
    std::atomic<size_t> next_ = 0;  // the first part that nobody has taken
    uint64_t round_ = 0;            // goes up with each work
    unsigned at_work_ = 0;          // so many threads beside the one that asked
    bool over_ = false;
    std::vector<std::thread> threads_;
};

}  // namespace

void share_out(size_t n, const std::function<void(size_t)>& f) {
    static Crew crew;
    static std::atomic_flag busy;
    // Whoever comes while the crew works for somebody else does it alone. So does a part of the work that has parts itself.
    if (n > 1 && !busy.test_and_set(std::memory_order_acquire)) {
        crew.share_out(n, f);
        busy.clear(std::memory_order_release);
    } else for (size_t i = 0; i < n; i++) f(i);
}

}  // namespace paint
