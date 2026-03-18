#include "phase2_detector.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

// ---------------------------------------------------------------------------
// Constructor / Destructor
// ---------------------------------------------------------------------------

Phase2Detector::Phase2Detector(int numThreads)
    : numThreads_(std::max(1, numThreads)) {
    workers_.reserve(numThreads_);
    for (int i = 0; i < numThreads_; ++i) {
        workers_.emplace_back([this] { workerLoop(); });
    }
}

Phase2Detector::~Phase2Detector() {
    // Signal all workers to stop
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        stopFlag_.store(true);
    }
    queueCv_.notify_all();

    for (auto& t : workers_) {
        if (t.joinable()) t.join();
    }
}

// ---------------------------------------------------------------------------
// addSubmission
// ---------------------------------------------------------------------------

void Phase2Detector::addSubmission(Submission s) {
    if (!s.isReady()) {
        throw std::invalid_argument(
            "Phase2Detector::addSubmission: submission " +
            std::to_string(s.id) + " is not ready (missing tokens or id)");
    }
    int id = s.id;
    submissions_.emplace(id, std::move(s));
}

int Phase2Detector::submissionCount() const {
    return static_cast<int>(submissions_.size());
}

// ---------------------------------------------------------------------------
// jaccard (static helper)
// ---------------------------------------------------------------------------

double Phase2Detector::jaccard(const Submission& a, const Submission& b) {
    if (a.fingerprints.empty() && b.fingerprints.empty()) return 1.0;
    if (a.fingerprints.empty() || b.fingerprints.empty()) return 0.0;

    const auto& smaller = (a.fingerprints.size() <= b.fingerprints.size())
                          ? a.fingerprints : b.fingerprints;
    const auto& larger  = (a.fingerprints.size() <= b.fingerprints.size())
                          ? b.fingerprints : a.fingerprints;

    int inter = 0;
    for (size_t h : smaller) {
        if (larger.count(h)) ++inter;
    }
    int uni = static_cast<int>(a.fingerprints.size() + b.fingerprints.size()) - inter;
    if (uni == 0) return 1.0;
    return static_cast<double>(inter) / static_cast<double>(uni);
}

// ---------------------------------------------------------------------------
// enqueueJobs
// ---------------------------------------------------------------------------

int Phase2Detector::enqueueJobs() {
    // Collect submission IDs in sorted order for deterministic output
    std::vector<int> ids;
    ids.reserve(submissions_.size());
    for (auto& [id, _] : submissions_) ids.push_back(id);
    std::sort(ids.begin(), ids.end());

    int count = 0;
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        for (int ai = 0; ai < static_cast<int>(ids.size()); ++ai) {
            for (int bi = ai + 1; bi < static_cast<int>(ids.size()); ++bi) {
                int id1 = ids[ai], id2 = ids[bi];
                // Pre-filter: skip pairs with very low Jaccard overlap
                double jac = jaccard(submissions_.at(id1), submissions_.at(id2));
                if (jac < JACCARD_PREFILTER_THRESHOLD) continue;

                jobQueue_.push({id1, id2});
                ++count;
            }
        }
        pendingJobs_.store(count);
    }
    queueCv_.notify_all();
    return count;
}

// ---------------------------------------------------------------------------
// workerLoop
// ---------------------------------------------------------------------------

void Phase2Detector::workerLoop() {
    Phase1Detector detector;

    while (true) {
        Job job{-1, -1};

        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCv_.wait(lock, [this] {
                return !jobQueue_.empty() || stopFlag_.load();
            });

            if (stopFlag_.load() && jobQueue_.empty()) return;
            if (jobQueue_.empty()) continue;

            job = jobQueue_.front();
            jobQueue_.pop();
        }

        // Process the job outside the lock
        PlagiarismReport report;
        try {
            const Submission& s1 = submissions_.at(job.id1);
            const Submission& s2 = submissions_.at(job.id2);
            report = detector.compare(s1, s2);
        } catch (const std::exception& ex) {
            std::cerr << "[worker] exception comparing "
                      << job.id1 << " vs " << job.id2
                      << ": " << ex.what() << "\n";
        }

        // Store result (only non-trivial ones)
        {
            std::lock_guard<std::mutex> rlock(resultsMutex_);
            results_.push_back(std::move(report));
        }

        // Decrement pending count and notify detectAll() if queue is drained
        int remaining = pendingJobs_.fetch_sub(1) - 1;
        if (remaining == 0) {
            std::lock_guard<std::mutex> dlock(doneMutex_);
            doneCv_.notify_all();
        }
    }
}

// ---------------------------------------------------------------------------
// detectAll
// ---------------------------------------------------------------------------

std::vector<PlagiarismReport> Phase2Detector::detectAll() {
    if (submissions_.size() < 2) {
        return {};
    }

    results_.clear();
    int jobCount = enqueueJobs();

    if (jobCount == 0) {
        return {};
    }

    // Wait until all pending jobs complete
    {
        std::unique_lock<std::mutex> lock(doneMutex_);
        doneCv_.wait(lock, [this] {
            return pendingJobs_.load() <= 0;
        });
    }

    // Return only reports that indicate potential plagiarism
    std::vector<PlagiarismReport> detected;
    {
        std::lock_guard<std::mutex> rlock(resultsMutex_);
        for (auto& r : results_) {
            if (r.type != PlagiarismType::NONE) {
                detected.push_back(r);
            }
        }
    }

    // Sort by similarity descending for clean output
    std::sort(detected.begin(), detected.end(), [](const PlagiarismReport& a,
                                                    const PlagiarismReport& b) {
        return a.similarity_score > b.similarity_score;
    });

    return detected;
}

// ---------------------------------------------------------------------------
// generateReport
// ---------------------------------------------------------------------------

void Phase2Detector::generateReport(std::ostream& out) const {
    std::lock_guard<std::mutex> rlock(resultsMutex_);

    // Count plagiarism cases
    int totalPairs = 0;
    int flagged    = 0;
    for (auto& r : results_) {
        ++totalPairs;
        if (r.type != PlagiarismType::NONE) ++flagged;
    }

    out << "\n╔══════════════════════════════════════════════╗\n"
        << "║         Phase 2 Plagiarism Report            ║\n"
        << "╚══════════════════════════════════════════════╝\n\n"
        << "  Submissions analysed : " << submissions_.size() << "\n"
        << "  Pairs compared       : " << totalPairs            << "\n"
        << "  Plagiarism flagged   : " << flagged               << "\n\n";

    // Print flagged cases sorted by severity
    std::vector<const PlagiarismReport*> flaggedPtrs;
    for (auto& r : results_) {
        if (r.type != PlagiarismType::NONE) flaggedPtrs.push_back(&r);
    }
    std::sort(flaggedPtrs.begin(), flaggedPtrs.end(),
              [](const PlagiarismReport* a, const PlagiarismReport* b) {
                  return a->similarity_score > b->similarity_score;
              });

    if (flaggedPtrs.empty()) {
        out << "  No plagiarism detected.\n\n";
        return;
    }

    out << "  Flagged Cases:\n"
        << "  " << std::string(60, '-') << "\n";
    out << "  " << std::left
        << std::setw(8)  << "Pair"
        << std::setw(16) << "Type"
        << std::setw(10) << "Score"
        << std::setw(10) << "Jaccard"
        << std::setw(10) << "LCS"
        << "Regions\n";
    out << "  " << std::string(60, '-') << "\n";

    for (auto* r : flaggedPtrs) {
        out << "  "
            << std::left  << std::setw(8)  << (std::to_string(r->sub1_id) + "v" + std::to_string(r->sub2_id))
            << std::left  << std::setw(16) << plagiarismTypeName(r->type)
            << std::fixed << std::setprecision(4)
            << std::right << std::setw(8)  << r->similarity_score << "  "
            << std::right << std::setw(7)  << r->jaccard_score    << "  "
            << std::right << std::setw(7)  << r->lcs_score        << "  "
            << r->matched_regions.size() << "\n";
    }
    out << "\n";

    // Detailed reports for top 5 cases
    out << "  Detailed Reports (top " << std::min<int>(5, static_cast<int>(flaggedPtrs.size())) << "):\n";
    int shown = 0;
    for (auto* r : flaggedPtrs) {
        if (shown++ >= 5) break;
        out << "\n";
        r->print(out);
    }
}
