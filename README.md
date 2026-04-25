# Indexify

Multi-threaded C++17 file indexer and interactive search engine. Indexify scans a directory, builds an inverted index, and lets you search by word, phrase, file name, or boolean queries.

## Features

- Multi-threaded indexing with a custom thread pool
- Inverted index for fast lookups
- Single-word, AND, OR, and phrase search
- File-name search with `file <name>`
- Per-file hit counts in search results
- `files` / `list` command to show indexed paths
- Binary file detection to skip non-text files
- Case-insensitive tokenization
- ASCII-only console output for cleaner Windows terminal rendering

## Build

### Requirements

- Windows with MSYS2 UCRT64 g++ 15+ or another C++17 compiler with `<filesystem>` support

### Compile

```powershell
$env:Path = 'C:\msys64\ucrt64\bin;C:\msys64\usr\bin;' + $env:Path
C:\msys64\ucrt64\bin\g++.exe -std=gnu++17 -O2 -Wall -Wextra -pedantic main.cpp indexer.cpp -o file_indexer.exe -pthread
```

## Run

### Interactive shell

```powershell
.\file_indexer.exe
```

### Index a directory and search once

```powershell
.\file_indexer.exe D:\Path\To\Folder -q thread
```

### Choose thread count

```powershell
.\file_indexer.exe D:\Path\To\Folder -t 8
```

## Commands

Inside the app:

```text
help
index .
files
list
file readme
thread
AND index file
OR index thread
stats
exit
```

### Command notes

- `index <dir>` indexes a directory
- `files` or `list` prints all indexed file paths
- `file <name>` searches indexed file names and paths
- `thread` searches indexed content for a word
- `AND ...` and `OR ...` perform boolean searches
- `"phrase here"` performs exact phrase search
- `stats` prints indexing statistics

## Supported file types

By default, Indexify indexes these extensions:

`.txt`, `.md`, `.cpp`, `.c`, `.h`, `.hpp`, `.py`, `.js`, `.ts`, `.java`, `.go`, `.rs`, `.rb`, `.cs`, `.sh`, `.json`, `.xml`, `.yaml`, `.yml`, `.html`, `.css`, `.log`, `.conf`, `.ini`, `.toml`

## Behavior

- Tokens are lowercased
- Numeric tokens are searchable when they are 2 or more characters long
- Single-character tokens are ignored
- Files that look binary are skipped automatically

## Repository Layout

```text
main.cpp
indexer.cpp
indexer.h
search_shell.h
thread_pool.h
test_indexer.cpp
CMakeLists.txt
README.md
```
