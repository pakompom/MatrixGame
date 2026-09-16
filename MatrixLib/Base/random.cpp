#include "random.hpp"
#include <algorithm>
#include <cmath>

namespace MatrixRandom {
namespace { Generator game; }
int Generator::next() noexcept {
    // The 32-bit recurrence and output bits used by the original Windows CRT.
    // See the Microsoft UCRT stdlib/rand.cpp implementation.
    state_ = state_ * 214013u + 2531011u;
    return static_cast<int>((state_ >> 16) & maximum);
}
void seed(unsigned int value) { game.seed(value); }
int Rnd() { return game.next(); }
double RndFloat() { return double(Rnd()) / Generator::maximum; }
int Rnd(int first, int last) {
    const std::int64_t low = std::min(first, last), high = std::max(first, last);
    return static_cast<int>(low + Rnd() % (high - low + 1));
}
double RndFloat(double first, double last) { return first + RndFloat() * (last - first); }
}

namespace {
double legacyRange(double from, double to) {
    // Preserve the existing RND scaling/order and one draw per invocation.
    return double(MatrixRandom::Rnd()) * (1.0 / MatrixRandom::Generator::maximum) * std::abs(to - from) + from;
}
}
double RND(int from, int to) { return legacyRange(from, to); }
float FRND(int x) { return static_cast<float>(legacyRange(0, x)); }
float FSRND(int x) { return static_cast<float>(legacyRange(0, 2.0 * x) - x); }
int IRND(int n) {
    // Historically RND's int argument truncated (n - .55) to n - 1.
    // Keep that sampling behavior while avoiding invalid float-to-int casts.
    return static_cast<int>(std::round(legacyRange(0, n > 0 ? double(n) - 1 : 0)));
}
