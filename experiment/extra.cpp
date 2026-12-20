#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <vector>

#include "cipher.hpp"

static FILE* open_csv(const char* path, const char* header) {
    FILE* f = std::fopen(path, "w");
    if (!f) std::exit(1);
    std::fprintf(f, "%s\n", header);
    return f;
}

static void quantizer_row(FILE* csv, const char* label, const std::array<uint8_t, 256>& t) {
    std::vector<int> seen(256, 0);
    int distinct = 0;
    for (int x = 0; x < 256; x++)
        if (!seen[t[x]]++) distinct++;
    int best = 0, best0 = 0;
    for (int d = 1; d < 256; d++) {
        std::vector<int> h(256, 0);
        for (int x = 0; x < 256; x++) h[t[x] ^ t[x ^ d]]++;
        best = std::max(best, *std::max_element(h.begin(), h.end()));
        best0 = std::max(best0, h[0]);
    }
    std::fprintf(csv, "%s,%d,%d,%d\n", label, distinct, best, best0);
}

static void quantizers() {
    FILE* csv = open_csv("results/quantizer.csv", "quantizer,distinct_outputs,max_ddt,max_collision_ddt");
    quantizer_row(csv, "S", SBOX);
    for (int b : {8, 7, 6, 4}) quantizer_row(csv, std::to_string(b).c_str(), make_quantizer(b));
    std::fclose(csv);
}

static void speed() {
    FILE* csv = open_csv("results/speed.csv", "core,median_mib_per_s");
    const int blocks = 1 << 19;
    const int runs = 5;
    const std::pair<Core, const char*> cores[] = {
        {Core::SP, "SP"}, {Core::SPSP, "SPSP"}, {Core::SD1, "SD1"}, {Core::SD2, "SD2"}};
    for (auto [core, label] : cores) {
        RoundF f({core, 8});
        std::mt19937_64 rng(6);
        RoundKeys rk = expand_key({rng(), rng()});
        std::vector<double> rate;
        Block p{rng(), rng()};
        for (int r = 0; r < runs; r++) {
            auto start = std::chrono::steady_clock::now();
            for (int i = 0; i < blocks; i++) p = encrypt(f, rk, p);
            std::chrono::duration<double> sec = std::chrono::steady_clock::now() - start;
            rate.push_back(blocks * 16.0 / (1 << 20) / sec.count());
        }
        std::sort(rate.begin(), rate.end());
        std::fprintf(csv, "%s,%.2f\n", label, rate[runs / 2]);
        std::printf("%s checksum %016llx\n", label, static_cast<unsigned long long>(p.l ^ p.r));
    }
    std::fclose(csv);
}

int main() {
    quantizers();
    speed();
}
