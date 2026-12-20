#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>

#include "cipher.hpp"

static const std::vector<Core> CORES = {Core::SP, Core::SPSP, Core::SD1, Core::SD2};
static const std::vector<int> BITS = {8, 7, 6, 4};
static const char* name(Core c) {
    switch (c) {
        case Core::SP: return "SP";
        case Core::SPSP: return "SPSP";
        case Core::SD1: return "SD1";
        case Core::SD2: return "SD2";
    }
    return "?";
}

static FILE* open_csv(const char* path, const char* header) {
    FILE* f = std::fopen(path, "w");
    if (!f) std::exit(1);
    std::fprintf(f, "%s\n", header);
    return f;
}

static int weight(Block a, Block b) {
    return __builtin_popcountll(a.l ^ b.l) + __builtin_popcountll(a.r ^ b.r);
}

static Block flip(Block b, int i) {
    if (i < 64) b.l ^= 1ULL << i;
    else b.r ^= 1ULL << (i - 64);
    return b;
}

static void check_correctness() {
    if (SBOX[0x00] != 0x63 || SBOX[0x53] != 0xED) {
        std::fprintf(stderr, "sbox mismatch\n");
        std::exit(1);
    }
    std::mt19937_64 rng(1);
    for (Core c : CORES)
        for (int b : BITS) {
            RoundF f({c, b});
            for (int t = 0; t < 10000; t++) {
                Block key{rng(), rng()}, p{rng(), rng()};
                RoundKeys rk = expand_key(key);
                Block d = decrypt(f, rk, encrypt(f, rk, p));
                if (d.l != p.l || d.r != p.r) {
                    std::fprintf(stderr, "decryption failed %s b=%d\n", name(c), b);
                    std::exit(1);
                }
            }
        }
    std::printf("correctness: ok (16 variants x 10000 blocks)\n");
}

static void avalanche() {
    FILE* csv = open_csv("results/avalanche.csv", "core,bits,rounds,plaintext_pct,key_pct");
    const int trials = 1000;
    std::vector<Variant> variants;
    for (Core c : CORES)
        for (int b : BITS) variants.push_back({c, b});
    std::vector<std::array<std::array<double, 2>, ROUNDS>> res(variants.size());
#pragma omp parallel for schedule(dynamic)
    for (size_t v = 0; v < variants.size(); v++) {
        RoundF f(variants[v]);
        for (int r = 1; r <= ROUNDS; r++) {
            std::mt19937_64 rng(2);
            double sp = 0, sk = 0;
            for (int t = 0; t < trials; t++) {
                Block key{rng(), rng()}, p{rng(), rng()};
                RoundKeys rk = expand_key(key);
                Block c = encrypt(f, rk, p, r);
                for (int i = 0; i < 128; i++) {
                    sp += weight(c, encrypt(f, rk, flip(p, i), r));
                    sk += weight(c, encrypt(f, expand_key(flip(key, i)), p, r));
                }
            }
            double n = trials * 128.0 * 128.0;
            res[v][r - 1] = {100 * sp / n, 100 * sk / n};
        }
    }
    for (size_t v = 0; v < variants.size(); v++)
        for (int r = 0; r < ROUNDS; r++)
            std::fprintf(csv, "%s,%d,%d,%.4f,%.4f\n", name(variants[v].core), variants[v].bits, r + 1,
                         res[v][r][0], res[v][r][1]);
    std::fclose(csv);
}

static void sac() {
    FILE* csv = open_csv("results/sac.csv", "core,bits,rounds,max_dev,cells_over_4sigma");
    const int trials = 4000;
    const std::vector<int> rounds = {2, 3, 4, 5, 6, 16};
    std::vector<Variant> variants;
    for (Core c : CORES)
        for (int b : BITS) variants.push_back({c, b});
    std::vector<std::vector<std::pair<double, int>>> res(variants.size());
#pragma omp parallel for schedule(dynamic)
    for (size_t v = 0; v < variants.size(); v++) {
        RoundF f(variants[v]);
        for (int r : rounds) {
            std::mt19937_64 rng(3);
            std::vector<int> count(128 * 128, 0);
            for (int t = 0; t < trials; t++) {
                Block key{rng(), rng()}, p{rng(), rng()};
                RoundKeys rk = expand_key(key);
                Block c = encrypt(f, rk, p, r);
                for (int i = 0; i < 128; i++) {
                    Block d = encrypt(f, rk, flip(p, i), r);
                    for (int w = 0; w < 2; w++) {
                        uint64_t x = w ? (c.r ^ d.r) : (c.l ^ d.l);
                        while (x) {
                            count[i * 128 + w * 64 + __builtin_ctzll(x)]++;
                            x &= x - 1;
                        }
                    }
                }
            }
            double sigma = 0.5 / std::sqrt(static_cast<double>(trials));
            double worst = 0;
            int over = 0;
            for (int cnt : count) {
                double dev = std::fabs(static_cast<double>(cnt) / trials - 0.5);
                worst = std::max(worst, dev);
                if (dev > 4 * sigma) over++;
            }
            res[v].push_back({worst, over});
        }
    }
    for (size_t v = 0; v < variants.size(); v++)
        for (size_t i = 0; i < rounds.size(); i++)
            std::fprintf(csv, "%s,%d,%d,%.4f,%d\n", name(variants[v].core), variants[v].bits, rounds[i],
                         res[v][i].first, res[v][i].second);
    std::fclose(csv);
}

static void collisions() {
    FILE* csv = open_csv("results/collisions.csv",
                         "core,bits,random_inputs,colliding_outputs,max_byte_diff_collision_prob,mean_byte_diff_collision_prob");
    const int n = 1 << 20;
    const int samples = 4096;
    for (Core c : CORES)
        for (int b : BITS) {
            RoundF f({c, b});
            std::mt19937_64 rng(4);
            uint64_t k = rng();
            std::vector<uint64_t> in(n), out(n);
            for (int i = 0; i < n; i++) in[i] = rng();
            std::sort(in.begin(), in.end());
            in.erase(std::unique(in.begin(), in.end()), in.end());
            out.resize(in.size());
            for (size_t i = 0; i < in.size(); i++) out[i] = f(in[i], k);
            std::sort(out.begin(), out.end());
            long dup = static_cast<long>(out.size() - (std::unique(out.begin(), out.end()) - out.begin()));
            std::vector<double> prob(8 * 255);
#pragma omp parallel for
            for (int d = 0; d < 8 * 255; d++) {
                uint64_t delta = static_cast<uint64_t>(d % 255 + 1) << (8 * (d / 255));
                std::mt19937_64 local(1000 + d);
                int hit = 0;
                for (int s = 0; s < samples; s++) {
                    uint64_t x = local();
                    uint64_t key = local();
                    hit += f(x, key) == f(x ^ delta, key);
                }
                prob[d] = static_cast<double>(hit) / samples;
            }
            double mx = *std::max_element(prob.begin(), prob.end()), mean = 0;
            for (double p : prob) mean += p;
            mean /= prob.size();
            std::fprintf(csv, "%s,%d,%zu,%ld,%.6f,%.6f\n", name(c), b, in.size(), dup, mx, mean);
        }
    std::fclose(csv);
}

struct SmallF {
    Core core;
    std::array<uint8_t, 256> q;

    static uint16_t mix(uint16_t x) {
        return static_cast<uint16_t>((x & 0xF00F) | ((x & 0x0F00) >> 4) | ((x & 0x00F0) << 4));
    }

    uint16_t substitute(uint16_t x, uint16_t k) const {
        uint16_t y = x ^ k;
        return static_cast<uint16_t>(q[y & 0xFF] | (q[y >> 8] << 8));
    }

    uint16_t loop(uint16_t x, uint16_t k, int passes) const {
        uint8_t v = 0, y = 0;
        uint16_t out = 0;
        for (int p = 0; p < passes; p++)
            for (int i = 0; i < 2; i++) {
                v = static_cast<uint8_t>(v + static_cast<uint8_t>(x >> (8 * i)) - y);
                y = q[static_cast<uint8_t>(v ^ (k >> (8 * i)))];
                if (p == passes - 1) out |= static_cast<uint16_t>(y << (8 * i));
            }
        return out;
    }

    uint16_t operator()(uint16_t x, uint16_t k) const {
        switch (core) {
            case Core::SP: return mix(substitute(x, k));
            case Core::SPSP: return mix(substitute(mix(substitute(x, k)), k));
            case Core::SD1: return mix(loop(x, k, 1));
            case Core::SD2: return mix(loop(x, k, 2));
        }
        return 0;
    }
};

static void differential() {
    FILE* csv = open_csv("results/differential.csv",
                         "core,bits,keys,image_fraction,max_dp,max_collision_dp");
    const int keys = 8;
    for (Core c : CORES)
        for (int b : BITS) {
            SmallF f{c, make_quantizer(b)};
            std::mt19937_64 rng(5);
            double image = 0, dp = 0, coll = 0;
            for (int kk = 0; kk < keys; kk++) {
                uint16_t k = static_cast<uint16_t>(rng());
                std::vector<uint16_t> table(65536);
                std::vector<char> seen(65536, 0);
                long distinct = 0;
                for (int x = 0; x < 65536; x++) {
                    table[x] = f(static_cast<uint16_t>(x), k);
                    if (!seen[table[x]]) {
                        seen[table[x]] = 1;
                        distinct++;
                    }
                }
                uint32_t best = 0, best0 = 0;
#pragma omp parallel reduction(max : best, best0)
                {
                    std::vector<uint32_t> hist(65536);
#pragma omp for
                    for (int d = 1; d < 65536; d++) {
                        std::fill(hist.begin(), hist.end(), 0);
                        for (int x = 0; x < 65536; x++) hist[table[x] ^ table[x ^ d]]++;
                        best0 = std::max(best0, hist[0]);
                        best = std::max(best, *std::max_element(hist.begin(), hist.end()));
                    }
                }
                image += distinct / 65536.0;
                dp += best / 65536.0;
                coll += best0 / 65536.0;
            }
            std::fprintf(csv, "%s,%d,%d,%.4f,%.6f,%.6f\n", name(c), b, keys, image / keys, dp / keys, coll / keys);
            std::fflush(csv);
        }
    std::fclose(csv);
}

int main() {
    check_correctness();
    avalanche();
    std::printf("avalanche: done\n");
    sac();
    std::printf("sac: done\n");
    collisions();
    std::printf("collisions: done\n");
    differential();
    std::printf("differential: done\n");
}
