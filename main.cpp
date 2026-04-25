#include "indexer.h"
#include "search_shell.h"

#include <iostream>
#include <string>
#include <vector>

// ─────────────────────────────────────────────
//  main
//  Usage:
//    ./file_indexer                     → interactive mode
//    ./file_indexer <dir>               → index dir, then interactive
//    ./file_indexer <dir> -q <word>     → index dir, run single query, exit
//    ./file_indexer <dir> -t <threads>  → specify thread count
// ─────────────────────────────────────────────
int main(int argc, char* argv[])
{
    int         num_threads   = 0;  // 0 = auto
    std::string dir_to_index;
    std::string single_query;

    // Parse CLI args
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-t" && i+1 < argc) {
            num_threads = std::stoi(argv[++i]);
        } else if (arg == "-q" && i+1 < argc) {
            single_query = argv[++i];
        } else if (arg == "-h" || arg == "--help") {
            std::cout <<
                "Usage: file_indexer [dir] [-t threads] [-q query]\n"
                "  dir        Directory to index (default: current dir)\n"
                "  -t N       Use N threads (default: auto)\n"
                "  -q WORD    Run query and exit (non-interactive)\n";
            return 0;
        } else {
            dir_to_index = arg;
        }
    }

    FileIndexer indexer(num_threads);

    // Pre-index if directory provided
    if (!dir_to_index.empty()) {
        std::cout << "Indexing: " << dir_to_index
                  << "  (threads: "
                  << (num_threads > 0 ? std::to_string(num_threads) : "auto")
                  << ")\n";

        size_t last_pct = 0;
        indexer.set_progress_callback([&](size_t done, size_t total) {
            if (total == 0) return;
            size_t pct = done * 100 / total;
            if (pct >= last_pct + 5) {
                last_pct = pct;
                std::cout << "\r  [" << pct << "%] " << done << "/" << total
                          << " files" << std::flush;
            }
        });

        auto stats = indexer.index_directory(dir_to_index);
        std::cout << "\r  [100%] Done.\n";
        indexer.print_summary();

        // Non-interactive single query
        if (!single_query.empty()) {
            auto results = indexer.search(single_query);
            std::cout << "Results for \"" << single_query << "\": "
                      << results.size() << " file(s)\n";
            for (auto& r : results) std::cout << "  " << r << "\n";
            return 0;
        }
    }

    // Launch interactive shell
    SearchShell shell(indexer);
    shell.run();

    return 0;
}
