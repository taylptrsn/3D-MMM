# CLUSTER DME 3D CLOCK TREE SYNTHESIS PROGRAM

## TODO
- Automatic Unit Conversion on Program Data Input and Output
- ~~Find way to make sure MIV delay/cap from previous tier is not overwritten/is
assigned correctly when calculating merging points of next tier.~~ Done
(Phase 1, TODO.md section 1): MIV sinks carry accumulated delay into the
next tier's delay/merge calculations, and the program reports global
all-tier skew.
- Note: This program is fairly robust, but there are still some edge cases that
may cause it to throw an error or infinite loop!
## FUNCTION
This program implements a clock tree synthesis algorithm for multi-die designs using Zero Skew Merge (ZSM) and Deferred Merge Embedding (DME) techniques. It optimizes clock distribution networks by minimizing wire length while maintaining zero clock skew.

## INPUT
The program reads a benchmark file (e.g., `benchmark0.txt`) with the following format:
- **Line 1**: Layout area dimensions and number of dies
- **Line 2**: Wire resistance (ohm/um) and capacitance (fF/um)
- **Line 3**: Buffer characteristics (resistance, capacitance, delay)
- **Line 4**: TSV/MIV characteristics (resistance, capacitance)
- **Line 5**: Clock source location and output resistance
- **Line 6**: Number of sinks
- **Following lines**: Sink coordinates (x,y,z) and capacitance

## OUTPUT
- Generates a log file with a timestamp containing:
  - Ideal wirelength sum (based on minimum spanning tree of tier, with one MIV)
  - Cluster Zero Skew Tree Wirelength
  - Global (all-tier) skew verification: sinks checked, min/max clock-to-sink
    delay, and max−min skew (also printed to stdout)
  - Execution time
- Provides detailed merging point locations and wire routing information
- Intermediate outputs
  - Clustering Visualization Output text for each tier, used by python utility function /Utilities/clustering_visualizer.py
  - Clock Tree Visualization Output text for each tier, used by python utility function /Utilities/clock_tree_visualizer.py

## DEPENDENCIES
- C++ compiler with C++11 support
- Make build system
- Standard C++ libraries:
  - `<iostream>`
  - `<vector>`
  - `<algorithm>`
  - `<chrono>`
  - `<fstream>`
  - `<map>`
  - `<unordered_map>`

## BUILD
There is no Makefile/CMake; everything is header-only except `main.cpp`, so
compile the single translation unit directly, e.g.:
`g++ -std=c++11 -O2 -o mmm main.cpp`
(on Windows, MinGW g++ works; see `tests/run_tests.bat`.)

## CLI
`mmm [inputFile] [bound] [outputDir] [options]` — see `mmm --help`.
Defaults: input `benchmark10.txt`, bound `150`, output dir `.` (log and
per-tier outputs go there; the directory is created if needed).
Options: `--bound=N`/`--outdir=DIR` (or `--output-dir=DIR`), input-unit
selection `--length-unit=nm|um|mm|m`, `--cap-unit=fF|pF|aF`,
`--time-unit=ps|ns|fs`, and MIV parameters `--miv-resistance=R`
(default 2.0 ohm) / `--miv-capacitance=C` (default 0.1 fF; TSV parameters
come from line 4 of the benchmark file), topology bound
`--max-miv-per-tier=N` (default: use `bound`), and the power operating
point `--voltage=V` (default 1.0) / `--frequency=F` Hz (default 1e9), and
DBSCAN clustering `--dbscan-eps=UM` (default 0.085×layout width) /
`--dbscan-min-pts=N` (default 1) / `--dbscan-adaptive-k=K` (per-tier
density-adaptive eps, e.g. 0.85 for dense designs).
Input values are converted to canonical units
(um, ohm/um, fF/um, ohm, fF, ps) on read; the identity defaults match the
bundled coefficients in `TestCases/`.
Exit codes: 0 = success/help, 1 = input/runtime error, 2 = usage error.


