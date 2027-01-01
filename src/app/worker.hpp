// Does things beside the app that can take seconds, one after the other.
#pragma once

#include <atomic>
#include <deque>
#include <functional>
#include <system_error>
#include <thread>
#include <utility>

namespace app {

template <class Job> class Worker {
public:
    // A thread does the `work` with each job. It must not throw.
    explicit Worker(std::function<void(Job&)> work) : work_(std::move(work)) {}
    ~Worker() { wait(); }
    Worker(const Worker&) = delete;
    Worker& operator=(const Worker&) = delete;

    // It waits until all that were given before are done.
    void add(Job job) {
        next_.push_back(std::move(job));
        if (!works_) begin();
    }
    bool is_at_it() const { return works_; }
    bool is_done() const { return works_ && done_; }  // with the first job
    void wait() {                                     // until it is
        if (thread_.joinable()) thread_.join();
    }
    Job take() {  // gives it away, and goes on with the next one
        wait();
        works_ = false;
        Job out = std::move(job_);
        if (!next_.empty()) begin();
        return out;
    }

private:
    void begin() {
        job_ = std::move(next_.front());
        next_.pop_front();
        done_ = false;
        works_ = true;
        try {
            thread_ = std::thread([this] { run(); });
        } catch (const std::system_error&) {  // no thread to be had
            run();
        }
    }
    void run() {
        work_(job_);
        done_ = true;
    }

    std::function<void(Job&)> work_;
    std::deque<Job> next_;
    Job job_{};  // belongs to the thread while it is at it
    std::atomic<bool> done_ = false;
    bool works_ = false;  // nobody has taken that job yet
    std::thread thread_;
};

}  // namespace app
