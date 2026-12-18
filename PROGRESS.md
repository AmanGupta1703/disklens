# DiskLens engineering log
1. Designed a read-only C17 analyzer with a native enumeration layer, a shared directory queue, stable arena nodes, iterative postprocessing and streaming output. Size accounting will be deterministic across worker counts. Use native cryptographic providers and script-free HTML.
2. Initialized local Git, CMake presets and strict warning policy. Next up are platform adapters and scanner. Use the build directory for disposable test data.
3. Implemented native long path enumeration, metadata, disk space, read handles, signal and thread adapters. POSIX syntax checked. Windows runtime tests will run in CI.
4. Implemented bounded directory workers, iterative lexical ordering, arena allocation, exclusion/depth limits, visited identities, hard-link deduplication and bottom-up totals.
5–7. Added size and date rankings, age and extension distributions, project/category attribution and verified duplicate groups. Hash providers are Windows CNG and OpenSSL EVP. File comparisons use two fixed 128 KiB buffers.
8. Added the full command parser, text analyses, benchmark path, progress hooks, exit codes and Unicode Windows entry point. Next: terminal, dashboard and reports.
9. Added alternate-screen dashboard with navigation, size/name/date sorts, search, ranked tabs, group IDs, capacity bars, keyboard help, terminal restoration and resize handling.
10. Implemented streaming JSON, CSV and script-free responsive HTML with CSS sorting. Linux debug build and initial scan/report checks completed.
11. Native and CLI tests, Linux PTY tests, Linux isolated fixture/startup tools, Windows long-path/CNG smoke test and CI matrix added. All 20 Linux sanitizer tests passed including leak detection. New Windows tests await native execution.
12. Initial 16,384-file benchmark found the four-worker run faster on this cached Linux overlay. Keep the one-worker default for general storage. Record final measurements after release review.
13. Reviewed ownership, cancellation, worker publication and report escaping. Replaced per-file statistics arrays with compact label indexes. Added inline tree expansion, preserved escaped JSON controls and improved narrow terminals. Linux Clang release tests passed. GCC analyzer initially clean.
