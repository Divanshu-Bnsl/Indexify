#pragma once

#include "indexer.h"
#include <iostream>
#include <sstream>
#include <vector>
#include <string>
#include <iomanip>
#include <algorithm>
#include <unordered_map>

// ─────────────────────────────────────────────
//  ANSI color helpers
// ─────────────────────────────────────────────
namespace Color {
    static const char* RESET  = "\033[0m";
    static const char* BOLD   = "\033[1m";
    static const char* RED    = "\033[31m";
    static const char* GREEN  = "\033[32m";
    static const char* YELLOW = "\033[33m";
    static const char* CYAN   = "\033[36m";
    static const char* GRAY   = "\033[90m";
    static const char* WHITE  = "\033[97m";
}

// ─────────────────────────────────────────────
//  SearchShell — interactive REPL
// ─────────────────────────────────────────────
class SearchShell {
public:
    explicit SearchShell(FileIndexer& indexer) : m_indexer(indexer) {}

    void run()
    {
        print_banner();
        print_help();

        std::string line;
        while (true) {
            std::cout << Color::CYAN << "search" << Color::GRAY << " > " << Color::RESET;
            if (!std::getline(std::cin, line)) break;

            line = trim(line);
            if (line.empty()) continue;
            if (line == "exit" || line == "quit" || line == "q") break;
            if (line == "help" || line == "?") { print_help(); continue; }
            if (line == "stats") { m_indexer.print_summary(); continue; }
            if (line == "files" || line == "list") { print_indexed_files(); continue; }
            if (line.size() >= 5 && line.substr(0,5) == "file ") {
                handle_file_search(line.substr(5));
                continue;
            }
            if (line.substr(0,5) == "index") {
                handle_index(line.substr(5));
                continue;
            }

            handle_query(line);
        }

        std::cout << Color::GRAY << "\nBye!\n" << Color::RESET;
    }

private:
    FileIndexer& m_indexer;

    // ── Banner ─────────────────────────────────
    void print_banner() const {
        std::cout << Color::BOLD << Color::CYAN;
        std::cout << R"(
    FILE INDEXER SEARCH
    FAST MULTI-THREADED DOCUMENT LOOKUP
)" << Color::RESET << "\n";
        std::cout << Color::GRAY << "  Multi-threaded File Indexer & Search Engine  |  C++17\n\n" << Color::RESET;
    }

    // ── Help ───────────────────────────────────
    void print_help() const {
        std::cout << Color::BOLD << "Commands:\n" << Color::RESET;
        std::cout << Color::YELLOW << "  index <dir>      " << Color::RESET << "Build index for a directory\n";
        std::cout << Color::YELLOW << "  <word>           " << Color::RESET << "Simple single-word search\n";
        std::cout << Color::YELLOW << "  AND <w1> <w2>    " << Color::RESET << "Files containing ALL words\n";
        std::cout << Color::YELLOW << "  OR  <w1> <w2>    " << Color::RESET << "Files containing ANY word\n";
        std::cout << Color::YELLOW << "  \"phrase here\"    " << Color::RESET << "Phrase (exact sequence) search\n";
        std::cout << Color::YELLOW << "  file <name>      " << Color::RESET << "Find indexed files by file name/path\n";
        std::cout << Color::YELLOW << "  stats            " << Color::RESET << "Show index statistics\n";
        std::cout << Color::YELLOW << "  files / list     " << Color::RESET << "Show all indexed file paths\n";
        std::cout << Color::YELLOW << "  help / ?         " << Color::RESET << "Show this help\n";
        std::cout << Color::YELLOW << "  exit / q         " << Color::RESET << "Quit\n\n";
    }

    void print_indexed_files() const {
        auto files = m_indexer.indexed_files();

        if (files.empty()) {
            std::cout << Color::GRAY
                      << "  No files indexed yet. Run: index <directory>\n\n"
                      << Color::RESET;
            return;
        }

        std::cout << Color::GREEN << Color::BOLD
                  << "  - " << files.size() << " indexed file(s):"
                  << Color::RESET << "\n";

        for (size_t i = 0; i < files.size(); ++i) {
            std::cout << Color::GRAY << "  " << std::setw(3) << (i+1) << ". "
                      << Color::RESET << files[i] << "\n";
        }
        std::cout << "\n";
    }

    void handle_file_search(const std::string& args) {
        auto pattern = trim(args);
        if (pattern.empty()) {
            std::cerr << Color::RED << "Usage: file <name-pattern>\n" << Color::RESET;
            return;
        }

        auto results = m_indexer.search_filename(pattern);
        print_results(results, "FILE [" + pattern + "]");
    }

    // ── Index command ──────────────────────────
    void handle_index(const std::string& args) {
        auto dir = trim(args);
        if (dir.empty()) {
            std::cerr << Color::RED << "Usage: index <directory>\n" << Color::RESET;
            return;
        }

        std::cout << Color::GRAY << "Scanning " << dir << " ...\n" << Color::RESET;

        size_t last_pct = 0;
        m_indexer.set_progress_callback([&](size_t done, size_t total) {
            if (total == 0) return;
            size_t pct = done * 100 / total;
            if (pct >= last_pct + 10) {
                last_pct = pct;
                std::cout << "\r  " << Color::GREEN << "[" << std::setw(3) << pct << "%]"
                          << Color::RESET << " " << done << "/" << total << " files" << std::flush;
            }
        });

        auto stats = m_indexer.index_directory(dir);
        std::cout << "\r  " << Color::GREEN << "[100%]" << Color::RESET
                  << " Done - " << stats.files_indexed << " files, "
                  << stats.unique_words << " unique words, "
                  << stats.index_time_ms << " ms\n\n";
    }

    // ── Query dispatch ─────────────────────────
    void handle_query(const std::string& line) {
        std::vector<std::string> results;
        std::unordered_map<std::string, size_t> counts;

        if (!line.empty() && line.front() == '"') {
            // Phrase search
            auto end = line.rfind('"');
            std::string phrase = (end > 0) ? line.substr(1, end-1) : line.substr(1);
            results = m_indexer.search_phrase(phrase);
            print_results(results, "PHRASE \"" + phrase + "\"");
        }
        else if (line.size() >= 3 && line.substr(0,3) == "AND") {
            auto terms = split(trim(line.substr(3)));
            results = m_indexer.search_and(terms);
            counts = m_indexer.count_terms_in_files(terms, results);
            print_results(results, "AND [" + join(terms, ", ") + "]", &counts);
        }
        else if (line.size() >= 2 && line.substr(0,2) == "OR") {
            auto terms = split(trim(line.substr(2)));
            results = m_indexer.search_or(terms);
            counts = m_indexer.count_terms_in_files(terms, results);
            print_results(results, "OR [" + join(terms, ", ") + "]", &counts);
        }
        else {
            results = m_indexer.search(line);
            counts = m_indexer.count_terms_in_files({line}, results);
            print_results(results, line, &counts);
        }
    }

    // ── Result display ─────────────────────────
    void print_results(const std::vector<std::string>& results,
                       const std::string& label,
                       const std::unordered_map<std::string, size_t>* counts = nullptr) const {
        if (results.empty()) {
            std::cout << Color::GRAY << "  No results for: " << Color::WHITE
                      << label << Color::RESET << "\n\n";
            return;
        }

        std::cout << Color::GREEN << Color::BOLD
                  << "  - " << results.size() << " file(s) matched: "
                  << Color::YELLOW << label << Color::RESET << "\n";

        // Sort for consistent output
        auto sorted = results;
        std::sort(sorted.begin(), sorted.end());

        for (size_t i = 0; i < sorted.size(); ++i) {
            std::cout << Color::GRAY << "  " << std::setw(3) << (i+1) << ". "
                      << Color::RESET << sorted[i];

            if (counts) {
                auto it = counts->find(sorted[i]);
                if (it != counts->end()) {
                    std::cout << Color::GRAY << "  [hits: " << it->second << "]"
                              << Color::RESET;
                }
            }
            std::cout << "\n";
        }
        std::cout << "\n";
    }

    // ── String utilities ───────────────────────
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n");
        size_t b = s.find_last_not_of(" \t\r\n");
        return (a == std::string::npos) ? "" : s.substr(a, b-a+1);
    }

    static std::vector<std::string> split(const std::string& s) {
        std::vector<std::string> out;
        std::istringstream ss(s);
        std::string w;
        while (ss >> w) out.push_back(w);
        return out;
    }

    static std::string join(const std::vector<std::string>& v, const std::string& sep) {
        std::string out;
        for (size_t i = 0; i < v.size(); ++i) {
            if (i) out += sep;
            out += v[i];
        }
        return out;
    }
};
