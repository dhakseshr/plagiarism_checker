#pragma once

#include <vector>
#include <algorithm>

/**
 * SegTree2D - 2-D segment tree supporting point updates and range-max queries.
 *
 * Dimensions are fixed at construction time (rows x cols).  Internally the
 * outer dimension is stored as a 1-D segment tree whose leaves are 1-D
 * segment trees over the column dimension ("segment tree of segment trees").
 *
 * Complexity:
 *   update  : O(log R * log C)
 *   query   : O(log R * log C)
 *   space   : O(R * C) in the worst case but typically much less for sparse
 *             updates because inner trees are allocated lazily on first touch.
 *
 * Used by Phase1Detector to locate the largest contiguous matching block
 * between two token sequences by storing a match score at position (i, j)
 * and querying rectangular sub-ranges.
 */
class SegTree2D {
public:
    /**
     * @param rows  Number of rows    (0 .. rows-1 valid)
     * @param cols  Number of columns (0 .. cols-1 valid)
     */
    SegTree2D(int rows, int cols);

    /**
     * Set the value at (r, c) to max(current value, val).
     * This is a "point update with max aggregation" semantics, which is the
     * natural operation for accumulating match scores.
     */
    void update(int r, int c, int val);

    /**
     * Query the maximum value in the rectangle [r1..r2] x [c1..c2] (inclusive).
     * Returns 0 if the rectangle is empty or no updates have touched it.
     */
    int query(int r1, int c1, int r2, int c2) const;

    /** Reset all stored values to zero. */
    void clear();

    int rows() const { return rows_; }
    int cols() const { return cols_; }

private:
    int rows_;
    int cols_;

    // Outer segment tree nodes: each node stores a 1-D segment tree (inner).
    // We allocate 4 * rows_ outer nodes.
    int outerSize_;
    std::vector<std::vector<int>> inner_; // inner_[outerNode] is a flat 1-D segtree

    // --- Outer tree helpers ---
    void outerUpdate(int node, int lo, int hi, int r, int c, int val);
    int  outerQuery (int node, int lo, int hi, int r1, int r2, int c1, int c2) const;

    // --- Inner (column) tree helpers ---
    void innerUpdate(std::vector<int>& tree, int node, int lo, int hi, int c, int val);
    int  innerQuery (const std::vector<int>& tree, int node, int lo, int hi,
                     int c1, int c2) const;

    int innerSize() const { return 4 * cols_; }
};
