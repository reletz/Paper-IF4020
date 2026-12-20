#pragma once

#include <array>
#include <cstdint>

enum class Core { SP, SPSP, SD1, SD2 };

struct Variant {
    Core core;
    int bits;
};

inline uint8_t gmul(uint8_t a, uint8_t b) {
    uint8_t p = 0;
    while (b) {
        if (b & 1) p ^= a;
        a = static_cast<uint8_t>((a << 1) ^ ((a & 0x80) ? 0x1B : 0));
        b >>= 1;
    }
    return p;
}

inline std::array<uint8_t, 256> make_sbox() {
    std::array<uint8_t, 256> s{};
    for (int x = 0; x < 256; x++) {
        uint8_t inv = 0;
        for (int y = 1; y < 256; y++)
            if (gmul(static_cast<uint8_t>(x), static_cast<uint8_t>(y)) == 1) inv = static_cast<uint8_t>(y);
        uint8_t r = 0x63;
        for (int i = 0; i < 5; i++) r ^= static_cast<uint8_t>((inv << i) | (inv >> (8 - i)));
        s[x] = r;
    }
    return s;
}

inline const std::array<uint8_t, 256> SBOX = make_sbox();

inline std::array<uint8_t, 256> make_quantizer(int bits) {
    std::array<uint8_t, 256> q{};
    for (int v = 0; v < 256; v++) q[v] = SBOX[SBOX[v] >> (8 - bits)];
    return q;
}

inline uint64_t transpose8(uint64_t x) {
    uint64_t t = (x ^ (x >> 7)) & 0x00AA00AA00AA00AAULL;
    x ^= t ^ (t << 7);
    t = (x ^ (x >> 14)) & 0x0000CCCC0000CCCCULL;
    x ^= t ^ (t << 14);
    t = (x ^ (x >> 28)) & 0x00000000F0F0F0F0ULL;
    x ^= t ^ (t << 28);
    return x;
}

inline uint8_t byte_of(uint64_t x, int i) { return static_cast<uint8_t>(x >> (8 * i)); }

struct RoundF {
    Core core;
    std::array<uint8_t, 256> q;

    explicit RoundF(Variant v) : core(v.core), q(make_quantizer(v.bits)) {}

    uint64_t substitute(uint64_t x, uint64_t k) const {
        uint64_t out = 0;
        for (int i = 0; i < 8; i++)
            out |= static_cast<uint64_t>(q[static_cast<uint8_t>(byte_of(x, i) ^ byte_of(k, i))]) << (8 * i);
        return out;
    }

    uint64_t loop(uint64_t x, uint64_t k, int passes) const {
        uint8_t v = 0, y = 0;
        uint64_t out = 0;
        for (int p = 0; p < passes; p++)
            for (int i = 0; i < 8; i++) {
                v = static_cast<uint8_t>(v + byte_of(x, i) - y);
                y = q[static_cast<uint8_t>(v ^ byte_of(k, i))];
                if (p == passes - 1) out |= static_cast<uint64_t>(y) << (8 * i);
            }
        return out;
    }

    uint64_t operator()(uint64_t x, uint64_t k) const {
        switch (core) {
            case Core::SP: return transpose8(substitute(x, k));
            case Core::SPSP: return transpose8(substitute(transpose8(substitute(x, k)), k));
            case Core::SD1: return transpose8(loop(x, k, 1));
            case Core::SD2: return transpose8(loop(x, k, 2));
        }
        return 0;
    }
};

constexpr int ROUNDS = 16;

struct Block {
    uint64_t l, r;
};

using RoundKeys = std::array<uint64_t, ROUNDS>;

inline RoundKeys expand_key(Block key) {
    RoundKeys rk{};
    uint64_t a = key.l, b = key.r;
    for (int i = 0; i < ROUNDS; i++) {
        uint64_t c = a + 0x9E3779B97F4A7C15ULL * static_cast<uint64_t>(i + 1);
        uint64_t s = 0;
        for (int j = 0; j < 8; j++) s |= static_cast<uint64_t>(SBOX[byte_of(c, j)]) << (8 * j);
        rk[i] = b ^ transpose8(s);
        a = b;
        b = rk[i];
    }
    return rk;
}

inline Block encrypt(const RoundF& f, const RoundKeys& rk, Block p, int rounds = ROUNDS) {
    for (int i = 0; i < rounds; i++) {
        uint64_t t = p.l ^ f(p.r, rk[i]);
        p.l = p.r;
        p.r = t;
    }
    return {p.r, p.l};
}

inline Block decrypt(const RoundF& f, const RoundKeys& rk, Block c, int rounds = ROUNDS) {
    for (int i = rounds - 1; i >= 0; i--) {
        uint64_t t = c.l ^ f(c.r, rk[i]);
        c.l = c.r;
        c.r = t;
    }
    return {c.r, c.l};
}
