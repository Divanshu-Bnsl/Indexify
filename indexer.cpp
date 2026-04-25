#include "indexer.h"
#include "thread_pool.h"

#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include <cctype>
#include <future>

// ─────────────────────────────────────────────
//  Supported file extensions
// ─────────────────────────────────────────────
const std::vector<std::string> FileIndexer::DEFAULT_EXTENSIONS = {
    ".txt", ".md", ".cpp", ".c", ".h", ".hpp",
    ".py",  ".js", ".ts",  ".java", ".go",
    ".rs",  ".rb", ".cs",  ".sh",   ".json",
    ".xml", ".yaml", ".yml", ".html", ".css",
    ".log", ".conf", ".ini", ".toml"
};

// ─────────────────────────────────────────────
//  Constructor
// ─────────────────────────────────────────────
FileIndexer::FileIndexer(int num_threads)
{
    m_num_threads = (num_threads <= 0)
        ? static_cast<int>(std::thread::hardware_concurrency())
        : num_threads;
    if (m_num_threads < 1) m_num_threads = 1;

    // Default extension set
    for (auto& e : DEFAULT_EXTENSIONS)
        m_extensions.insert(e);
}

// ─────────────────────────────────────────────
//  Configuration
// ─────────────────────────────────────────────
void FileIndexer::set_extensions(const std::vector<std::string>& exts)
{
    m_extensions.clear();
    for (auto& e : exts) m_extensions.insert(e);
}

void FileIndexer::set_progress_callback(std::function<void(size_t,size_t)> cb)
{
    m_progress_cb = std::move(cb);
}

// ─────────────────────────────────────────────
//  Directory scan & multi-threaded index build
// ─────────────────────────────────────────────
IndexStats FileIndexer::index_directory(const std::string& dir_path, bool recursive)
{
    auto t_start = std::chrono::steady_clock::now();

    // ── 1. Collect all eligible files ──────────
    std::vector<std::string> files_to_index;

    auto iter_opts = fs::directory_options::skip_permission_denied;

    try {
        if (recursive) {
            for (auto& entry : fs::recursive_directory_iterator(dir_path, iter_opts)) {
                if (!entry.is_regular_file()) continue;
                auto ext = entry.path().extension().string();
                // Lower-case the extension for comparison
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (m_extensions.count(ext))
                    files_to_index.push_back(entry.path().string());
            }
        } else {
            for (auto& entry : fs::directory_iterator(dir_path, iter_opts)) {
                if (!entry.is_regular_file()) continue;
                auto ext = entry.path().extension().string();
                std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
                if (m_extensions.count(ext))
                    files_to_index.push_back(entry.path().string());
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "[indexer] Directory scan error: " << e.what() << "\n";
    }

    size_t total = files_to_index.size();
    m_indexed_count = 0;

    // ── 2. Dispatch to thread pool ──────────────
    {
        ThreadPool pool(m_num_threads);
        for (auto& fp : files_to_index) {
            pool.enqueue([this, fp, total]() {
                index_file(fp);
                size_t done = ++m_indexed_count;
                if (m_progress_cb) m_progress_cb(done, total);
            });
        }
        // ThreadPool destructor joins all threads
    }

    // ── 3. Compute stats ───────────────────────
    auto t_end = std::chrono::steady_clock::now();
    m_stats.files_indexed = m_files.size();
    m_stats.unique_words  = m_index.size();
    m_stats.index_time_ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();

    return m_stats;
}

// ─────────────────────────────────────────────
//  Index a single file
// ─────────────────────────────────────────────
void FileIndexer::index_file(const std::string& filepath)
{
    // Read file content
    std::ifstream file(filepath, std::ios::binary);
    if (!file.is_open()) return;

    std::ostringstream oss;
    oss << file.rdbuf();
    std::string content = oss.str();

    // Skip binary files (heuristic: >30% non-printable bytes in first 512)
    size_t sample = std::min(content.size(), (size_t)512);
    size_t non_print = 0;
    for (size_t i = 0; i < sample; ++i)
        if (!isprint((unsigned char)content[i]) && content[i] != '\n' && content[i] != '\r' && content[i] != '\t')
            ++non_print;
    if (sample > 0 && (non_print * 100 / sample) > 30) return;

    // Tokenize
    auto words = tokenize(content);

    // Build partial index
    InvertedIndex partial;
    for (auto& w : words)
        partial[w].insert(filepath);   // value doesn't matter here; we merge below

    merge_partial(partial, filepath, words.size());
}

// ─────────────────────────────────────────────
//  Thread-safe merge into the global index
// ─────────────────────────────────────────────
void FileIndexer::merge_partial(const InvertedIndex& partial,
                                 const std::string&   filepath,
                                 uint64_t             wcount)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& [word, _] : partial)
        m_index[word].insert(filepath);

    // Record file
    FileInfo fi;
    fi.path       = filepath;
    fi.word_count = wcount;
    try { fi.size = fs::file_size(filepath); } catch (...) { fi.size = 0; }
    m_files.push_back(fi);

    m_stats.total_words += wcount;
}

// ─────────────────────────────────────────────
//  Tokenizer — lowercases, strips punctuation
// ─────────────────────────────────────────────
std::vector<std::string> FileIndexer::tokenize(const std::string& text) const
{
    std::vector<std::string> tokens;
    std::string cur;
    cur.reserve(32);

    for (unsigned char ch : text) {
        if (isalnum(ch) || ch == '_') {
            cur += tolower(ch);
        } else {
            if (cur.size() >= 2) {   // ignore 1-char tokens
                tokens.push_back(cur);
            }
            cur.clear();
        }
    }
    if (cur.size() >= 2) tokens.push_back(cur);
    return tokens;
}

std::string FileIndexer::normalize_word(const std::string& w) const
{
    std::string out = w;
    std::transform(out.begin(), out.end(), out.begin(), ::tolower);
    return out;
}

// ─────────────────────────────────────────────
//  Search functions
// ─────────────────────────────────────────────
std::vector<std::string> FileIndexer::search(const std::string& query) const
{
    auto word = normalize_word(query);
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_index.find(word);
    if (it == m_index.end()) return {};
    return { it->second.begin(), it->second.end() };
}

std::vector<std::string> FileIndexer::search_filename(const std::string& query) const
{
    auto needle = normalize_word(query);
    if (needle.empty()) return {};

    std::lock_guard<std::mutex> lock(m_mutex);
    std::unordered_set<std::string> unique_paths;
    unique_paths.reserve(m_files.size());

    for (const auto& fi : m_files)
        unique_paths.insert(fi.path);

    std::vector<std::string> results;
    for (const auto& path_str : unique_paths) {
        std::string full = normalize_word(path_str);
        std::string name = normalize_word(fs::path(path_str).filename().string());

        if (name.find(needle) != std::string::npos ||
            full.find(needle) != std::string::npos) {
            results.push_back(path_str);
        }
    }

    std::sort(results.begin(), results.end());
    return results;
}

std::vector<std::string> FileIndexer::search_and(const std::vector<std::string>& terms) const
{
    if (terms.empty()) return {};

    std::lock_guard<std::mutex> lock(m_mutex);

    // Start with the first term's result set
    auto it = m_index.find(normalize_word(terms[0]));
    if (it == m_index.end()) return {};

    std::unordered_set<std::string> result = it->second;

    // Intersect with subsequent terms
    for (size_t i = 1; i < terms.size(); ++i) {
        auto it2 = m_index.find(normalize_word(terms[i]));
        if (it2 == m_index.end()) return {};

        std::unordered_set<std::string> intersection;
        for (auto& f : it2->second)
            if (result.count(f)) intersection.insert(f);
        result = std::move(intersection);
        if (result.empty()) return {};
    }

    return { result.begin(), result.end() };
}

std::vector<std::string> FileIndexer::search_or(const std::vector<std::string>& terms) const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::unordered_set<std::string> result;
    for (auto& t : terms) {
        auto it = m_index.find(normalize_word(t));
        if (it != m_index.end())
            result.insert(it->second.begin(), it->second.end());
    }
    return { result.begin(), result.end() };
}

std::vector<std::string> FileIndexer::search_phrase(const std::string& phrase) const
{
    // Tokenize the phrase
    auto phrase_words = tokenize(phrase);
    if (phrase_words.empty()) return {};

    // First get AND candidates
    auto candidates = search_and(phrase_words);

    // Then verify contiguous order in each file (re-read file)
    std::vector<std::string> results;
    for (auto& filepath : candidates) {
        std::ifstream f(filepath);
        if (!f.is_open()) continue;
        std::ostringstream oss;
        oss << f.rdbuf();
        auto words = tokenize(oss.str());

        // Search for sub-sequence
        bool found = false;
        for (size_t i = 0; i + phrase_words.size() <= words.size(); ++i) {
            bool match = true;
            for (size_t j = 0; j < phrase_words.size(); ++j) {
                if (words[i+j] != phrase_words[j]) { match = false; break; }
            }
            if (match) { found = true; break; }
        }
        if (found) results.push_back(filepath);
    }
    return results;
}

// ─────────────────────────────────────────────
//  Utility
// ─────────────────────────────────────────────
void FileIndexer::clear()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_index.clear();
    m_files.clear();
    m_stats = {};
    m_indexed_count = 0;
}

IndexStats FileIndexer::stats() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_stats;
}

std::vector<std::string> FileIndexer::indexed_files() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::unordered_set<std::string> unique_paths;
    unique_paths.reserve(m_files.size());

    for (const auto& fi : m_files)
        unique_paths.insert(fi.path);

    std::vector<std::string> files(unique_paths.begin(), unique_paths.end());
    std::sort(files.begin(), files.end());
    return files;
}

std::unordered_map<std::string, size_t>
FileIndexer::count_terms_in_files(const std::vector<std::string>& terms,
                                  const std::vector<std::string>& files) const
{
    std::unordered_map<std::string, size_t> counts;
    if (terms.empty() || files.empty()) return counts;

    std::vector<std::string> normalized_terms;
    normalized_terms.reserve(terms.size());
    for (const auto& t : terms) {
        auto nt = normalize_word(t);
        if (!nt.empty()) normalized_terms.push_back(nt);
    }
    if (normalized_terms.empty()) return counts;

    for (const auto& filepath : files) {
        std::ifstream f(filepath);
        if (!f.is_open()) continue;

        std::ostringstream oss;
        oss << f.rdbuf();
        auto words = tokenize(oss.str());

        size_t c = 0;
        for (const auto& w : words) {
            for (const auto& t : normalized_terms) {
                if (w == t) {
                    ++c;
                    break;
                }
            }
        }
        counts[filepath] = c;
    }

    return counts;
}

void FileIndexer::print_summary() const
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::cout << "\n--------------------------------------\n";
    std::cout << "INDEX SUMMARY\n";
    std::cout << "--------------------------------------\n";
    std::cout << "Files indexed : " << m_stats.files_indexed   << "\n";
    std::cout << "Total words   : " << m_stats.total_words     << "\n";
    std::cout << "Unique words  : " << m_stats.unique_words    << "\n";
    std::cout << "Index time    : " << m_stats.index_time_ms   << " ms\n";
    std::cout << "Threads used  : " << m_num_threads           << "\n";
    std::cout << "--------------------------------------\n\n";
}
