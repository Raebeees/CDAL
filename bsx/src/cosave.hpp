// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include "cosave_io.hpp"
#include <bsx/bsx.h>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

namespace bsx {
// Windows implementation; owned by Loader. No native pointer crosses this seam.
class CoSave {
public:
    struct Options {
        std::filesystem::path root;
        std::function<void(const std::string&)> log;
        std::function<std::string(bsx_plugin*)> owner; // empty: not a loader identity
        std::function<bool(bsx_plugin*)> alive;
        std::function<bool(bsx_plugin*)> loading;      // still initializing (!ready && !callbacks_off)
        std::function<bool(bsx_plugin*, void (*)(void*), void*)> invoke;
        bool trace{false};                             // [BSX] CoSaveTrace=1 opt-in diagnostics
    };
    explicit CoSave(Options);
    ~CoSave();
    bsx_cosave_service_v1* service() { return &service_; }
    void bind_thread();
    void event(std::uint32_t, const void*);
    bsx_result add(bsx_plugin*, const char*, const bsx_cosave_callbacks*, bsx_cosave_handle*);
    bsx_result remove(bsx_plugin*, bsx_cosave_handle);
    bool ready(bsx_plugin*, bsx_cosave_handle);
    struct Registration;
    struct Blob { std::shared_ptr<Registration> owner; cosave::Bytes bytes; };
    struct Write {
        std::uint32_t slot{};
        cosave::Target target;
        std::uint64_t epoch{};
        std::uint64_t seq{};   // set by begin_write; 0 means no save start was seen
        std::uint64_t token{}; // the load token when the save started; a load since then refuses it
        bool published{}, failed{}, refused{};
        std::shared_ptr<cosave::Pair> pair;
        std::vector<Blob> blobs;
    };
    void begin_write(Write&);  // at the start of a native slot write, on whichever thread saves
    void target(Write&, const cosave::Target&);
    void publish(Write&);
    void finish(Write&, bool native_success);
    void deleted(const cosave::Target&);
    std::uint64_t begin_load(std::uint32_t requested_slot);
    void queued_load(std::uint64_t, std::uint32_t slot, std::uint64_t key);
    void load_return(std::uint64_t, bool success);
    std::pair<std::uint64_t, std::shared_ptr<cosave::Pair>> reading(const cosave::Target&);
    void read_result(std::uint64_t, unsigned mask, bool success);
    // Used only by the offline fake pipeline. Runtime never waits for the worker.
    void wait_idle();
private:
    struct Job {
        enum Kind { save, load, erase, late } kind;
        cosave::Target target;
        std::uint64_t epoch{}, token{};
        std::shared_ptr<cosave::Pair> pair;
        cosave::Digest fingerprint{};
        std::vector<Blob> blobs;
        std::vector<std::shared_ptr<Registration>> registrations;
    };
    struct Delivery { std::shared_ptr<Registration> owner; cosave::Loaded data; };
    void enqueue(Job);
    void queue_load();
    void request_late(const std::shared_ptr<Registration>&);
    void frame();
    void snapshot(std::vector<Blob>&);
    void invalidate();
    void worker();
    void run(Job&);
    void log(const std::string&) noexcept;
    void trace_log(const std::string&) noexcept;
    bool on_thread() const;
    static CoSave* instance_;
    Options options_;
    cosave::Store store_;
    bsx_cosave_service_v1 service_{};
    std::recursive_mutex gate_;
    std::condition_variable_any wake_, idle_;
    std::thread worker_;
    std::thread::id game_thread_;
    bool stopping_{}, busy_{}, in_callback_{};
    std::deque<Job> jobs_;
    std::map<std::uint64_t, std::shared_ptr<Registration>> registrations_;
    std::map<std::string, std::uint64_t> epochs_;
    std::uint64_t next_handle_{}, token_{1}, saved_generation_{}, key_{};
    std::uint32_t slot_{UINT32_MAX};
    bool queued_{}, accepted_{}, load_job_{}, loaded_{}, world_{}, active_{}, reset_pending_{};
    bool unresolved_save_{};
    unsigned read_mask_{};
    cosave::Target pending_target_, active_target_;
    std::shared_ptr<cosave::Pair> pending_pair_;
    cosave::Digest active_fingerprint_{};
    bool fingerprint_valid_{};
    std::vector<Delivery> deliveries_;
    std::chrono::steady_clock::time_point load_started_;
    // Snapshot taken on FRAME for a save that publishes on another thread.
    static constexpr unsigned snapshot_wait_ms = 250;
    std::condition_variable_any snapshot_ready_;
    std::uint64_t save_seq_{}, snapshot_seq_{}, snapshot_token_{};
    bool snapshot_wanted_{};
    std::vector<Blob> snapshot_;
};
}
