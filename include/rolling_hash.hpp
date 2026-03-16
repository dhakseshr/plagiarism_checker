#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <cstdint>

/**
 * RollingHash - Rabin-Karp style double hashing for efficient n-gram fingerprinting.
 *
 * Uses two independent (base, mod) pairs to minimise collision probability.
 * The combined 64-bit hash is stored as a single size_t value composed from
 * the two 32-bit sub-hashes, giving collision probability ≈ 1/(M1*M2).
 */
class RollingHash {
public:
    // Polynomial bases and large prime moduli for double hashing
    static constexpr uint64_t BASE1 = 131;
    static constexpr uint64_t MOD1  = 1'000'000'007ULL;
    static constexpr uint64_t BASE2 = 137;
    static constexpr uint64_t MOD2  = 998'244'353ULL;

    RollingHash();

    /**
     * Compute the combined double-hash of an entire string (or token sequence
     * concatenated with spaces).
     */
    size_t computeHash(const std::string& text) const;

    /**
     * Slide the rolling window forward by one character.
     * @param add     New character entering the window at the right.
     * @param remove  Character leaving the window at the left.
     * @param len     Current window length (number of characters).
     *
     * Maintains internal state h1_ and h2_.  Call resetWindow() before
     * processing a new sequence.
     */
    void slideWindow(char add, char remove, int len);

    /** Reset sliding-window state. */
    void resetWindow();

    /** Read current combined sliding-window hash. */
    size_t currentHash() const;

    /**
     * Seed the sliding window with an initial string (character-level).
     * After this call, currentHash() reflects the hash of `init`.
     */
    void seedWindow(const std::string& init);

    /**
     * Compute hashes for all token-level windows of a given size.
     *
     * @param tokens      Pre-tokenised word list.
     * @param windowSize  Number of tokens per n-gram window.
     * @returns  Map from combined hash value → list of starting positions
     *           (0-based index into `tokens`).
     */
    std::unordered_map<size_t, std::vector<int>>
    getWindowHashes(const std::vector<std::string>& tokens, int windowSize) const;

    /**
     * Tokenise raw text: lowercase, split on whitespace and punctuation,
     * discard empty tokens.
     */
    static std::vector<std::string> tokenize(const std::string& text);

private:
    // Sliding-window state
    uint64_t h1_{0};
    uint64_t h2_{0};

    // Pre-computed power tables for BASE^k mod MOD (up to maxPow tokens)
    static constexpr int MAX_POW = 8192;
    mutable uint64_t pow1_[MAX_POW];
    mutable uint64_t pow2_[MAX_POW];
    mutable bool     powsReady_{false};

    void initPowers() const;

    /** Combine two 32-bit sub-hashes into one size_t. */
    static size_t combine(uint64_t a, uint64_t b) {
        return static_cast<size_t>((a << 32) ^ b);
    }
};
