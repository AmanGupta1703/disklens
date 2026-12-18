# DiskLens 1.0.0 engineering report

## Delivery status

The Linux executable was built and tested locally. The unsigned Windows executable and the Windows-specific smoke test were cross-compiled from Linux. A native Windows run is still required. No repository was pushed, no hosted release was created and no CI results are claimed.

| Artifact | Details |
| --- | --- |
| disklens | Native Linux x86-64 ELF, GCC 14.2 Release, 80,648 bytes |
| disklens.exe | Windows x64 console PE, Clang 19 via Zig 0.14.1 with MinGW/UCRT, optimized and stripped, 94,720 bytes |
| DiskLens-1.0.0-source.zip | Source, CMake files, tests, CI, README, contributor guide and engineering records |
| DiskLens.bundle | Local Git history and branch, restorable with Git |
| SHA256SUMS | Checksums of the distributed files |

The binary Windows imports are confined to Windows kernel, bcrypt and UCRT API sets per objdump. The build tool is unnecessary on the destination machine. The Linux build links glibc and OpenSSL 3 libcrypto. The local libcrypto also loads zlib and zstd. Prefer a native build when targeting another Linux distribution.

## Implemented capabilities

All ten commands use the same metadata model. The survey supports recursive scans, depth limits, repeated glob exclusions, hidden entries, logical and allocated sizes, age and extension statistics, directory percentages, volume capacity and file or directory rankings. The developer view recognizes dependencies, caches, version control data, builds, coverage and temporary files and groups by project and category.

The dashboard offers five keyboard views, inline tree expansion, navigation, substring filtering, sorting, rescan, shortcut help, progress indicators and ASCII or monochrome graphics. Reports stream to stdout. JSON carries summary and entry data, CSV gives per-path accounting and HTML provides offline charts, CSS-based table sorting, group details, theme adaptation and development categories.

## Architecture and resource review

- The parser validates integer ranges and size suffixes before scanning. Diagnostics use stderr. Output failure and incomplete results have distinct status codes.
- The platform layer uses readdir, descriptor-relative metadata, openat2 when available, and component-by-component fallback on Linux. Windows uses wide paths, FindFirstFileExW, Win32 metadata handles, CNG and native synchronization.
- One caller and at most 63 helpers consume a shared queue. A mutex protects publication, shared counters and directory identity tracking. One worker enumerates each directory. It releases the queue lock around operating system I/O. Helpers are joined before ordering and aggregation. Directory enumeration and metadata collection are timed together with ordering and totals.
- A scan owns arena blocks, pointer arrays, aggregate buckets and group arrays. Entries store only a component name plus parent and sibling links. Paths are recreated on demand. Traversal and aggregation are iterative. Preorder assigns hard-link ownership. Postprocessing uses sorted arrays and open-addressed indexes. Resident metadata is O(entries + name bytes). The application has no fixed RAM ceiling.
- Duplicate detection sorts nonempty, non-alias candidates by size, filters by a 4 KiB SHA-256 sample, hashes the entire surviving content and verifies equality byte by byte. Two fixed 128 KiB buffers bound file-content memory. Final reopen checks reduce replacement risk. Estimates exclude multi-link credits and reserve a copy. No removal operation exists.
- Read-only handles, terminal escaping, per-format encoding and explicit cancellation and cleanup paths were reviewed. Fatal allocation failures exit the process, allowing the OS to recover process memory and handles. Terminal cleanup is registered for normal process exit.

## Verification performed

| Check | Observed result |
| --- | --- |
| Fresh Linux build in a new directory | Successful, 20/20 CTest cases passed |
| GCC 14.2 Debug and Release, clean rebuilds | 20/20 each, no compiler warnings observed |
| Linux Clang 19.1.7 Release via Zig cc | 20/20, no compiler warnings observed |
| GCC ASan + UBSan with leak detection enabled | 20/20, no diagnostics |
| GCC ThreadSanitizer | Native suite passed, including 1–16 worker runs |
| GCC -fanalyzer | No diagnostics on Linux application translation units |
| Windows x64 cross-compilation | Executable and Win32 long-path/CNG test linked, no warnings observed in the final cross-build |
| Native Windows / MSYS2 UCRT64 GCC | Pending. Included GitHub Actions job has not been run |
| Interactive Linux PTY | Help, input, rescan, normal quit, SIGINT and terminal flag restoration passed |
| Additional manual checks | Inspected Unicode and ASCII dashboard captures and inline expansion. A live four-worker scan exited 130 on SIGINT |
| Report validation | Parsed a 16,641-entry JSON report and confirmed 8,192 groups and 67,108,864 bytes. Checked formula escaping, HTML injection and JSON control round-trip |
| Offline Chromium rendering | Inspected generated HTML in memory at 1050×840 light and 390×840 dark. Name sorting changed CSS row order in both views |

Native tests cover SHA-256 known-answer data, arithmetic saturation, wildcard and UTF-8 behavior, repeated cleanup, size collisions with identical prefixes and different tails, post-enumeration modification, hard links, FIFO, circular and broken links, denied traversal as a non-root user, empty directories, paths beyond 4,096 bytes and a 5 GiB + 1 byte sparse file. Automated CLI tests include Unicode, whitespace, special characters, thresholds, limits, bad input, every report type and all commands. The sparse test checks metadata only. Modification was injected between enumeration and verification. A hostile race during every possible read was not simulated.

## Reproducible performance measurements

Debian 13 x86-64 cloud overlay, two-CPU cgroup quota, CMake 3.31.6, GCC 14.2 Release, OpenSSL 3.5.7. Five trials used the same warm fixture of 256 directories, each holding 64 files of 4 KiB. Each independent pair shared content. The input totaled 64 MiB. One worker ran first in each trial, followed by four. Peak RSS is process-wide and cumulative within a run. No caches were flushed.

| Metric | Result |
| --- | --- |
| One worker | Median 28.096 ms, 583,152 files/s. Range 25.323–29.319 ms |
| Four workers | Median 16.811 ms, 974,581 files/s. Range 14.946–17.947 ms |
| Verification including sampling, hashing and comparison | Median 360.035 ms, 533.28 MiB/s. Range 339.292–812.354 ms |
| Read volume per verification | 192 MiB including repeat reads, 8,192 confirmed groups |
| Highest measured process RSS | 7,925,760 bytes including duplicate analysis |
| Startup through exit | 1.960 ms mean over 100 invocations of --version, including fork, exec and shutdown |

These short cached trials do not establish performance on Windows, SSDs or rotating drives. The default remains one worker. Verification is serial. See docs/benchmark-linux.txt for unrounded command output.

After building Release on Linux, reproduce with the following commands. The optional fixture tool creates a new directory and refuses an existing target. Use an isolated build directory and reserve 64 MiB plus filesystem overhead.

```sh
cmake --build build/release --target fixture measure
build/release/tests/fixture build/release/perf-data
for i in 1 2 3 4 5; do
  build/release/disklens benchmark build/release/perf-data --workers 4
done
build/release/tests/measure build/release/disklens
```

## Local build and first run

Extract the source archive and enter its top-level directory. Alternatively, restore the local history with `git clone DiskLens.bundle DiskLens`. Install the following build packages for the selected system.

**MSYS2 UCRT64 on Windows 11**

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
./build/release/disklens.exe scan .
```

**Debian or Ubuntu Linux**

```sh
sudo apt-get install build-essential cmake ninja-build libssl-dev
cmake --preset release
cmake --build --preset release
ctest --preset release --output-on-failure
./build/release/disklens scan .
./build/release/disklens dashboard . --min-size 1MiB
```

## Remaining verification and limits

Before a public Windows release, run the UCRT64 GCC job and smoke test on Windows 11. Check long and UNC paths, NTFS allocation, junctions, hidden data, hard links, live writers, sharing violations, Unicode console input, resizing and Ctrl+C restoration in Windows Terminal. Recheck the DLL import list of that build. The cross-build is unsigned and has no native runtime certification.

DiskLens does not create a filesystem snapshot. Entries can move, change or become inaccessible. Windows ancestor substitution races, network filesystem identities, copy-on-write sharing and compressed allocation can affect interpretation. Counts omit skipped links and special objects. Hidden files are included. A definition based on filenames cannot determine whether an artifact is safe to discard. The reports make no such decision.

The release includes no installer, digital signature or project license grant. Choose distribution terms before public publication. See README.md for detailed commands, PATH setup, removal instructions, controls and troubleshooting.
