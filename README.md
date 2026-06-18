Name: R Dhaksesh

# Plagiarism Checker

A two-phase C++ plagiarism detection system using rolling hash, dynamic programming, 2D segment trees, and multithreading to detect global, paraphrased, and patchwork plagiarism patterns.

## Features

- **Phase 1** — Pairwise comparison of two submissions using:
  - Double rolling hash (Rabin-Karp) for n-gram fingerprinting
  - 2D segment tree for locating largest verbatim matching blocks
  - LCS dynamic programming for overall similarity scoring
  - Combined score with GLOBAL / PARAPHRASED / PATCHWORK classification

- **Phase 2** — Large-scale detection across many submissions using:
  - Thread pool (`std::thread`, `std::mutex`, `std::condition_variable`, `std::queue`)
  - Jaccard pre-filter on fingerprint sets to skip unrelated pairs
  - Full Phase 1 analysis for candidate pairs

## Build

```bash
mkdir build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j$(nproc)
```

Requires: GCC ≥ 9, CMake ≥ 3.14, C++17, pthreads.

## Usage

### Phase 1 — Compare two files
```bash
./plagiarism_checker --phase1 samples/sub1.txt samples/sub2.txt
```

Output:
```
=== Phase 1 Plagiarism Report ===
Submission 1 : samples/sub1.txt
Submission 2 : samples/sub2.txt
Similarity   : 0.362
Type         : PARAPHRASED
Matched blocks: 3
```

### Phase 2 — Scan a directory
```bash
./plagiarism_checker --phase2 samples/
```

Output:
```
=== Phase 2 Plagiarism Report ===
Threads      : 4
Submissions  : 5
Pairs checked: 10

[PARAPHRASED] sub1.txt vs sub2.txt  score=0.362
[PARAPHRASED] sub1.txt vs sub3.txt  score=0.420
```

## Architecture

```
include/
  rolling_hash.hpp      — Double polynomial hash, tokenizer, window extraction
  segment_tree_2d.hpp   — 2D range-max segment tree (lazy inner allocation)
  submission.hpp        — Submission, PlagiarismReport, PlagiarismType types
  phase1_detector.hpp   — Two-submission comparison pipeline
  phase2_detector.hpp   — Thread-pool-based multi-submission scanner

src/
  rolling_hash.cpp
  segment_tree_2d.cpp
  phase1_detector.cpp
  phase2_detector.cpp
  main.cpp              — CLI entry point
```

### Scoring

| Component | Weight | Description |
|-----------|--------|-------------|
| LCS ratio | 60%    | Longest common subsequence over token sequences |
| Jaccard   | 25%    | Fingerprint set intersection / union |
| Block norm| 15%    | Largest verbatim block length / min(len1, len2) |

### Classification thresholds

| Score range | Fragment ratio | Type       |
|-------------|---------------|------------|
| ≥ 0.75      | any           | GLOBAL     |
| 0.35 – 0.75 | any           | PARAPHRASED|
| < 0.35      | ≥ 15%         | PATCHWORK  |
| < 0.35      | < 15%         | NONE       |

## STL Containers Used

- `std::unordered_map<size_t, std::vector<int>>` — hash → position index in rolling hash
- `std::unordered_set<size_t>` — submission fingerprint sets for Jaccard
- `std::queue<std::pair<int,int>>` — thread pool job queue
- `std::vector<std::vector<int>>` — 2D DP table for LCS

## License

MIT
