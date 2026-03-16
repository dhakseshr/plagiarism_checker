#include "rolling_hash.hpp"

#include <cctype>
#include <algorithm>
#include <sstream>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Constructor
// ---------------------------------------------------------------------------

RollingHash::RollingHash() {
    // Powers are computed lazily on first use.
}

// ---------------------------------------------------------------------------
// Power table initialisation
// ---------------------------------------------------------------------------

void RollingHash::initPowers() const {
    if (powsReady_) return;
    pow1_[0] = 1;
    pow2_[0] = 1;
    for (int i = 1; i < MAX_POW; ++i) {
        pow1_[i] = (pow1_[i - 1] * BASE1) % MOD1;
        pow2_[i] = (pow2_[i - 1] * BASE2) % MOD2;
    }
    powsReady_ = true;
}

// ---------------------------------------------------------------------------
// computeHash  (whole-string, stateless)
// ---------------------------------------------------------------------------

size_t RollingHash::computeHash(const std::string& text) const {
    initPowers();
    uint64_t h1 = 0, h2 = 0;
    for (unsigned char c : text) {
        h1 = (h1 * BASE1 + c) % MOD1;
        h2 = (h2 * BASE2 + c) % MOD2;
    }
    return combine(h1, h2);
}

// ---------------------------------------------------------------------------
// Sliding window (character level)
// ---------------------------------------------------------------------------

void RollingHash::resetWindow() {
    h1_ = 0;
    h2_ = 0;
}

void RollingHash::seedWindow(const std::string& init) {
    initPowers();
    h1_ = 0;
    h2_ = 0;
    for (unsigned char c : init) {
        h1_ = (h1_ * BASE1 + c) % MOD1;
        h2_ = (h2_ * BASE2 + c) % MOD2;
    }
}

void RollingHash::slideWindow(char add, char remove, int len) {
    initPowers();
    if (len <= 0 || len >= MAX_POW) {
        throw std::out_of_range("RollingHash::slideWindow: window length out of range");
    }
    // h = h * BASE - remove * BASE^len + add   (mod MOD)
    uint64_t ua = static_cast<unsigned char>(add);
    uint64_t ur = static_cast<unsigned char>(remove);

    h1_ = (h1_ * BASE1 % MOD1 + MOD1 - ur * pow1_[len] % MOD1 + ua) % MOD1;
    h2_ = (h2_ * BASE2 % MOD2 + MOD2 - ur * pow2_[len] % MOD2 + ua) % MOD2;
}

size_t RollingHash::currentHash() const {
    return combine(h1_, h2_);
}

// ---------------------------------------------------------------------------
// getWindowHashes  (token level)
// ---------------------------------------------------------------------------

std::unordered_map<size_t, std::vector<int>>
RollingHash::getWindowHashes(const std::vector<std::string>& tokens,
                              int windowSize) const {
    std::unordered_map<size_t, std::vector<int>> result;

    int n = static_cast<int>(tokens.size());
    if (windowSize <= 0 || windowSize > n) {
        return result;
    }

    initPowers();

    // We hash each token as its own string and then combine window hashes
    // using a simple polynomial over per-token hashes.  This avoids the
    // boundary ambiguity that arises when concatenating variable-length tokens.

    // Pre-compute per-token hashes
    std::vector<uint64_t> th1(n), th2(n);
    for (int i = 0; i < n; ++i) {
        uint64_t a = 0, b = 0;
        for (unsigned char c : tokens[i]) {
            a = (a * BASE1 + c) % MOD1;
            b = (b * BASE2 + c) % MOD2;
        }
        th1[i] = a;
        th2[i] = b;
    }

    // Compute prefix polynomial hashes over per-token hashes using a
    // secondary polynomial (base = WINDOW_BASE).
    //
    // We re-use the same BASE constants for the outer polynomial.  The
    // inner and outer bases are both prime, so collision probability stays low.
    //
    // prefix1[i] = th1[0]*BASE1^(i-1) + th1[1]*BASE1^(i-2) + ... + th1[i-1]
    //   (standard prefix-hash trick, 1-indexed for convenience)

    constexpr uint64_t WBASE1 = 100003ULL;
    constexpr uint64_t WBASE2 = 100019ULL;

    std::vector<uint64_t> pre1(n + 1, 0), pre2(n + 1, 0);
    std::vector<uint64_t> wp1(n + 1, 1), wp2(n + 1, 1); // WBASE^i
    for (int i = 0; i < n; ++i) {
        pre1[i + 1] = (pre1[i] * WBASE1 % MOD1 + th1[i]) % MOD1;
        pre2[i + 1] = (pre2[i] * WBASE2 % MOD2 + th2[i]) % MOD2;
        wp1[i + 1]  = wp1[i] * WBASE1 % MOD1;
        wp2[i + 1]  = wp2[i] * WBASE2 % MOD2;
    }

    // Extract window hashes using the prefix-hash subtraction formula
    for (int i = 0; i + windowSize <= n; ++i) {
        int j = i + windowSize; // exclusive end
        uint64_t wh1 = (pre1[j] - pre1[i] * wp1[windowSize] % MOD1 + MOD1 * 2) % MOD1;
        uint64_t wh2 = (pre2[j] - pre2[i] * wp2[windowSize] % MOD2 + MOD2 * 2) % MOD2;
        size_t   h   = combine(wh1, wh2);
        result[h].push_back(i);
    }

    return result;
}

// ---------------------------------------------------------------------------
// tokenize
// ---------------------------------------------------------------------------

std::vector<std::string> RollingHash::tokenize(const std::string& text) {
    std::vector<std::string> tokens;
    std::string current;

    for (unsigned char c : text) {
        if (std::isalnum(c) || c == '_' || c == '\'') {
            // Apostrophes within words are kept (e.g., "don't")
            current += static_cast<char>(std::tolower(c));
        } else {
            if (!current.empty()) {
                tokens.push_back(std::move(current));
                current.clear();
            }
        }
    }
    if (!current.empty()) {
        tokens.push_back(std::move(current));
    }
    return tokens;
}
