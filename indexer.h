#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <mutex>
#include <atomic>
#include <filesystem>
#include <functional>
#include <chrono>
#include <cstddef>

namespace fs = std::filesystem;

// ─────────────────────────────────────────────
//  Data Structures
// ─────────────────────────────────────────────

struct FileInfo {
    std::string path;
    size_t      size;
    uint64_t    word_count;
};

// Inverted index: word → set of file paths
using InvertedIndex = std::unordered_map<std::string, std::unordered_set<std::string>>;

// ─────────────────────────────────────────────
//  IndexStats — runtime metrics
// ─────────────────────────────────────────────

struct IndexStats {
    size_t   files_indexed   = 0;
    size_t   total_words     = 0;
    size_t   unique_words    = 0;
    uint64_t index_time_ms   = 0;
};

// ─────────────────────────────────────────────
//  FileIndexer — the main engine
// ─────────────────────────────────────────────

class FileIndexer {
public:
    // Supported extensions (can be extended)
    static const std::vector<std::string> DEFAULT_EXTENSIONS;

    explicit FileIndexer(int num_threads = 0);  // 0 = auto-detect

    // Build/update index
    IndexStats index_directory(const std::string& dir_path,
                               bool recursive = true);

    // Search — returns list of matching file paths
    std::vector<std::string> search(const std::string& query) const;

    // File-name search — returns files whose names/paths contain query
    std::vector<std::string> search_filename(const std::string& query) const;

    // Multi-term AND search
    std::vector<std::string> search_and(const std::vector<std::string>& terms) const;

    // Multi-term OR search
    std::vector<std::string> search_or(const std::vector<std::string>& terms) const;

    // Phrase search (words appearing together)
    std::vector<std::string> search_phrase(const std::string& phrase) const;

    // Clear the index
    void clear();

    // Stats
    IndexStats stats() const;

    // List all indexed file paths
    std::vector<std::string> indexed_files() const;

    // Count occurrences of terms in each result file
    std::unordered_map<std::string, size_t>
    count_terms_in_files(const std::vector<std::string>& terms,
                         const std::vector<std::string>& files) const;

    // Dump index summary
    void print_summary() const;

    // Set progress callback: (files_done, files_total)
    void set_progress_callback(std::function<void(size_t, size_t)> cb);

    // Set file filter (custom extension list)
    void set_extensions(const std::vector<std::string>& exts);

private:
    // ── internals ──────────────────────────────
    void        index_file(const std::string& filepath);
    std::string normalize_word(const std::string& w) const;
    std::vector<std::string> tokenize(const std::string& text) const;

    // Thread-safe index update
    void merge_partial(const InvertedIndex& partial,
                       const std::string&   filepath,
                       uint64_t             wcount);

    // ── state ──────────────────────────────────
    InvertedIndex                       m_index;
    std::vector<FileInfo>               m_files;
    mutable std::mutex                  m_mutex;
    std::atomic<size_t>                 m_indexed_count{0};
    int                                 m_num_threads;
    IndexStats                          m_stats;
    std::unordered_set<std::string>     m_extensions;
    std::function<void(size_t, size_t)> m_progress_cb;

    // Phrase index: file → [word, word, word, ...]
    std::unordered_map<std::string, std::vector<std::string>> m_doc_words;
};
