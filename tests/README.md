# 3D-MMM Tests

Two test programs, no external dependencies (single-header framework in
`test_framework.hpp`).

## Quick start (Windows)

```bat
cd tests
run_tests.bat
```

Set `GXX` first if `g++` is not on your PATH:

```bat
set GXX=C:\path\to\mingw64\bin\g++.exe
run_tests.bat
```

Exit code 0 = everything passed. Scratch dirs (`_ut_*`, `_it_*`) are created
next to the tests and can be deleted freely.

## What is tested

### `test_unit.cpp` � unit tests for the header modules

| Area | Tests |
|---|---|
| `utilities.hpp` | Manhattan/Euclidean distance, median (odd/even), min/max helpers (+ empty-input throws), `filterPoints`, `roundCoordinates`, `parseInput` (all fields, unit conversion mm/pF/ns→canonical, missing/malformed/truncated throws), `cleanupPreviousFiles` (regression: hardcoded z=1..10 left stale files, `--outdir` routing), Phase 5 CLI parsing (`parseCliArgs` defaults/positionals/options/bad-usage, `cliUsage`, DBSCAN eps/min-pts options), `joinPath`/`ensureOutputDirectory` |
| `tree.hpp` | `areCoordsNearlyIdentical` (regression: same-tier duplicates), `adjustNearlyIdenticalCoords`, `extractSinks`, `findLCA`/`findNodeById`, `Zcut` (all three branches), `calculateWirelength` (known MST values), `AbsTreeGen3D` (empty input, single sink, **coincident-sink regression** that crashed the original with stack overflow, all-same-x/y degenerate geometry), `findNearestFreePoint`, Phase 1: `inheritedDelayBelow` / `collectLeafNodes`, `depthFirstDelay` (MIV inherited delay, ancestor buffer-delay accumulation), `summarizeGlobalDelays`, Phase 2 segment Elmore hand-calculation, `assignChildSegment` MIV/TSV vias, `computeSubtreeDelay`, Phase 3 `enforceMivLimit`, `computeSubtreePower` hand-calculation (incl. buffered leaf) |
| `clustering.hpp` | `regionQuery`, DBSCAN cluster discovery + **noise marking (-1 regression)**, `bound` limiting |
| `dme.hpp` | `findPoints` (4 manhattan directions), `pointInBounds` (edge-inclusive), `fallbackMergePoint` (midpoint + clamping), `radius`/`center`, `zeroSkewTree` merging an MIV leaf with inherited delay against a real leaf (incl. Phase 2 sized buffer on the early subtree only), `tryInsertSizedBuffer` (smallest fitting size, overshoot decline), Phase 3 look-ahead corner choice (both orientations) |

### `test_integration.cpp` � end-to-end binary tests

Runs the compiled `mmm` on synthetic inputs and verifies outputs:

1. **simple** � 6 sinks, single tier
2. **neardup** � near-coincident sinks (the benchmark6/15 crash regression)
3. **multitier** � z = 1, 2, 3 (checks MIV propagation produces all tier files)
4. **single** � one sink (base-case tree)
5. **empty** � zero sinks fail fast with exit code 1 and no tier output
6. **globalskew** � 3 tiers × 2 equal-capacitance sinks; asserts the binary
   reports global all-tier skew over all 6 sinks within the expected bound
   (Phase 1 mechanism; Phase 2 segment-Elmore expectation ~5.5 ps,
   asserted with a 25 ps bound)
7. **cli** � Phase 5: `--outdir` routes log+tier outputs (nothing leaks to
   cwd), `--help` exits 0 with usage, invalid bound exits 2, missing input
   exits 1 with a file-naming message
8. **bound** � Phase 3: `--max-miv-per-tier=1` keeps every tier within the
   topology bound (parsed from the MIVs-per-tier report) with all sinks
   still synthesized/exported

Each verifies: exit code 0, tier file exists and is non-empty, every subtree
block is connected (union-find over unique coordinates), every input sink
appears in the output (tolerance 2.5 for the de-overlap offset), and the log
contains the `Execution time` completion marker (catches silent mid-run death).

## Manual build

```sh
g++ -std=c++11 -O2 -o test_unit.exe test_unit.cpp && ./test_unit.exe
g++ -std=c++11 -O2 -o test_integration.exe test_integration.cpp && ./test_integration.exe ../mmm.exe
```

## Known limitations (found by these tests, not yet fixed)

1. `adjustNearlyIdenticalCoords` is **single-pass** and shifts by (+1,+1),
   which equals the near-identical threshold. A pair separated by exactly
   the threshold (e.g. (115,347)/(114,346)) can therefore end up on
   *identical* coordinates after adjustment. The pipeline is still safe
   because `AbsTreeGen3D`'s degenerate-partition safety net forces an even
   split, but a cleaner fix would shift by (threshold+1, threshold+1).

2. An input with **zero sinks** is undefined behavior: `displayParsedData()`
calls `calculateMedianX/Y` on an empty vector, which indexes out of bounds.
The min/max helpers throw on empty input; the medians do not. Add a guard in
`displayParsedData` (or make the medians throw) if empty-input support is
ever needed.
