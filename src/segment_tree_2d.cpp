#include "segment_tree_2d.hpp"

#include <stdexcept>

// ---------------------------------------------------------------------------
// Constructor / clear
// ---------------------------------------------------------------------------

SegTree2D::SegTree2D(int rows, int cols)
    : rows_(rows), cols_(cols) {
    if (rows <= 0 || cols <= 0) {
        throw std::invalid_argument("SegTree2D: rows and cols must be positive");
    }
    outerSize_ = 4 * rows_;
    // Allocate outer nodes but don't initialise inner trees yet (lazy).
    inner_.resize(outerSize_);
}

void SegTree2D::clear() {
    for (auto& tree : inner_) {
        std::fill(tree.begin(), tree.end(), 0);
    }
}

// ---------------------------------------------------------------------------
// Public interface
// ---------------------------------------------------------------------------

void SegTree2D::update(int r, int c, int val) {
    if (r < 0 || r >= rows_ || c < 0 || c >= cols_) {
        throw std::out_of_range("SegTree2D::update: index out of range");
    }
    outerUpdate(1, 0, rows_ - 1, r, c, val);
}

int SegTree2D::query(int r1, int c1, int r2, int c2) const {
    if (r1 > r2 || c1 > c2) return 0;
    r1 = std::max(r1, 0);  c1 = std::max(c1, 0);
    r2 = std::min(r2, rows_ - 1);  c2 = std::min(c2, cols_ - 1);
    if (r1 > r2 || c1 > c2) return 0;
    return outerQuery(1, 0, rows_ - 1, r1, r2, c1, c2);
}

// ---------------------------------------------------------------------------
// Inner (column) segment tree helpers
// ---------------------------------------------------------------------------

void SegTree2D::innerUpdate(std::vector<int>& tree, int node, int lo, int hi,
                             int c, int val) {
    if (lo == hi) {
        tree[node] = std::max(tree[node], val);
        return;
    }
    int mid = (lo + hi) / 2;
    if (c <= mid) {
        innerUpdate(tree, 2 * node, lo, mid, c, val);
    } else {
        innerUpdate(tree, 2 * node + 1, mid + 1, hi, c, val);
    }
    tree[node] = std::max(tree[2 * node], tree[2 * node + 1]);
}

int SegTree2D::innerQuery(const std::vector<int>& tree, int node, int lo, int hi,
                           int c1, int c2) const {
    if (tree.empty()) return 0;
    if (c1 > hi || c2 < lo) return 0;
    if (c1 <= lo && hi <= c2) return tree[node];
    int mid = (lo + hi) / 2;
    return std::max(
        innerQuery(tree, 2 * node,     lo,      mid, c1, c2),
        innerQuery(tree, 2 * node + 1, mid + 1, hi,  c1, c2)
    );
}

// ---------------------------------------------------------------------------
// Outer (row) segment tree helpers
// ---------------------------------------------------------------------------

void SegTree2D::outerUpdate(int node, int lo, int hi, int r, int c, int val) {
    // Ensure the inner tree for this outer node is allocated
    if (inner_[node].empty()) {
        inner_[node].assign(innerSize(), 0);
    }
    innerUpdate(inner_[node], 1, 0, cols_ - 1, c, val);

    if (lo == hi) return;
    int mid = (lo + hi) / 2;
    if (r <= mid) {
        outerUpdate(2 * node, lo, mid, r, c, val);
    } else {
        outerUpdate(2 * node + 1, mid + 1, hi, r, c, val);
    }
}

int SegTree2D::outerQuery(int node, int lo, int hi,
                           int r1, int r2, int c1, int c2) const {
    if (inner_[node].empty()) return 0;
    if (r1 > hi || r2 < lo) return 0;
    if (r1 <= lo && hi <= r2) {
        return innerQuery(inner_[node], 1, 0, cols_ - 1, c1, c2);
    }
    int mid = (lo + hi) / 2;
    return std::max(
        outerQuery(2 * node,     lo,      mid, r1, r2, c1, c2),
        outerQuery(2 * node + 1, mid + 1, hi,  r1, r2, c1, c2)
    );
}
