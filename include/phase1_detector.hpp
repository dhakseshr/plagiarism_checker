#pragma once

#include "submission.hpp"
#include "rolling_hash.hpp"
#include "segment_tree_2d.hpp"

#include <vector>
#include <utility>

/**
 * Phase1Detector - Detailed pairwise plagiarism comparison.
 *
 * Algorithm overview
 * ------------------
 * 1. Rolling-hash fingerprinting (Rabin-Karp) with a configurable window size
 *    identifies candidate matching n-gram windows between the two submissions.
 *
 * 2. A 2-D segment tree accumulates match scores at position pairs (i, j).
 *    Contiguous diagonal runs of matches correspond to verbatim or near-verbatim
 *    copied blocks.  A range-max query finds the densest matching region.
 *
 * 3. LCS-based dynamic programming over the full token sequences produces a
 *    normalised similarity score that is robust to small insertions/deletions.
 *
 * 4. The three signals (hash overlap, block density, LCS similarity) are
 *    combined into a single score and mapped to a PlagiarismType:
 *      >  0.80  → GLOBAL
 *      0.40–0.80 → PARAPHRASED
 *      < 0.40   → check for fragmented patchwork pattern → PATCHWORK or NONE
 *
 * Complexity
 * ----------
 *   Hash step : O(N * W)  where N = |tokens|, W = window size
 *   LCS step  : O(N * M)  where M = |tokens of other doc|
 *   2D segtree: O(K log N log M)  where K = number of matching windows
 */
class Phase1Detector {
public:
    /** Window sizes used for n-gram hashing (tokens). */
    static constexpr int MIN_WINDOW = 5;
    static constexpr int MAX_WINDOW = 10;

    /** Similarity thresholds for classification. */
    static constexpr double THRESHOLD_GLOBAL      = 0.75;
    static constexpr double THRESHOLD_PARAPHRASED = 0.35;

    /**
     * Minimum number of distinct matching hash windows (relative to the
     * smaller document) for a patchwork flag to be raised.
     */
    static constexpr double PATCHWORK_FRAGMENT_RATIO = 0.15;

    Phase1Detector() = default;

    /**
     * Compare two submissions and return a detailed PlagiarismReport.
     * Both submissions must have their `tokens` and `fingerprints` fields
     * populated (i.e., isReady() == true).
     */
    PlagiarismReport compare(const Submission& s1, const Submission& s2);

private:
    // -----------------------------------------------------------------------
    // Sub-routines
    // -----------------------------------------------------------------------

    /**
     * Jaccard similarity on the pre-computed fingerprint sets.
     * Fast O(N) pre-filter; if the result is below a low threshold the full
     * analysis is skipped.
     */
    static double jaccardSimilarity(const Submission& s1, const Submission& s2);

    /**
     * LCS-based similarity over the token sequences of s1 and s2.
     * Returns a value in [0, 1] normalised by the length of the longer sequence.
     * Uses the space-optimised two-row DP to keep memory at O(min(N,M)).
     */
    static double computeLCSSimilarity(const std::vector<std::string>& t1,
                                       const std::vector<std::string>& t2);

    /**
     * Find all (pos_in_s1, pos_in_s2) pairs where a matching n-gram window
     * of exactly `windowSize` tokens starts.
     */
    static std::vector<MatchedRegion>
    findMatchingBlocks(const std::vector<std::string>& t1,
                       const std::vector<std::string>& t2,
                       int windowSize);

    /**
     * Accumulate matching blocks in the 2-D segment tree and return the
     * maximum contiguous diagonal block score (i.e., the length of the
     * longest matching run found in any diagonal).
     */
    static int scoreDiagonalBlocks(const std::vector<MatchedRegion>& regions,
                                   SegTree2D& tree);

    /**
     * Classify the plagiarism type from the combined similarity score and the
     * number of distinct fragment regions.
     */
    static PlagiarismType classify(double combinedScore,
                                   int    numFragments,
                                   int    smallerDocLen);
};
