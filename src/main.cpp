#include "rolling_hash.hpp"
#include "submission.hpp"
#include "phase1_detector.hpp"
#include "phase2_detector.hpp"

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <stdexcept>
#include <cstring>

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// Utilities
// ---------------------------------------------------------------------------

static std::string readFile(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        throw std::runtime_error("Cannot open file: " + path);
    }
    std::ostringstream ss;
    ss << ifs.rdbuf();
    return ss.str();
}

/**
 * Build a fully populated Submission from a file path.
 * Assigns the given id and populates tokens + fingerprints.
 */
static Submission makeSubmission(int id, const std::string& path,
                                  int fingerprintWindow = 5) {
    Submission s;
    s.id       = id;
    s.filename = path;
    s.content  = readFile(path);
    s.tokens   = RollingHash::tokenize(s.content);

    // Build fingerprint set from all n-gram hashes with window=fingerprintWindow
    RollingHash rh;
    auto windowMap = rh.getWindowHashes(s.tokens, fingerprintWindow);
    for (auto& [h, _] : windowMap) {
        s.fingerprints.insert(h);
    }

    return s;
}

// ---------------------------------------------------------------------------
// Phase 1 mode: compare two files
// ---------------------------------------------------------------------------

static int runPhase1(const std::string& file1, const std::string& file2) {
    std::cout << "Phase 1: Detailed pairwise comparison\n"
              << "  File 1 : " << file1 << "\n"
              << "  File 2 : " << file2 << "\n\n";

    Submission s1, s2;
    try {
        s1 = makeSubmission(1, file1);
        s2 = makeSubmission(2, file2);
    } catch (const std::exception& ex) {
        std::cerr << "Error loading submissions: " << ex.what() << "\n";
        return 1;
    }

    std::cout << "  Tokens in submission 1 : " << s1.tokens.size() << "\n"
              << "  Tokens in submission 2 : " << s2.tokens.size() << "\n"
              << "  Fingerprints (sub 1)   : " << s1.fingerprints.size() << "\n"
              << "  Fingerprints (sub 2)   : " << s2.fingerprints.size() << "\n\n";

    Phase1Detector detector;
    PlagiarismReport report = detector.compare(s1, s2);

    report.print(std::cout);

    // Exit code signals plagiarism detection
    return (report.type != PlagiarismType::NONE) ? 2 : 0;
}

// ---------------------------------------------------------------------------
// Phase 2 mode: scan directory for all .txt files
// ---------------------------------------------------------------------------

static int runPhase2(const std::string& dirPath, int numThreads) {
    std::cout << "Phase 2: Bulk comparison\n"
              << "  Directory   : " << dirPath << "\n"
              << "  Threads     : " << numThreads << "\n\n";

    if (!fs::is_directory(dirPath)) {
        std::cerr << "Error: '" << dirPath << "' is not a directory.\n";
        return 1;
    }

    // Collect all .txt files in sorted order
    std::vector<fs::path> txtFiles;
    for (auto& entry : fs::directory_iterator(dirPath)) {
        if (entry.is_regular_file() && entry.path().extension() == ".txt") {
            txtFiles.push_back(entry.path());
        }
    }
    std::sort(txtFiles.begin(), txtFiles.end());

    if (txtFiles.size() < 2) {
        std::cerr << "Error: Need at least 2 .txt files in the directory.\n";
        return 1;
    }

    std::cout << "  Found " << txtFiles.size() << " submission(s):\n";
    for (auto& p : txtFiles) {
        std::cout << "    " << p.filename() << "\n";
    }
    std::cout << "\n";

    Phase2Detector detector(numThreads);

    int nextId = 1;
    for (auto& path : txtFiles) {
        try {
            Submission s = makeSubmission(nextId++, path.string());
            std::cout << "  Loaded [" << s.id << "] " << path.filename()
                      << "  (" << s.tokens.size() << " tokens, "
                      << s.fingerprints.size() << " fingerprints)\n";
            detector.addSubmission(std::move(s));
        } catch (const std::exception& ex) {
            std::cerr << "  Warning: skipping " << path << ": " << ex.what() << "\n";
        }
    }

    std::cout << "\n  Running all-pairs comparison...\n";
    auto reports = detector.detectAll();

    detector.generateReport(std::cout);

    return (!reports.empty()) ? 2 : 0;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------

static void printUsage(const char* argv0) {
    std::cerr
        << "Usage:\n"
        << "  " << argv0 << " --phase1 <file1> <file2>\n"
        << "      Compare two files and print a detailed plagiarism report.\n\n"
        << "  " << argv0 << " --phase2 <directory> [--threads N]\n"
        << "      Compare all .txt files in the directory.\n"
        << "      Default N = 4.\n\n"
        << "Exit codes:\n"
        << "  0 = no plagiarism detected\n"
        << "  1 = error\n"
        << "  2 = plagiarism detected\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string mode = argv[1];

    if (mode == "--phase1") {
        if (argc < 4) {
            std::cerr << "Error: --phase1 requires two file arguments.\n\n";
            printUsage(argv[0]);
            return 1;
        }
        return runPhase1(argv[2], argv[3]);

    } else if (mode == "--phase2") {
        if (argc < 3) {
            std::cerr << "Error: --phase2 requires a directory argument.\n\n";
            printUsage(argv[0]);
            return 1;
        }
        std::string dir = argv[2];
        int threads = 4;

        // Parse optional --threads N
        for (int i = 3; i < argc - 1; ++i) {
            if (std::strcmp(argv[i], "--threads") == 0) {
                try {
                    threads = std::stoi(argv[i + 1]);
                    if (threads < 1) threads = 1;
                } catch (...) {
                    std::cerr << "Warning: invalid thread count, using default 4.\n";
                }
            }
        }

        return runPhase2(dir, threads);

    } else {
        std::cerr << "Error: unknown mode '" << mode << "'.\n\n";
        printUsage(argv[0]);
        return 1;
    }
}
