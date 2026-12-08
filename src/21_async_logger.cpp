/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-13
 */
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <vector>

#include "hft/common.hpp"
#include "hft/spsc_queue.hpp"
#include "hft/timing.hpp"

class AsyncLogger {
    struct Record {
        std::uint64_t ts_ns;
        std::uint32_t format_id;
        std::uint32_t nargs;
        std::int64_t args[4];
    };
    static_assert(sizeof(Record) == 48);

    using Queue = hft::SpscQueue<Record, 1 << 16>;

    std::unique_ptr<Queue> queue_ = std::make_unique<Queue>();
    std::vector<const char*> formats_;
    std::FILE* out_;
    std::atomic<bool> running_{true};
    std::uint64_t dropped_ = 0;
    std::uint64_t written_ = 0;
    std::thread worker_;

    void write(const Record& r) {
        const char* f = formats_[r.format_id];
        std::fprintf(out_, "%llu ", static_cast<unsigned long long>(r.ts_ns));
        switch (r.nargs) {
            case 0: std::fputs(f, out_); break;
            case 1: std::fprintf(out_, f, r.args[0]); break;
            case 2: std::fprintf(out_, f, r.args[0], r.args[1]); break;
            case 3: std::fprintf(out_, f, r.args[0], r.args[1], r.args[2]); break;
            default: std::fprintf(out_, f, r.args[0], r.args[1], r.args[2], r.args[3]); break;
        }
        std::fputc('\n', out_);
        ++written_;
    }

    void run() {
        Record r;
        for (;;) {
            if (queue_->pop(r)) {
                write(r);
            } else if (!running_.load(std::memory_order_acquire)) {
                while (queue_->pop(r)) write(r);
                return;
            } else {
                std::this_thread::yield();
            }
        }
    }

public:
    explicit AsyncLogger(std::FILE* out) : out_(out) {}
    ~AsyncLogger() { stop(); }

    std::uint32_t register_format(const char* fmt) {
        formats_.push_back(fmt);
        return static_cast<std::uint32_t>(formats_.size() - 1);
    }

    void start() { worker_ = std::thread([this] { run(); }); }

    void stop() {
        if (!worker_.joinable()) return;
        running_.store(false, std::memory_order_release);
        worker_.join();
        std::fflush(out_);
    }

    template <typename... Args>
    void log(std::uint32_t format_id, Args... args) noexcept {
        static_assert(sizeof...(Args) <= 4, "at most 4 arguments per record");
        const Record r{hft::now_ns(), format_id, static_cast<std::uint32_t>(sizeof...(Args)),
                       {static_cast<std::int64_t>(args)...}};
        if (!queue_->push(r)) ++dropped_;
    }

    std::uint64_t dropped() const noexcept { return dropped_; }
    std::uint64_t written() const noexcept { return written_; }
};

int main() {
    constexpr int kMessages = 50'000;
    std::FILE* sink = std::tmpfile();
    if (!sink) {
        std::printf("cannot create temp file, skipping\n");
        return 0;
    }

    hft::LatencyHistogram sync_lat;
    for (int i = 0; i < kMessages; ++i) {
        const auto t0 = hft::now_ns();
        std::fprintf(sink, "%llu order sent id=%lld px=%lld qty=%lld\n",
                     static_cast<unsigned long long>(t0), static_cast<long long>(i), 10050LL, 100LL);
        sync_lat.record(hft::now_ns() - t0);
    }

    AsyncLogger logger(sink);
    const std::uint32_t kOrderSent = logger.register_format("order sent id=%lld px=%lld qty=%lld");
    const std::uint32_t kHeartbeat = logger.register_format("heartbeat");
    logger.start();

    hft::LatencyHistogram async_lat;
    for (int i = 0; i < kMessages; ++i) {
        const auto t0 = hft::now_ns();
        logger.log(kOrderSent, i, 10050, 100);
        async_lat.record(hft::now_ns() - t0);
        if ((i & 0x3FF) == 0) std::this_thread::yield();
    }
    logger.log(kHeartbeat);
    logger.stop();

    std::printf("cost on the calling thread, per log line:\n");
    sync_lat.print("  fprintf (sync)");
    async_lat.print("  AsyncLogger::log");
    std::printf("written=%llu dropped=%llu\n", static_cast<unsigned long long>(logger.written()),
                static_cast<unsigned long long>(logger.dropped()));

    const bool ok = logger.written() + logger.dropped() == kMessages + 1u;
    std::fclose(sink);
    return ok ? 0 : 1;
}
