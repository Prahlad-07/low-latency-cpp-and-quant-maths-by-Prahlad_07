/**
 * @author Prahlad Yadav
 * @version 1.0
 * @since 2026-07-27
 */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>
#include <unordered_map>
#include <vector>

#include "hft/common.hpp"
#include "hft/flat_hash_map.hpp"
#include "hft/timing.hpp"

bool correctness_test() {
    constexpr std::size_t kCap = 4096;
    hft::FlatHashMap<std::uint64_t, std::uint32_t> flat(kCap);
    std::unordered_map<std::uint64_t, std::uint32_t> ref;
    std::mt19937_64 rng(123);

    for (int step = 0; step < 400'000; ++step) {
        const std::uint64_t key = rng() % 6000;
        const auto val = static_cast<std::uint32_t>(step);
        switch (rng() % 3) {
            case 0: {
                const bool a = flat.insert(key, val);
                const bool b = ref.size() < kCap && ref.emplace(key, val).second;
                if (a != b) return false;
                break;
            }
            case 1:
                if (flat.erase(key) != (ref.erase(key) == 1)) return false;
                break;
            default: {
                const std::uint32_t* v = flat.find(key);
                const auto it = ref.find(key);
                if ((v != nullptr) != (it != ref.end())) return false;
                if (v && *v != it->second) return false;
            }
        }
        if (flat.size() != ref.size()) return false;
    }
    return true;
}

template <typename Map, typename Find>
double bench_lookup(const Map& map, const std::vector<std::uint64_t>& keys, int rounds, Find&& find,
                    std::uint64_t& sum) {
    const auto t0 = hft::now_ns();
    for (int r = 0; r < rounds; ++r)
        for (std::uint64_t k : keys) sum += find(map, k);
    const auto t1 = hft::now_ns();
    return double(t1 - t0) / (double(keys.size()) * rounds);
}

int main() {
    if (!correctness_test()) {
        std::printf("correctness test FAILED\n");
        return 1;
    }
    std::printf("correctness: 400000 random insert/erase/find ops match std::unordered_map\n");

    constexpr std::size_t kN = 200'000;
    constexpr int kRounds = 10;

    std::vector<std::uint64_t> keys(kN);
    std::mt19937_64 rng(99);
    std::uint64_t id = 1'000'000'000ull;
    for (auto& k : keys) { id += 1 + rng() % 16; k = id; }

    hft::FlatHashMap<std::uint64_t, std::uint32_t> flat(kN);
    std::unordered_map<std::uint64_t, std::uint32_t> umap;
    std::map<std::uint64_t, std::uint32_t> tree;
    umap.reserve(kN);
    for (std::size_t i = 0; i < kN; ++i) {
        const auto v = static_cast<std::uint32_t>(i);
        flat.insert(keys[i], v);
        umap.emplace(keys[i], v);
        tree.emplace(keys[i], v);
    }
    std::shuffle(keys.begin(), keys.end(), rng);

    std::uint64_t s1 = 0, s2 = 0, s3 = 0;
    const double f = bench_lookup(flat, keys, kRounds, [](const auto& m, std::uint64_t k) { return *m.find(k); }, s1);
    const double u = bench_lookup(umap, keys, kRounds, [](const auto& m, std::uint64_t k) { return m.find(k)->second; }, s2);
    const double t = bench_lookup(tree, keys, kRounds, [](const auto& m, std::uint64_t k) { return m.find(k)->second; }, s3);

    std::printf("lookup of %zu random keys:\n", kN);
    std::printf("  FlatHashMap (open addressing) : %6.1f ns\n", f);
    std::printf("  std::unordered_map (chaining) : %6.1f ns\n", u);
    std::printf("  std::map (red-black tree)     : %6.1f ns\n", t);
    return (s1 == s2 && s2 == s3) ? 0 : 1;
}
