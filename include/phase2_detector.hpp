#pragma once

#include "submission.hpp"
#include "phase1_detector.hpp"

#include <vector>
#include <unordered_map>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <ostream>
#include <functional>
#include <utility>

/**
 * Phase2Detector - Scalable all-pairs plagiarism detection via a thread pool.
 *
 * Workflow
 * --------
 * 1. Caller adds submissions with addSubmission().
 * 2. Caller invokes detectAll(), which:
 *    a. Enumerates all C(N,2) pairs.
 *    b. For each pair, computes Jaccard similarity on fingerprints as a fast
 *       pre-filter.  Pairs below JACCARD_PREFILTER_THRESHOLD skip full analysis.
 *    c. Remaining pairs are pushed as jobs onto a shared work queue.
 *    d. Worker threads (created in the constructor) each pull a job, run a
 *       Phase1Detector::compare(), and append the result to the shared output
 *       vector (protected by a mutex).
 *    e. detectAll() blocks until the queue is drained and all workers are idle,
 *       then returns the collected reports.
 *
 * Thread safety
 * -------------
 * addSubmission() is NOT thread-safe; call it from one thread before detectAll().
 * detectAll() is safe to call once and will block the caller until complete.
 * generateReport() may be called after detectAll() returns.
 *
 * Complexity
 * ----------
 *   Pre-filter : O(N^2 * F)  where F = average fingerprint-set size
 *   Full pairs : O(P * N * M)  where P = pairs that pass pre-filter,
 *                               N,M = token counts of each submission
 */
class Phase2Detector {
public:
    /**
     * Jaccard threshold below which a pair is skipped without full analysis.
     * Set low enough to catch paraphrased submissions (low n-gram overlap)
     * while still filtering completely unrelated documents.
     */
    static constexpr double JACCARD_PREFILTER_THRESHOLD = 0.02;

    /**
     * Construct a Phase2Detector with the given number of worker threads.
     * Workers are started immediately and block until work is available.
     */
    explicit Phase2Detector(int numThreads = 4);

    /** Destructor signals all workers to stop and joins them. */
    ~Phase2Detector();

    // Non-copyable, non-movable (owns threads)
    Phase2Detector(const Phase2Detector&)            = delete;
    Phase2Detector& operator=(const Phase2Detector&) = delete;

    /**
     * Add a submission.  Must be called before detectAll().
     * The submission's tokens and fingerprints must be populated.
     */
    void addSubmission(Submission s);

    /**
     * Run all-pairs comparison and return every report whose type != NONE.
     * Blocks until all work is complete.
     */
    std::vector<PlagiarismReport> detectAll();

    /**
     * Pretty-print all detected cases (type != NONE) to the given stream.
     * Must be called after detectAll().
     */
    void generateReport(std::ostream& out) const;

    /** Total number of submissions registered. */
    int submissionCount() const;

private:
    // -----------------------------------------------------------------------
    // Types
    // -----------------------------------------------------------------------

    /** A unit of work: compare submission with id `id1` against `id2`. */
    struct Job {
        int id1;
        int id2;
    };

    // -----------------------------------------------------------------------
    // Data
    // -----------------------------------------------------------------------

    std::unordered_map<int, Submission> submissions_;
    std::vector<PlagiarismReport>       results_;

    // Thread pool
    int                             numThreads_;
    std::vector<std::thread>        workers_;
    std::queue<Job>                 jobQueue_;
    mutable std::mutex              queueMutex_;
    std::condition_variable         queueCv_;
    std::atomic<bool>               stopFlag_{false};

    // Result accumulation
    mutable std::mutex              resultsMutex_;

    // Tracks how many jobs are still in flight (queued or being processed)
    std::atomic<int>                pendingJobs_{0};
    std::condition_variable         doneCv_;
    std::mutex                      doneMutex_;

    // -----------------------------------------------------------------------
    // Private helpers
    // -----------------------------------------------------------------------

    /** Worker thread main loop. */
    void workerLoop();

    /** Compute Jaccard similarity on fingerprint sets. */
    static double jaccard(const Submission& a, const Submission& b);

    /** Enqueue all pairs whose Jaccard score exceeds the pre-filter threshold. */
    int enqueueJobs();
};
