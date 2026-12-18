# DiskLens

**Find where a directory's bytes went.** DiskLens is a read-only C17 command-line analyzer for Windows 11 and Linux. Start with a metadata survey, drill into large subtrees, then verify identical content when the extra I/O is worth it. No account, service, network connection or scripting runtime is required.

```sh
disklens scan .
disklens largest . --directories --top 20
disklens duplicates . --min-size 10MB
disklens dashboard .
```

### Dashboard preview

Illustrative terminal mockup with an expanded directory. Numbers are examples.

```text
 DISKLENS  8.00 GiB   1832 files   148 dirs   0.12s scan + 3.25s verify   0 errors
 ████████████░░░░░░░░░░░░░░ 46.2% disk   132.01 GiB available   1.00 GiB duplicate estimate
 [1 Browse]  2 Directories  3 Files  4 Types  5 Duplicates
 Browse  ./studio
 1 / 5   Size
>     6.00 GiB  ████████░░  75.0%  ▾ projects
      4.00 GiB  █████░░░░░  50.0%      capture.raw
      2.00 GiB  ███░░░░░░░  25.0%    ▸ build
      1.50 GiB  ██░░░░░░░░  18.8%  ▸ media
    512.00 MiB  █░░░░░░░░░   6.2%    notes.zip

 ./studio/projects
 Enter open   Back parent   / search   s sort   r rescan
 Tab views   ? help   q quit
```

## Installation

### Windows 11 x64

For the binary distribution, copy `disklens.exe` into a dedicated folder under your user profile. Run `.\disklens.exe --version` in PowerShell there. To use the command in the current PowerShell session, run `$env:Path += ";" + (Get-Location).Path`. For persistent use, add that folder to your **user** Path under Edit environment variables for your account, then open a new terminal. To uninstall, remove that Path entry and the executable. There is no background process or configuration store.

The supplied cross-build is unsigned. The PE import table lists Windows kernel, CNG and UCRT system components. No MinGW DLL is listed. **Native Windows execution is pending**. Build and run the smoke tests below on your machine before relying on it.

### Build with MSYS2 UCRT64

Open the **MSYS2 UCRT64** shell in the source folder. Start with an up-to-date MSYS2 installation. Use the UCRT64 packages to build a native executable.

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
./build/release/disklens.exe scan . --workers 2
```

For interactive use, open Windows Terminal with a native PowerShell or Command Prompt session. From PowerShell, try `.\build\release\disklens.exe scan "C:\Users"`. Access restrictions can result in exit 3.

### Linux

Build with CMake 3.21+, Ninja, GCC or Clang, pthreads and OpenSSL development headers. For example, on Debian or Ubuntu use the following commands from the source directory.

```sh
sudo apt-get install build-essential cmake ninja-build libssl-dev
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
./build/release/disklens scan .
cmake --install build/release --prefix "$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
```

The packaged Linux x86-64 build uses glibc 2.34+ and libcrypto.so.3. Distribution packages supply the crypto library's dependencies. If you have the binary alone, use `install -Dm755 disklens "$HOME/.local/bin/disklens"`. Add the export line to your shell profile if needed. To uninstall, remove only the installed `disklens` binary and any PATH change made solely for it. Keep shared bin directories intact.

Use `debug` instead of `release` in the configure, build and test commands for a debug build. The `sanitize` preset enables ASan and UBSan on Linux. To select Clang in a separate build directory, run `CC=clang cmake -S . -B build/clang -G Ninja -DCMAKE_BUILD_TYPE=Release`, followed by `cmake --build build/clang` and `ctest --test-dir build/clang`.

## Commands

`disklens COMMAND [DIRECTORY] [OPTIONS]` defaults to the current directory. Use `--help`, `--version` or `benchmark --help`. A directory named with a leading dash can follow `--`.

| Command | What you get |
| --- | --- |
| `scan` | Logical and allocated totals, counts, average, disk capacity, age, extensions and top items |
| `largest` | File and directory rankings. Select one with `--files` or `--directories` |
| `duplicates` | Verified groups, paths and conservative space estimates |
| `extensions` | Counts and bytes by final extension, including an extensionless bucket |
| `empty` | Zero-byte files and physically empty directories |
| `tree` | Lexical hierarchy, accounting sizes and shares of scanned bytes |
| `developer` | Development storage by project and category, plus review guidance |
| `dashboard` | Interactive explorer, global rankings, type chart and duplicate groups |
| `report` | Full analysis on stdout in `--format json` (default), `csv` or `html` |
| `benchmark` | Two timed traversals of the given data, followed by a duplicate pass |

| Option | Semantics |
| --- | --- |
| `--depth N` | Root depth 0. At 1, list direct children without traversing child directories |
| `--exclude GLOB` | Skip matching basenames at any depth. Quote patterns. Repeat up to 64 times. ASCII case folding, `*` matches any sequence, `?` one byte |
| `--workers N` | 1–64 directory workers including the caller. Default 1. Benchmark compares 1 against N, default 4 |
| `--top N` | Per-ranking limit for scan, largest and HTML reports, default 10. Extensions shows all unless limited |
| `--min-size SIZE` | Threshold for duplicates, dashboard, reports and benchmark. Integer bytes, decimal KB through TB or binary KiB through TiB |
| `--bytes` | Exact bytes in text output and dashboard. JSON and CSV always use bytes |
| `--ascii`, `--no-color` | Plain chart and branch symbols, or disable colors. NO_COLOR is respected. Names remain UTF-8 |

```sh
disklens scan . --depth 5 --exclude node_modules --exclude '*.tmp'
disklens tree . --depth 3 --ascii
disklens largest . --files --top 20 --bytes
disklens developer .
disklens report . --format json > ../storage.json
disklens report . --format csv > ../storage.csv
disklens report . --format html > ../storage.html
```

**Redirect reports outside the scanned tree to a fresh path.** Your shell creates or truncates the destination before DiskLens starts. Use a UTF-8 or byte-preserving shell such as Bash, cmd.exe or PowerShell 7.4+. Reports expose filenames and paths. Review before sharing.

JSON includes every entry and summary arrays. CSV emits one row per entry with a group ID, category and project where applicable. CSV quotes strings, doubles quotes and prefixes formula-leading fields with an apostrophe. HTML uses escaped text, local CSS, radio controls for reordering the top rows, collapsible groups and system light/dark preferences. It embeds no scripts or external assets.

Exit codes are 0 for success, 1 for failure including an inaccessible root or failed output, 2 for usage, 3 for incomplete results and 130 for cancellation. Check the status before consuming a report. Diagnostics and terminal progress use stderr.

## Interactive controls

| Keys | Action |
| --- | --- |
| Up / Down | Move selection |
| Enter / Right | Open selected directory |
| Space | Expand or collapse a directory inline in Browse |
| Backspace / Left | Go to parent |
| 1–5 / Tab | Browse, directories, files, types, duplicate groups |
| /, Enter, Esc | Filter visible names live, apply, clear. Types is a fixed distribution |
| s | Cycle size, name and modification date in the first three views |
| r | Rescan from the original root |
| ? / q | Help / quit outside search |
| Ctrl+C | Cancel a scan or quit |

The dashboard performs content verification on startup and rescan. Use a threshold on slow media. Positions and bars adapt to terminal dimensions. Allow at least 38 columns and 11 rows, preferably 96 by 24. ANSI cursor positioning is needed even in monochrome.

## Interpreting results

- File and directory counts are names below the root. Directory sizes sum regular-file contents. The lexical first path of a multiply linked file receives the bytes. Other names contribute zero. Empty-file counts and averages use unique files. Empty-directory counts may include the root.
- Hidden entries are included. A leading dot or the Windows hidden attribute marks an entry. Age uses last modification time. Future timestamps fall in the newest bucket.
- File allocation uses POSIX block counts or Windows allocation size. Directory metadata, alternate data streams and filesystem overhead are excluded. Sparse files, snapshots, compression, quotas and reserved blocks can make the totals differ from volume usage. Disk capacity refers to the root volume. Traversal can cross mounted filesystems.
- Shares use the scan root in text and ranked views, and the open directory in Browse. Nested directory totals overlap. A depth cutoff, exclusion or skipped link can hide content. DiskLens never labels an unvisited directory empty.
- Project markers include package.json, CMakeLists.txt, .git, Cargo.toml, Makefile, go.mod, pyproject.toml and pom.xml. The nearest marked ancestor or the containing folder owns the finding. The outermost matching category wins, so objects under build are counted once. Recognizers cover node_modules, npm/Yarn/pnpm stores, Git data, dist, build, CMake artifacts, coverage, object files and common temporary files. Names are heuristics. Check backups and rebuild instructions with the owner before considering cleanup.

## Architecture and safety

The command parser in `cli.c` feeds an immutable options snapshot to `scan.c`. Platform modules implement enumeration, identity checks, open/read/close operations and thread primitives. Workers publish stable nodes under a mutex. A post-join iterative preorder traversal and reverse accumulation provide totals without recursively consuming the C stack. `analyze.c` indexes extension and project buckets. Text, terminal, dashboard and report modules share these results.

The scan owns 64 KiB arena blocks for nodes and component names. Parent and sibling links borrow them. Full paths are temporary. Indexes, sorted pointer lists and group memberships have independent allocations. A rescan releases the previous snapshot first. Memory scales with entry count and name lengths. File contents use fixed buffers.

### How duplicate verification works

1. Discard aliases, zero-length files and files below the threshold. Sort by size and drop singletons.
2. Hash the first 4 KiB of each candidate and discard unique samples.
3. Stream SHA-256 over remaining candidates using CNG on Windows or OpenSSL EVP on Linux.
4. Compare every potential copy to a representative byte by byte with two 128 KiB buffers. Split mismatches, even if hashes agree.
5. Check identity, size, allocation, link count and timestamps around reads. Reopen paths before accepting the group. Changed or unreadable candidates generate incomplete status.

The estimate credits at most the smaller of logical and allocated bytes per single-link file, credits zero for multiply linked files and reserves the largest credit for a retained copy. Shared extents or snapshots can reduce real savings to zero. DiskLens cannot predict deletion effects.

DiskLens opens files read-only. It never deletes, moves, renames, executes or changes permissions on discovered entries. It skips symlinks, Windows reparse points including junctions, and special files. Duplicate verification, reports, dashboard and benchmark may read substantial data. Filesystem access-time updates are controlled by the OS. No automatic privilege elevation, persistent settings, registry writes, network requests or telemetry are used.

### Limitations and troubleshooting

- Results describe a changing filesystem. There is no atomic snapshot or protection against every concurrent ancestor replacement. Prefer stable, trusted local trees. Virtual filesystems and network shares can expose unusual identities, dynamic contents or slow operations. Cancellation waits for in-flight OS calls.
- Windows directory enumerations use Unicode APIs and extended paths. Windows-specific behavior needs native testing. Volumes without stable file IDs can make alias detection unreliable. Reparse-backed cloud placeholders are skipped.
- Name matching folds ASCII letters. Invalid UTF-8 is replaced for display. CSV, HTML and terminal output also replace controls. JSON escapes ASCII controls. Long tree indentation is capped. Use JSON when a terminal truncates a path.
- For exit 3, review stderr and rescan an accessible subtree. Up to eight detailed warnings are printed. For garbled bars, add `--ascii --no-color`. For a dashboard TTY error, use a native terminal with interactive input and output. Avoid redirection.
- For memory pressure, narrow the root, exclude generated trees or cap depth. The metadata index is in RAM. Worker count limits parallel enumeration. Content verification is serial.
- The standalone Linux binary requires compatible glibc and OpenSSL. Rebuild locally if your loader reports missing symbols or libraries.

## Measured performance

Five warm-cache trials on a Linux cloud overlay with a two-CPU quota, GCC 14.2 release, 16,384 files in 256 directories, 64 MiB total. Median traversal was **28.096 ms at one worker** (583,152 files/s) and **16.811 ms at four** (974,581 files/s). Median verification was **360.035 ms** for 8,192 pairs at 533.28 MiB/s of input reads. Peak process RSS reached 7,925,760 bytes. The Linux binary measured 80,648 bytes. These results are specific to cached synthetic data. Benchmark your actual storage before selecting a worker count.

See [engineering report](ENGINEERING.md), [raw results](docs/benchmark-linux.txt), [contributing](CONTRIBUTING.md), [change history](CHANGELOG.md) and [progress](PROGRESS.md).
