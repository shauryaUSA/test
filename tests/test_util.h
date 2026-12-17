// Minimal self-contained test harness shared by the C++ test programs.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <vector>

namespace tu {

using Bytes = std::vector<std::uint8_t>;

struct State {
    int checks = 0;
    int failures = 0;
    int current_failures = 0;
};
inline State& state() {
    static State s;
    return s;
}

struct TestCase {
    const char* name;
    void (*fn)();
};
inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> r;
    return r;
}
struct Registrar {
    Registrar(const char* name, void (*fn)()) { registry().push_back({name, fn}); }
};

inline std::string hex(const Bytes& b) {
    static const char* digits = "0123456789ABCDEF";
    std::string s;
    for (std::size_t i = 0; i < b.size(); ++i) {
        if (i != 0) s += ' ';
        s += digits[b[i] >> 4];
        s += digits[b[i] & 0x0F];
    }
    return s;
}

inline bool check(bool ok, const std::string& what, const char* file, int line) {
    ++state().checks;
    if (!ok) {
        ++state().failures;
        ++state().current_failures;
        std::printf("    CHECK FAILED %s:%d: %s\n", file, line, what.c_str());
    }
    return ok;
}

template <typename S>
inline bool check_status(S got, S want, const char* expr, const char* file, int line) {
    const bool ok = got == want;
    std::string what = std::string(expr) + " == " + to_string(want);
    if (!ok) what += " (got " + std::string(to_string(got)) + ")";
    return check(ok, what, file, line);
}

inline bool check_bytes(const Bytes& got, const Bytes& want, const char* expr, const char* file, int line) {
    const bool ok = got == want;
    std::string what = std::string(expr);
    if (!ok) what += "\n      got:  " + hex(got) + "\n      want: " + hex(want);
    return check(ok, what, file, line);
}

// Byte-building helpers for hand-written golden vectors.
inline Bytes cat(std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const Bytes& p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
}
inline Bytes zeros(std::size_t n) { return Bytes(n, 0); }

// Deterministic xorshift64* PRNG for fuzz loops (reproducible runs).
struct Rng {
    std::uint64_t s;
    explicit Rng(std::uint64_t seed) : s(seed) {}
    std::uint64_t next() {
        s ^= s >> 12;
        s ^= s << 25;
        s ^= s >> 27;
        return s * 0x2545F4914F6CDD1DULL;
    }
    std::size_t below(std::size_t n) { return next() % n; }
    std::uint8_t byte() { return static_cast<std::uint8_t>(next() >> 56); }
};

inline int run_all(const char* suite) {
    int failed_tests = 0;
    for (const TestCase& t : registry()) {
        state().current_failures = 0;
        t.fn();
        const bool ok = state().current_failures == 0;
        if (!ok) ++failed_tests;
        std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", t.name);
    }
    std::printf("%s: %zu tests, %d checks, %d failed checks, %d failed tests\n", suite, registry().size(),
                state().checks, state().failures, failed_tests);
    return failed_tests == 0 && !registry().empty() ? 0 : 1;
}

}  // namespace tu

#define TEST(name)                                         \
    static void name();                                    \
    static const ::tu::Registrar name##_registrar(#name, &name); \
    static void name()

#define CHECK(cond) ::tu::check((cond), #cond, __FILE__, __LINE__)
#define CHECK_STATUS(expr, want) ::tu::check_status((expr), (want), #expr, __FILE__, __LINE__)
#define CHECK_BYTES(got, want) ::tu::check_bytes((got), (want), #got " == " #want, __FILE__, __LINE__)
