#pragma once

#include <string>
#include <vector>
#include <unordered_set>
#include <utility>
#include <cstddef>
#include <ostream>

// ---------------------------------------------------------------------------
// PlagiarismType
// ---------------------------------------------------------------------------

/**
 * Coarse classification of detected plagiarism.
 *
 *   NONE        - Submissions are sufficiently different.
 *   GLOBAL      - High overall similarity (verbatim or near-verbatim copy).
 *   PARAPHRASED - Moderate similarity; likely reworded but structurally similar.
 *   PATCHWORK   - Low-to-moderate overall similarity but many short, scattered
 *                 matching fragments spread across both documents.
 */
enum class PlagiarismType {
    NONE,
    GLOBAL,
    PARAPHRASED,
    PATCHWORK
};

/** Human-readable label for a PlagiarismType value. */
inline const char* plagiarismTypeName(PlagiarismType t) {
    switch (t) {
        case PlagiarismType::NONE:        return "NONE";
        case PlagiarismType::GLOBAL:      return "GLOBAL";
        case PlagiarismType::PARAPHRASED: return "PARAPHRASED";
        case PlagiarismType::PATCHWORK:   return "PATCHWORK";
    }
    return "UNKNOWN";
}

// ---------------------------------------------------------------------------
// Submission
// ---------------------------------------------------------------------------

/**
 * Represents a single submitted document.
 *
 * Fields populated by the loader:
 *   id           - Unique integer identifier assigned at load time.
 *   filename     - Path or basename of the source file.
 *   content      - Raw text content.
 *   tokens       - Word-level tokens produced by RollingHash::tokenize().
 *   fingerprints - Set of n-gram hashes used for fast Jaccard pre-filtering.
 */
struct Submission {
    int         id{-1};
    std::string filename;
    std::string content;

    std::vector<std::string>     tokens;
    std::unordered_set<size_t>   fingerprints;

    /** True if the submission has been fully populated (tokens + fingerprints). */
    bool isReady() const {
        return id >= 0 && !tokens.empty();
    }
};

// ---------------------------------------------------------------------------
// MatchedRegion
// ---------------------------------------------------------------------------

/**
 * A pair of token positions (pos_in_doc1, pos_in_doc2) marking the start of a
 * matching block.  The length of the block is implicit (determined by the
 * window size used during detection).
 */
using MatchedRegion = std::pair<int, int>;

// ---------------------------------------------------------------------------
// PlagiarismReport
// ---------------------------------------------------------------------------

/**
 * Result produced by Phase1Detector for a single pair of submissions.
 */
struct PlagiarismReport {
    int  sub1_id{-1};
    int  sub2_id{-1};

    double          similarity_score{0.0};  ///< Normalised score in [0, 1].
    PlagiarismType  type{PlagiarismType::NONE};

    /** Token-position pairs where matching n-gram windows were found. */
    std::vector<MatchedRegion> matched_regions;

    /** Jaccard similarity on fingerprint sets (fast pre-filter metric). */
    double jaccard_score{0.0};

    /** LCS-based similarity over full token sequences. */
    double lcs_score{0.0};

    /** Pretty-print this report to the given stream. */
    void print(std::ostream& out) const;
};
