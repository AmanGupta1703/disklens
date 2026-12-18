# Contributing to DiskLens

Use a dedicated branch and include a reproducer or automated regression test with behavior changes. Describe platform, filesystem, compiler, resource cost and safety implications in the pull request.

## Development loop

Use CMake 3.21 or newer and Ninja. Follow the platform setup in the README.

```sh
cmake --preset debug
cmake --build --preset debug
ctest --preset debug --output-on-failure
```

On Linux also run the following checks.

```sh
cmake --preset sanitize
cmake --build --preset sanitize
ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=halt_on_error=1 ctest --preset sanitize --output-on-failure
```

For race detection use a separate build with `-fsanitize=thread` and run the native test. Keep ThreadSanitizer separate from AddressSanitizer. Use GCC's `-fanalyzer` where available. Format C files with clang-format using the checked-in style. Keep the strict warnings enabled.

## Review checklist

- Keep application code in C17. Put platform operations behind the native adapters and keep OS conditionals out of analysis logic.
- Keep the analyzer read-only. Tests may create and clean their own isolated fixtures. Never point modifying tests at a user-supplied existing directory.
- Document allocations and borrowed pointers. Keep node addresses stable. Join workers before traversing or freeing their results. Test interrupted and empty scans.
- Treat filenames as data. Escape each output format separately. Do not invoke a shell on paths or embed scripts, remote fonts or other active dependencies in reports.
- Check both a native Windows build and Linux before publishing a release. Verify Windows Terminal with Unicode paths, junctions, hard links, long paths and Ctrl+C. Run the Win32 CTest smoke test on NTFS.
- Include reproducible performance information for scanner changes. Report cold versus warm caches, file shape, workers, build flags and memory. Check that totals and groups agree before comparing timings.

CLI tests generate fresh random directories below the test build directory. A failed test may leave a fixture there for investigation. The optional benchmark fixture generator requires a new path and leaves its data for repeated measurements.

The project owner should choose distribution terms before public redistribution. No license grant is implied by this guide.
