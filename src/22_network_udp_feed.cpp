/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-08-19
 */
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <unistd.h>

#include <bit>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "hft/common.hpp"
#include "hft/timing.hpp"

template <typename T>
constexpr T big_endian(T v) noexcept {
    return std::endian::native == std::endian::little ? std::byteswap(v) : v;
}

#pragma pack(push, 1)
struct PacketHeader {
    std::uint64_t seq;
    std::uint64_t send_ts_ns;
};
struct AddOrderMsg {
    char type;
    std::uint64_t order_id;
    std::uint32_t price;
    std::uint32_t qty;
    char side;
};
#pragma pack(pop)
static_assert(sizeof(PacketHeader) == 16 && sizeof(AddOrderMsg) == 18);

template <typename T>
T read_be(const unsigned char* p) noexcept {
    T v;
    std::memcpy(&v, p, sizeof v);
    return big_endian(v);
}

struct Fd {
    int fd = -1;
    explicit Fd(int f) : fd(f) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd() { if (fd >= 0) ::close(fd); }
    explicit operator bool() const noexcept { return fd >= 0; }
};

bool set_non_blocking(int fd) noexcept {
    const int flags = ::fcntl(fd, F_GETFL, 0);
    return flags >= 0 && ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == 0;
}

[[maybe_unused]] bool join_multicast(int fd, const char* group_ip, const char* interface_ip) noexcept {
    ip_mreq mreq{};
    mreq.imr_multiaddr.s_addr = ::inet_addr(group_ip);
    mreq.imr_interface.s_addr = ::inet_addr(interface_ip);
    return ::setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &mreq, sizeof mreq) == 0;
}

[[maybe_unused]] int make_order_socket() noexcept {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    const int one = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    set_non_blocking(fd);
    return fd;
}

struct FeedStats {
    std::uint64_t packets = 0, gaps = 0, missed = 0, duplicates = 0, total_qty = 0;
};

class FeedHandler {
    std::uint64_t next_seq_ = 1;
    FeedStats stats_;

public:
    void on_packet(const unsigned char* buf, std::size_t len) noexcept {
        if (len < sizeof(PacketHeader) + sizeof(AddOrderMsg)) return;
        const auto seq = read_be<std::uint64_t>(buf);

        if (seq < next_seq_) {
            ++stats_.duplicates;
            return;
        }
        if (seq > next_seq_) [[unlikely]] {
            ++stats_.gaps;
            stats_.missed += seq - next_seq_;
        }
        next_seq_ = seq + 1;
        ++stats_.packets;

        const unsigned char* m = buf + sizeof(PacketHeader);
        if (m[0] == 'A') {
            const auto qty = read_be<std::uint32_t>(m + offsetof(AddOrderMsg, qty));
            stats_.total_qty += qty;
        }
    }
    const FeedStats& stats() const noexcept { return stats_; }
};

std::size_t build_packet(unsigned char* out, std::uint64_t seq) noexcept {
    const PacketHeader h{big_endian(seq), big_endian(hft::now_ns())};
    const AddOrderMsg m{'A', big_endian<std::uint64_t>(seq * 10), big_endian<std::uint32_t>(1'002'500),
                        big_endian<std::uint32_t>(100), 'B'};
    std::memcpy(out, &h, sizeof h);
    std::memcpy(out + sizeof h, &m, sizeof m);
    return sizeof h + sizeof m;
}

int main() {
    Fd rx(::socket(AF_INET, SOCK_DGRAM, 0));
    Fd tx(::socket(AF_INET, SOCK_DGRAM, 0));
    if (!rx || !tx) {
        std::printf("sockets not available here (%s), skipping demo\n", std::strerror(errno));
        return 0;
    }

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    socklen_t addr_len = sizeof addr;
    if (::bind(rx.fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 ||
        ::getsockname(rx.fd, reinterpret_cast<sockaddr*>(&addr), &addr_len) != 0 ||
        !set_non_blocking(rx.fd)) {
        std::printf("cannot bind loopback socket (%s), skipping demo\n", std::strerror(errno));
        return 0;
    }
    const int rcvbuf = 4 * 1024 * 1024;
    ::setsockopt(rx.fd, SOL_SOCKET, SO_RCVBUF, &rcvbuf, sizeof rcvbuf);

    FeedHandler handler;
    hft::LatencyHistogram latency;
    unsigned char out[64], in[2048];

    constexpr std::uint64_t kPackets = 20'000;
    std::uint64_t sent = 0;
    for (std::uint64_t seq = 1; seq <= kPackets; ++seq) {
        if (seq % 5000 == 0) continue;

        const std::size_t n = build_packet(out, seq);
        if (::sendto(tx.fd, out, n, 0, reinterpret_cast<sockaddr*>(&addr), sizeof addr) < 0) break;
        ++sent;
        if (seq % 7000 == 0) {
            ::sendto(tx.fd, out, n, 0, reinterpret_cast<sockaddr*>(&addr), sizeof addr);
            ++sent;
        }

        for (int spins = 0; spins < 100'000; ++spins) {
            const ssize_t got = ::recv(rx.fd, in, sizeof in, 0);
            if (got > 0) {
                const auto send_ts = read_be<std::uint64_t>(in + offsetof(PacketHeader, send_ts_ns));
                latency.record(hft::now_ns() - send_ts);
                handler.on_packet(in, static_cast<std::size_t>(got));
                if (seq % 7000 != 0) break;
            } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
                break;
            } else {
                hft::cpu_relax();
            }
        }
    }

    const FeedStats& s = handler.stats();
    std::printf("sent %llu datagrams over loopback\n", static_cast<unsigned long long>(sent));
    std::printf("processed=%llu gaps=%llu missed=%llu duplicates=%llu total_qty=%llu\n",
                static_cast<unsigned long long>(s.packets), static_cast<unsigned long long>(s.gaps),
                static_cast<unsigned long long>(s.missed), static_cast<unsigned long long>(s.duplicates),
                static_cast<unsigned long long>(s.total_qty));
    latency.print("send -> decoded (kernel UDP)");
    std::printf("this is the kernel network stack cost that kernel bypass removes\n");

    const bool ok = s.gaps == 3 && s.missed == 3 && s.duplicates == 2 && s.packets == kPackets - 4;
    std::printf("%s\n", ok ? "expected: 3 detectable gaps, 2 duplicates -> OK"
                           : "note: counts differ from the expected 3 gaps / 2 duplicates (loopback dropped packets?)");
    return 0;
}
