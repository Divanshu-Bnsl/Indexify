#include "indexer.h"
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cassert>

namespace fs = std::filesystem;

// ─────────────────────────────────────────────
//  Tiny test framework
// ─────────────────────────────────────────────
static int tests_run = 0, tests_passed = 0;

#define TEST(name) void name()
#define RUN(name) do { \
    ++tests_run; \
    try { name(); ++tests_passed; \
        std::cout << "\033[32m  ✓ " #name "\033[0m\n"; } \
    catch (std::exception& e) { \
        std::cout << "\033[31m  ✗ " #name " — " << e.what() << "\033[0m\n"; } \
} while(0)

#define ASSERT_TRUE(expr) \
    if (!(expr)) throw std::runtime_error("ASSERT_TRUE failed: " #expr)
#define ASSERT_EQ(a, b) \
    if ((a) != (b)) throw std::runtime_error( \
        std::string("ASSERT_EQ failed: ") + std::to_string(a) + " != " + std::to_string(b))
#define ASSERT_CONTAINS(vec, val) \
    if (std::find((vec).begin(), (vec).end(), (val)) == (vec).end()) \
        throw std::runtime_error("ASSERT_CONTAINS: '" + std::string(val) + "' not found")
#define ASSERT_NOT_CONTAINS(vec, val) \
    if (std::find((vec).begin(), (vec).end(), (val)) != (vec).end()) \
        throw std::runtime_error("ASSERT_NOT_CONTAINS: '" + std::string(val) + "' was found")

// ─────────────────────────────────────────────
//  Test fixtures — write temp files
// ─────────────────────────────────────────────
const std::string TMP = "/tmp/indexer_test";

void setup_test_dir() {
    fs::create_directories(TMP);

    // file_a.txt
    { std::ofstream f(TMP + "/file_a.txt");
      f << "The quick brown fox jumps over the lazy dog\n"
           "Multithreading is efficient and powerful\n"; }

    // file_b.txt
    { std::ofstream f(TMP + "/file_b.txt");
      f << "Concurrency with threads and mutexes\n"
           "Parallel programming makes code faster\n"; }

    // file_c.txt
    { std::ofstream f(TMP + "/file_c.txt");
      f << "The quick brown fox appeared again\n"
           "Index every word carefully\n"; }

    // subdir
    fs::create_directories(TMP + "/sub");
    { std::ofstream f(TMP + "/sub/deep.txt");
      f << "Deep recursion finds hidden files\n"; }
}

void teardown_test_dir() {
    fs::remove_all(TMP);
}

// ─────────────────────────────────────────────
//  Tests
// ─────────────────────────────────────────────
TEST(test_basic_index) {
    FileIndexer idx;
    auto stats = idx.index_directory(TMP);
    ASSERT_TRUE(stats.files_indexed >= 3);
    ASSERT_TRUE(stats.unique_words  >  0);
}

TEST(test_single_search) {
    FileIndexer idx;
    idx.index_directory(TMP);
    auto res = idx.search("fox");
    ASSERT_TRUE(res.size() >= 2);  // file_a and file_c both have "fox"
}

TEST(test_and_search) {
    FileIndexer idx;
    idx.index_directory(TMP);
    auto res = idx.search_and({"fox", "quick"});
    ASSERT_TRUE(res.size() >= 2);
    // "threads" only in file_b, "fox" not in file_b
    auto res2 = idx.search_and({"fox", "threads"});
    ASSERT_TRUE(res2.empty());
}

TEST(test_or_search) {
    FileIndexer idx;
    idx.index_directory(TMP);
    auto res = idx.search_or({"multithreading", "deep"});
    ASSERT_TRUE(res.size() >= 2);
}

TEST(test_phrase_search) {
    FileIndexer idx;
    idx.index_directory(TMP);
    auto res = idx.search_phrase("quick brown fox");
    ASSERT_TRUE(res.size() >= 2);   // both file_a and file_c
    auto res2 = idx.search_phrase("fox quick");  // reversed — shouldn't match
    ASSERT_TRUE(res2.empty());
}

TEST(test_recursive_index) {
    FileIndexer idx;
    auto stats = idx.index_directory(TMP, true);
    // Should include the file in sub/
    ASSERT_TRUE(stats.files_indexed >= 4);
    auto res = idx.search("recursion");
    ASSERT_TRUE(res.size() >= 1);
}

TEST(test_non_recursive) {
    FileIndexer idx;
    auto stats = idx.index_directory(TMP, false);
    ASSERT_TRUE(stats.files_indexed == 3);  // Only top-level .txt files
    auto res = idx.search("recursion");
    ASSERT_TRUE(res.empty());
}

TEST(test_clear) {
    FileIndexer idx;
    idx.index_directory(TMP);
    idx.clear();
    auto stats = idx.stats();
    ASSERT_EQ(stats.files_indexed, (size_t)0);
    auto res = idx.search("fox");
    ASSERT_TRUE(res.empty());
}

TEST(test_case_insensitive) {
    FileIndexer idx;
    idx.index_directory(TMP);
    auto r1 = idx.search("FOX");
    auto r2 = idx.search("fox");
    ASSERT_EQ(r1.size(), r2.size());
}

TEST(test_multithread_vs_single) {
    FileIndexer idx1(1);
    FileIndexer idx4(4);
    auto s1 = idx1.index_directory(TMP);
    auto s4 = idx4.index_directory(TMP);
    ASSERT_EQ(s1.files_indexed, s4.files_indexed);
    ASSERT_EQ(s1.unique_words,  s4.unique_words);
}

// ─────────────────────────────────────────────
//  Main
// ─────────────────────────────────────────────
int main() {
    std::cout << "\n\033[1mFile Indexer — Unit Tests\033[0m\n";
    std::cout << "─────────────────────────\n";

    setup_test_dir();

    RUN(test_basic_index);
    RUN(test_single_search);
    RUN(test_and_search);
    RUN(test_or_search);
    RUN(test_phrase_search);
    RUN(test_recursive_index);
    RUN(test_non_recursive);
    RUN(test_clear);
    RUN(test_case_insensitive);
    RUN(test_multithread_vs_single);

    teardown_test_dir();

    std::cout << "\n─────────────────────────\n";
    std::cout << "Results: " << tests_passed << "/" << tests_run << " passed\n";
    if (tests_passed == tests_run)
        std::cout << "\033[32mAll tests passed ✓\033[0m\n\n";
    else
        std::cout << "\033[31m" << (tests_run-tests_passed) << " test(s) FAILED\033[0m\n\n";

    return (tests_passed == tests_run) ? 0 : 1;
}
