#include "phase1_detector.hpp"

#include <algorithm>
#include <unordered_set>
#include <cmath>
#include <map>
#include <iostream>
#include <iomanip>
#include <sstream>

// ---------------------------------------------------------------------------
// submission.hpp pretty-printer (lives here to avoid a separate .cpp for it)
// ---------------------------------------------------------------------------

#include "submission.hpp"

void PlagiarismReport::print(std::ostream& out) const {
    out << "=== Plagiarism Report ===\n"
        << "  Submission pair : " << sub1_id << " vs " << sub2_id << "\n"
        << "  Jaccard score   : " << std::fixed << std::setprecision(4) << jaccard_score << "\n"
        << "  LCS score       : " << std::fixed << std::setprecision(4) << lcs_score << "\n"
        << "  Combined score  : " << std::fixed << std::setprecision(4) << similarity_score << "\n"
        << "  Classification  : " << plagiarismTypeName(type) << "\n"
        << "  Matched regions : " << matched_regions.size() << " window(s)\n";

    if (!matched_regions.empty()) {
        out << "  Sample matches  : ";
        int shown = 0;
        for (auto& [a, b] : matched_regions) {
            if (shown++ >= 5) { out << " ..."; break; }
            out << "[" << a << "," << b << "] ";
        }
        out << "\n";
    }
    out << "=========================\n";
}

// ---------------------------------------------------------------------------
// Phase1Detector::compare
// ---------------------------------------------------------------------------

PlagiarismReport Phase1Detector::compare(const Submission& s1, const Submission& s2) {
    PlagiarismReport report;
    report.sub1_id = s1.id;
    report.sub2_id = s2.id;

    // Fast pre-filter: Jaccard on fingerprint sets
    double jac = jaccardSimilarity(s1, s2);
    report.jaccard_score = jac;

    // Collect matching blocks across all window sizes
    std::vector<MatchedRegion> allRegions;
    for (int w = MIN_WINDOW; w <= MAX_WINDOW; ++w) {
        auto blocks = findMatchingBlocks(s1.tokens, s2.tokens, w);
        for (auto& b : blocks) {
            allRegions.push_back(b);
        }
    }

    // Deduplicate regions
    std::sort(allRegions.begin(), allRegions.end());
    allRegions.erase(std::unique(allRegions.begin(), allRegions.end()), allRegions.end());
    report.matched_regions = allRegions;

    // 2D segment tree: score diagonal blocks
    int n = static_cast<int>(s1.tokens.size());
    int m = static_cast<int>(s2.tokens.size());

    int maxBlockScore = 0;
    if (!allRegions.empty() && n > 0 && m > 0) {
        // Cap tree size to avoid excessive memory on very long documents
        int treeN = std::min(n, 4096);
        int treeM = std::min(m, 4096);
        SegTree2D tree(treeN, treeM);
        maxBlockScore = scoreDiagonalBlocks(allRegions, tree);
    }

    // LCS similarity
    double lcs = computeLCSSimilarity(s1.tokens, s2.tokens);
    report.lcs_score = lcs;

    // Combine signals:
    //   - Jaccard fingerprint overlap reflects local n-gram similarity
    //   - LCS reflects global ordering preservation
    //   - Block score rewards long contiguous matches
    double blockNorm = 0.0;
    int smaller = std::min(n, m);
    if (smaller > 0) {
        blockNorm = static_cast<double>(maxBlockScore) / static_cast<double>(smaller);
    }

    // Weighted combination.
    // LCS captures structural/semantic similarity well even across paraphrased
    // text, so we weight it most heavily.  Jaccard on n-gram fingerprints is
    // highly sensitive to verbatim copying and is weighted accordingly.
    // The block density term rewards long contiguous verbatim blocks.
    double combined = 0.60 * lcs + 0.25 * jac + 0.15 * std::min(blockNorm, 1.0);
    report.similarity_score = std::min(combined, 1.0);

    report.type = classify(report.similarity_score,
                           static_cast<int>(allRegions.size()),
                           smaller);

    return report;
}

// ---------------------------------------------------------------------------
// jaccardSimilarity
// ---------------------------------------------------------------------------

double Phase1Detector::jaccardSimilarity(const Submission& s1, const Submission& s2) {
    if (s1.fingerprints.empty() && s2.fingerprints.empty()) return 1.0;
    if (s1.fingerprints.empty() || s2.fingerprints.empty()) return 0.0;

    // Iterate over the smaller set and count intersection
    const auto& smaller = (s1.fingerprints.size() <= s2.fingerprints.size())
                          ? s1.fingerprints : s2.fingerprints;
    const auto& larger  = (s1.fingerprints.size() <= s2.fingerprints.size())
                          ? s2.fingerprints : s1.fingerprints;

    int intersect = 0;
    for (size_t h : smaller) {
        if (larger.count(h)) ++intersect;
    }

    int unionSize = static_cast<int>(s1.fingerprints.size() + s2.fingerprints.size()) - intersect;
    if (unionSize == 0) return 1.0;
    return static_cast<double>(intersect) / static_cast<double>(unionSize);
}

// ---------------------------------------------------------------------------
// computeLCSSimilarity  (space-optimised two-row DP)
// ---------------------------------------------------------------------------

double Phase1Detector::computeLCSSimilarity(const std::vector<std::string>& t1,
                                             const std::vector<std::string>& t2) {
    if (t1.empty() || t2.empty()) return 0.0;

    // Ensure t1 is the shorter sequence (saves memory)
    const auto* a = &t1;
    const auto* b = &t2;
    if (t1.size() > t2.size()) std::swap(a, b);

    int na = static_cast<int>(a->size());
    int nb = static_cast<int>(b->size());

    // Cap to avoid O(N^2) blowup on very large docs; sample uniformly if needed
    constexpr int MAX_TOKENS = 1024;
    std::vector<std::string> sa, sb;

    auto sample = [](const std::vector<std::string>& src, int limit) {
        std::vector<std::string> out;
        if (static_cast<int>(src.size()) <= limit) return src;
        double step = static_cast<double>(src.size()) / limit;
        for (int i = 0; i < limit; ++i) {
            out.push_back(src[static_cast<int>(i * step)]);
        }
        return out;
    };

    if (na > MAX_TOKENS) { sa = sample(*a, MAX_TOKENS); a = &sa; na = MAX_TOKENS; }
    if (nb > MAX_TOKENS) { sb = sample(*b, MAX_TOKENS); b = &sb; nb = MAX_TOKENS; }

    std::vector<int> prev(na + 1, 0), curr(na + 1, 0);

    for (int j = 1; j <= nb; ++j) {
        for (int i = 1; i <= na; ++i) {
            if ((*a)[i - 1] == (*b)[j - 1]) {
                curr[i] = prev[i - 1] + 1;
            } else {
                curr[i] = std::max(prev[i], curr[i - 1]);
            }
        }
        std::swap(prev, curr);
        std::fill(curr.begin(), curr.end(), 0);
    }

    int lcsLen = prev[na];
    int maxLen = std::max(static_cast<int>(t1.size()), static_cast<int>(t2.size()));
    return static_cast<double>(lcsLen) / static_cast<double>(maxLen);
}

// ---------------------------------------------------------------------------
// findMatchingBlocks
// ---------------------------------------------------------------------------

std::vector<MatchedRegion>
Phase1Detector::findMatchingBlocks(const std::vector<std::string>& t1,
                                    const std::vector<std::string>& t2,
                                    int windowSize) {
    std::vector<MatchedRegion> regions;

    RollingHash rh;
    auto map1 = rh.getWindowHashes(t1, windowSize);
    auto map2 = rh.getWindowHashes(t2, windowSize);

    // For each hash present in both maps, record all (pos1, pos2) pairs
    for (auto& [h, positions1] : map1) {
        auto it = map2.find(h);
        if (it == map2.end()) continue;

        const auto& positions2 = it->second;
        for (int p1 : positions1) {
            for (int p2 : positions2) {
                regions.emplace_back(p1, p2);
            }
        }
    }

    return regions;
}

// ---------------------------------------------------------------------------
// scoreDiagonalBlocks
// ---------------------------------------------------------------------------

int Phase1Detector::scoreDiagonalBlocks(const std::vector<MatchedRegion>& regions,
                                          SegTree2D& tree) {
    if (regions.empty()) return 0;

    int treeN = tree.rows();
    int treeM = tree.cols();

    // Group matches by diagonal index d = i - j  (shifted to be non-negative)
    // On a true diagonal all points satisfy i - j = constant.
    // We process each diagonal separately and count consecutive positions.

    // Build a map: diagonal -> sorted list of (i, j)
    std::map<int, std::vector<std::pair<int,int>>> diagonals;
    for (auto& [i, j] : regions) {
        int ci = std::min(i, treeN - 1);
        int cj = std::min(j, treeM - 1);
        diagonals[ci - cj].emplace_back(ci, cj);
    }

    int maxRun = 0;

    for (auto& [d, pts] : diagonals) {
        // Sort by i (equivalently by j, since i-j is constant)
        std::sort(pts.begin(), pts.end());

        int run = 1;
        for (int k = 1; k < static_cast<int>(pts.size()); ++k) {
            if (pts[k].first == pts[k-1].first + 1 &&
                pts[k].second == pts[k-1].second + 1) {
                ++run;
            } else {
                run = 1;
            }
            maxRun = std::max(maxRun, run);
        }
        if (!pts.empty()) maxRun = std::max(maxRun, run);

        // Update the 2D segment tree with a score for each match point
        for (auto& [ci, cj] : pts) {
            tree.update(ci, cj, 1);
        }
    }

    return maxRun;
}

// ---------------------------------------------------------------------------
// classify
// ---------------------------------------------------------------------------

PlagiarismType Phase1Detector::classify(double combinedScore,
                                         int    numFragments,
                                         int    smallerDocLen) {
    if (combinedScore >= THRESHOLD_GLOBAL) {
        return PlagiarismType::GLOBAL;
    }
    if (combinedScore >= THRESHOLD_PARAPHRASED) {
        return PlagiarismType::PARAPHRASED;
    }

    // Patchwork check: many distinct matching windows spread across both docs
    // even when the overall similarity is low.
    if (smallerDocLen > 0) {
        double fragRatio = static_cast<double>(numFragments)
                         / static_cast<double>(smallerDocLen);
        if (fragRatio >= PATCHWORK_FRAGMENT_RATIO && numFragments >= 5) {
            return PlagiarismType::PATCHWORK;
        }
    }

    return PlagiarismType::NONE;
}
