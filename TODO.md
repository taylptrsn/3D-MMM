# 3D-MMM — Feature Roadmap / TODO

Legend:  ✅ done & in tree   ·   🔶 partial / needs verification   ·   ⬜ not started

**Top priority:** cross-tier MIV delay propagation — without it the "zero skew"
guarantee only holds *within* a tier, not across the 3D stack (the method's
core requirement per the M3D-ZST / 3D-MMM problem formulation).

---

## 1. Zero-skew correctness (the core promise)
- ✅ Within-tier skew equalization actually works
  - `bufferDelay` was written but never read (dead code); now wired into `depthFirstDelay`
- ⬜ **Cross-tier MIV delay propagation**  *(biggest gap)*
  - `rootSink.delay` (subtree Elmore delay) is computed & printed but never consumed by the next tier
  - Make MIV-type leaves carry accumulated delay into `depthFirstDelay` / `ZeroSkewMerge`
  - Goal: global (all-tier) zero skew under the Elmore model
- ⬜ Global-skew verification tooling
  - Compute clock-to-sink Elmore delay for every sink across all tiers; report max−min skew
- 🔶 Integration test asserting global all-tier skew  *(needs the delay fix first)*

## 2. Numerical / physical modeling
- ⬜ Elmore delay model fidelity
  - `depthFirstDelay` uses each node's own capacitance; verify vs. standard path-sum Elmore
- ⬜ MIV vs TSV parameter modeling
  - Repo uses TSV-like values (R=0.035 Ω, C=15 fF); paper separates MIV (2 Ω, 0.1 fF) vs TSV (35 mΩ, 100 fF)
- ⬜ Resolve `assignPhysicalCharacteristics` (currently `// WIP`, commented out) — wire in or remove
- ⬜ Buffer sizing / placement optimization (beyond a fixed intrinsic delay)

## 3. Wirelength & power optimization
- ⬜ Look-ahead merging (M3D-ZSTLA) — defer merge/MIV placement one step (~3% wirelength)
- ⬜ MIV / TSV count constraint handling (3D-MMM topology bound)
- ⬜ Power estimation / optimization (paper reports 9–18% power reduction)

## 4. Robustness & edge cases
- ✅ Nearly-identical sink coordinates
  - `adjustNearlyIdenticalCoords` rewritten: shift by (threshold+1), iterate to a fixpoint
    (was a single pass that could leave sinks colliding)
- ✅ Zero-sink input
  - `calculateMedianX/Y` throw on empty; `displayParsedData` guards; `main` fails fast, exit 1
- ✅ Memory leak: cluster wrapper nodes (`deleteClusterWrapper`)
- ✅ Stale output files: `cleanupPreviousFiles` now uses maxZ (was hardcoded 1..10)
- ⬜ Audit remaining edge cases that "may cause an error or infinite loop" (README caveat)

## 5. I/O & usability
- ⬜ Automatic unit conversion on program data input/output (README TODO)
- ⬜ CLI / argument parsing (input path, bound, output dir) beyond the current minimal argv
- ⬜ Clearer error reporting & exit codes across all failure modes

## 6. Visualization & tooling
- ✅ Manhattan routing rendering (`plot_points_and_lines_manhattan`)
- ✅ Contact-sheet overview of all benchmarks (Manhattan-routed)
- 🔶 `clock_tree_visualizer.py` indentation bug (labels/grid set inside the MIV loop)
- ⬜ Optional high-res export (repo script uses dpi=500; batch renders kept at 130 dpi)
- ⬜ Document that exported data stores direct geometry — wirelength is on the
  topology, not the L-shaped Manhattan paths

## 7. Testing & verification
- ✅ Unit tests (geometry, delay helpers, median/min-max guards, `displayParsedData`)
- ✅ Integration tests (tier routing, near-duplicate scenario, empty-sink scenario)
- 🔶 Final green test run + rebuild of `mmm.exe`
- ⬜ Re-run 21 benchmarks, diff vs `runs/summary.csv` (expect only b6/b15 to change)
- ⬜ Regression suite + CI hook
- ⬜ Regenerate `mmm_results.zip` if any numbers move
