#ifndef RNG_H
#define RNG_H

#include <cstdint>

// Small, fast, per-thread random number generator (PCG32, O'Neill 2014).
// Every pixel sample gets its own deterministic stream, so images are
// reproducible independent of thread count / scheduling.
class Rng {
public:
    explicit Rng(uint64_t seed = 0x853c49e6748fea9bULL, uint64_t stream = 0xda3e39cb94b95bdbULL) {
        state_ = 0u;
        inc_ = (stream << 1u) | 1u;
        next_u32();
        state_ += seed;
        next_u32();
    }

    uint32_t next_u32() {
        uint64_t old = state_;
        state_ = old * 6364136223846793005ULL + inc_;
        uint32_t xorshifted = static_cast<uint32_t>(((old >> 18u) ^ old) >> 27u);
        uint32_t rot = static_cast<uint32_t>(old >> 59u);
        return (xorshifted >> rot) | (xorshifted << ((~rot + 1u) & 31u));
    }

    // Uniform double in [0, 1).
    double uniform() {
        // 53 random bits from two draws.
        uint64_t a = next_u32() >> 5;   // 27 bits
        uint64_t b = next_u32() >> 6;   // 26 bits
        return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
    }
    double uniform(double lo, double hi) { return lo + (hi - lo) * uniform(); }

private:
    uint64_t state_;
    uint64_t inc_;
};

// SplitMix64 hash, used to derive per-pixel / per-sample seeds.
inline uint64_t hash64(uint64_t x) {
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

#endif // RNG_H
