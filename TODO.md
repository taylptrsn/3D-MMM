# 3D-MMM — Feature Roadmap / TODO

Legend:  ✅ done & in tree   ·   🔶 partial / needs verification   ·   ⬜ not started

**Phase 1 done:** cross-tier MIV delay propagation, global-skew verification
tooling, and the global-skew integration test (Section 1). Residual measured
skew on the large-capacitance benchmarks is dominated by the Section 2
buffer/Elmore modeling — see the note there.

---

## 1. Zero-skew correctness (the core promise)
- ✅ Within-tier skew equalization actually works
  - `bufferDelay` was written but never read (dead code); now wired into `depthFirstDelay`
- ✅ **Cross-tier MIV delay propagation**
  - `Sink.delay` on MIV sinks is now consumed: `inheritedDelayBelow()` (max
    MIV delay at/below a node) is added by `depthFirstDelay`, whose new
    `accumulatedDelay` parameter also carries ancestor buffer delays down
    to the leaves; `ZeroSkewMerge` therefore compares global arrival times
  - `rootSink` also carries a `representativeId` lineage tag (see below)
- ✅ Global-skew verification tooling
  - `main` records one `SinkDelayRecord` per real sink; each tier adds its
    leaf segment (`elmoreDelay − inheritedDelayBelow(leaf)`) to every sink
    the tier's MIV leaves represent, telescoping across tiers with no
    double counting
  - Prints `Global sinks checked`, min/max, `Global skew (max−min)`, and a
    per-origin-tier breakdown to the log and stdout (`summarizeGlobalDelays`)
- ✅ Integration test asserting global all-tier skew
  - 3-tier × 2-sink equal-capacitance case: asserts all 6 sinks checked
    and measured skew ≈1.05 ps (bound 3 ps). Not near-zero yet — the
    residual is the Section 2 model fidelity item below, by design

## 2. Numerical / physical modeling
- ✅ Elmore delay model fidelity
  - Standard path-sum Elmore now implemented: each edge carries segment
    R (`wireR × Manhattan length`, + via R) and C (`wireC × length`);
    `depthFirstCapacitance` computes loadCap (sink caps + buffer Cin +
    segment caps below); delays accumulate segment terms
    `R_seg·(C_seg/2 + loadCap)` plus buffer contributions along the path.
    Ω·fF products are converted fs→ps (`kOhmFfToPs`); the ZSM tapping
    equation runs in fs internally for dimensional consistency
  - Subtree representative delay redefined as root-to-sink Elmore
    (`Node::subtreeDelay`, max over leaves, incl. inherited MIV delay);
    `rootSink.delay` carries that quantity upward (Phase 1 telescoping
    in `main` unchanged). Merge refresh-after-merge reinstated safely
  - Placement now realizes the solved tapping distances (L-path point in
    the in-range branch; closest candidate in extension branches)
  - *Measured residual:* small-capacitance benchmarks now report
    <1 ps global skew (b0 0.07, b2 0.46, b5 0.008 ps); medium ones
    (b8–b14, b16) 160–810 ps; the generated large-capacitance ones
    (b15, b17–b20, sink caps to ~10⁴ fF from `testcase_generator.py`)
    1.9×10³–7.9×10⁴ ps. Remaining skew is greedy-placement error
    (orientation/extension choices) amplified by those unrealistic caps
    — Phase 3 look-ahead territory. Wirelength regressed on some
    benchmarks vs. the Phase-1 model (e.g. b10 47690→64497), the
    expected trade for realized tapping distances; also Phase 3
- ✅ MIV vs TSV parameter modeling
  - `MIVUnits` separated from `TSVUnits`: paper defaults MIV 2 Ω / 0.1 fF
    (CLI `--miv-resistance/--miv-capacitance`), TSV still from benchmark
    line 4. MIV R is added to the segment into an MIV leaf and MIV C is
    its sink load; TSV R/C apply to z-crossing segments (approximate:
    internal merging points inherit a child's z)
- ✅ Resolve `assignPhysicalCharacteristics` — removed (was dead WIP
  reading the never-filled `Sink::capacitance` field; superseded by
  `assignPhysicalLocations` + the Phase 2 capacitance/delay passes)
- ✅ Buffer sizing / placement optimization (beyond a fixed intrinsic delay)
  - Buffers now placed on the **early-arrival subtree root** (was: common
    parent, delaying both sides) and sized from a {1,2,4,…,64}× library
    derived from the input operating point (Rout∝1/size, Cin∝size):
    smallest size whose inherent delay (`intrinsic + Rout·Cdown`) does
    not overshoot the required equalization delay, remainder stored as
    exact trim. If no size fits, no buffer is inserted (wire extension
    instead) — this removes the Phase-1 cascade failure mode

## 3. Wirelength & power optimization
- ✅ Look-ahead merging (M3D-ZSTLA) — defer merge/MIV placement one step (~3% wirelength)
  - Implemented as deferred L-path corner choice: a merge stores both
    L-path corners on the parent; at the parent merge, each child keeps
    the corner minimizing distance to its sibling (both corners realize
    identical child segment lengths/delays, so only the upward segment
    changes). Review-fix pass: sequential (non-worsening) re-evaluation
    at the parent merge and cross-tier MIV root corner choice in `main`
    (corner closer to the nearest next-tier sink, chosen before export
    so tier files stay consistent). Extension-branch placements carry
    no alt: their candidates realize only one child's distance, so
    deferring them would break segment electricals (caught in review).
    Full cross-tier joint placement would still require keeping
    subtrees alive across tiers
  - Measured vs. pre-look-ahead baseline (21 benchmarks, `runs/summary.csv`):
    total cluster wirelength 1,480,687 → 1,383,828 (**−6.5%**, vs. paper's
    ~3%); skew improved on most large benchmarks (b20 78,791→33,075 ps).
    (Measured under the previous DBSCAN defaults; with the current
    clustering defaults below, the all-benchmark total is 1,365,914.)
  - *Parameter sweep (eps fraction × minPts × density-adaptive, all 21
    benchmarks):* wirelength/skew improve monotonically as eps shrinks,
    but singleton fraction, buffers, runtime and MIV count rise with it
    (the eps→0 limit degenerates to singleton subtrees with trivially
    perfect metrics). Under guardrails (singleton ≤~0.35, exec ≤+15%,
    buffers ≤+25%, power ≤+0.5% vs. eps=width), **eps=0.085·width,
    minPts=1 is the knee**: −1.3% wirelength, median skew 163→90 ps,
    15/21 benchmarks improved. minPts≥2 is dominated in the joint
    minPts×eps×bound sweep too (17–97% noise sinks routed via the
    catch-all group; no tested triple beats its minPts=1 counterpart).
    Density-adaptive eps (`K·sqrt(area/N_tier)`,
    `--dbscan-adaptive-k=0.85`) is the unconstrained winner on dense
    benchmarks (aggregate −9.6% wirelength; b20 skew 33,075→2,082 ps)
    at +60% runtime and 2.7× buffers — opt-in via CLI, default stays
    the fraction form
- ✅ MIV / TSV count constraint handling (3D-MMM topology bound)
  - Actual counts now reported per tier (MIVs inserted = synthesized
    cluster roots; TSV segments = z-crossing edges) in log + stdout
  - Enforcement: `--max-miv-per-tier=N` (default: the `bound` option);
    excess cluster groups merge closest-first via `enforceMivLimit`
    (sink-conserving) before synthesis. Follow-up fix: DBSCAN defaults
    changed from eps=width/minPts=1 (which chained every tier into one
    cluster — no clustering ever happened) to eps=0.085·width/minPts=1
    with `--dbscan-eps/--dbscan-min-pts` overrides; measured ~13
    clusters/tier average across the bundled benchmarks. Noise sinks
    (minPts>1) are now conserved as their own subtree instead of being
    dropped, and clustering CSVs include demoted/noise points
- ✅ Power estimation / optimization (paper reports 9–18% power reduction)
  - Estimation: `computeSubtreePower` reports dynamic power
    `C_switched·V²·f` (activity 1 for clock nets; C from loadCap incl.
    wire + buffer Cin), buffer count, and wirelength per subtree;
    operating point via `--voltage/--frequency` (defaults 1.0 V / 1 GHz).
    Leakage is deliberately not estimated (no parameters in the input
    format; buffer count reported instead)
  - Optimization: smallest-fitting buffer sizes (Phase 2) minimize Cin,
    look-ahead minimizes wirelength/wire-cap, and (review-fix pass) the
    buffer-vs-extension decision is now power-aware: it compares the
    buffer's Cin against the extension wire's added capacitance and
    picks the cheaper, with a 2x significance threshold favoring the
    buffer (wirelength) unless extension is at least 2x cheaper.
    Measured effect across the 21 benchmarks: buffers 408 → 266 (−35%),
    total power 15.857 → 15.783 W (−0.46%), at +5.1% aggregate
    wirelength (1,365,914 → 1,435,478) — a real power-for-wirelength
    trade, softened by the threshold.
    Before that choice aggregate power was flat (+0.02%) because
    sink-cap switching dominates the generated large benchmarks; on
    wire-dominated ones (b10) the improvement is larger. The paper's
    9–18% was against its own baseline without sized buffers; not
    reproduced in aggregate here for the sink-cap reason above

## 4. Robustness & edge cases
- ✅ Nearly-identical sink coordinates
  - `adjustNearlyIdenticalCoords` rewritten: shift by (threshold+1), iterate to a fixpoint
    (was a single pass that could leave sinks colliding)
- ✅ Zero-sink input
  - `calculateMedianX/Y` throw on empty; `displayParsedData` guards; `main` fails fast, exit 1
- ✅ Memory leak: cluster wrapper nodes (`deleteClusterWrapper`)
- ✅ Stale output files: `cleanupPreviousFiles` now uses maxZ (was hardcoded 1..10)
- 🔶 Audit remaining edge cases that "may cause an error or infinite loop" (README caveat)
  - Code review pass (Dec 2026) fixed: non-consecutive/zero-based tiers
    silently dropping MIV chaining (`z-1` lookup → previous-present-tier);
    `ZeroSkewMerge` NaN/UB paths for coincident child roots (zero-length
    wire), non-finite tapping point, and negative sqrt arguments in the
    extension formula; CLI double parsers accepting `nan`/`inf`;
    `parseInput` accepting zero/negative/non-finite physical parameters
    that divide-by-zero downstream. Regression tests added for each
  - Known remaining limitations (documented in code): look-ahead corner
    invariance breaks slightly when free-point nudging moves a merging
    point; TSV z-crossing detection on internal edges is approximate
    (merging points inherit a child's z); uncaught exceptions during
    synthesis still terminate with cout redirected to the log

## 5. I/O & usability
- ✅ Automatic unit conversion on program data input/output (README TODO)
  - Internal model stays canonical (um, ohm/um, fF/um, ohm, fF, ps);
    `parseInput` converts from the CLI-selected input units
    (`--length-unit=nm|um|mm|m`, `--cap-unit=fF|pF|aF`,
    `--time-unit=ps|ns|fs`; defaults identity, so bundled benchmarks are
    unchanged). Verified: benchmark0 expressed in mm/pF/ns reproduces the
    canonical run exactly (wirelength 360/190, skew 0.5285 ps)
- ✅ CLI / argument parsing (input path, bound, output dir) beyond the current minimal argv
  - `mmm [inputFile] [bound] [outputDir] [--bound=N] [--outdir=DIR]
    [--length-unit=…] [--cap-unit=…] [--time-unit=…] [--help]`, all outputs
    (log, tier exports, DBSCAN CSVs) routed to the output directory
    (created recursively). Positional form is backward compatible
- ✅ Clearer error reporting & exit codes across all failure modes
  - 0 = success/help, 1 = input/runtime error, 2 = usage error.
    `parseInput` throws descriptive `runtime_error`s (open failure,
    truncated/malformed lines, negative sink count) instead of `exit(1)`
    mid-stream or silently accepting short files; bound is validated
    (old `atoi` silently turned garbage into 0); empty-cluster guard in
    the per-cluster loop

## 6. Visualization & tooling
- ✅ Manhattan routing rendering (`plot_points_and_lines_manhattan`)
- ✅ Contact-sheet overview of all benchmarks (Manhattan-routed)
- ✅ `clock_tree_visualizer.py` indentation bug (labels/grid set inside the MIV loop)
  - Axes decoration now set once after the point loops in both renderers
    (trees without MIV points previously got no labels/title/grid)
- ✅ Optional high-res export (repo script uses dpi=500; batch renders kept at 130 dpi)
  - Optional trailing `[dpi]` argument on both visualizers
    (`clock_tree_visualizer.py [subdir] [interactive] [dpi]`, default 500;
    `clustering_visualizer.py`, default 100); invalid dpi exits 2.
    Verified: 72 vs 150 dpi renders scale pixel dimensions accordingly
- ✅ Document that exported data stores direct geometry — wirelength is on the
  topology, not the L-shaped Manhattan paths
  - Documented in `Utilities/README.md` ("Exported geometry") and both
    visualizer module docstrings: exports store endpoint pairs only, the
    Manhattan bend is display-only, C++ wirelength sums Manhattan
    parent–child distances over the tree topology

## 7. Testing & verification
- ✅ Unit tests (geometry, delay helpers, median/min-max guards, `displayParsedData`, Phase 1 MIV propagation / buffer accumulation / skew summary / MIV merge, Phase 5 CLI parsing / unit conversion / malformed-input throws / output-dir helpers, Phase 2 segment Elmore hand-calc / MIV+TSV segment vias / buffer sizing / subtreeDelay, Phase 3 look-ahead corner choice / `enforceMivLimit` / power hand-calc)
- ✅ Integration tests (tier routing, near-duplicate scenario, empty-sink scenario, global all-tier skew, Phase 5 CLI `--outdir`/`--help`/exit codes, Phase 3 `--max-miv-per-tier` bound + power/MIV reports)
- 🔶 Final green test run + rebuild of `mmm.exe` (Phases 1+2+3+5+6 verified green under `zig c++ -std=c++11 -O2`: 55 unit tests / 1617 checks, 11 integration tests / 209 checks, all 21 benchmarks exit 0, visualizers run end-to-end at multiple DPIs; re-verify under MinGW g++ when available)
- ✅ Re-run 21 benchmarks, diff vs captured baseline — `runs/summary.csv` now exists (generated by `Utilities/capture_benchmark_summary.py`); pre-look-ahead Phase 3 baseline totals were wirelength 1,480,687 / power 15.856 W, final 1,383,828 (−6.5%) / 15.859 W (+0.02%)
- ⬜ Regression suite + CI hook
- ⬜ Regenerate `mmm_results.zip` if any numbers move
