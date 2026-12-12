// Unit tests for 3D-MMM header modules.
// Build:  g++ -std=c++11 -O2 -o test_unit.exe test_unit.cpp
// Run:    test_unit.exe        (exit code 0 = all passed)
//
// Single translation unit on purpose: globals.hpp defines the global state,
// so it must be included exactly once.
#include "test_framework.hpp"

#include "../globals.hpp"
#include "../utilities.hpp"
#include "../tree.hpp"
#include "../clustering.hpp"
#include "../dme.hpp"

#include <direct.h>  // _getcwd / _chdir / _mkdir (Windows)
#include <cstdio>    // remove()
#include <fstream>
#include <sstream>
#include <set>

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
namespace {

// Silence the library's heavy cout chatter during tests; framework output
// goes to cerr and stays visible.
struct CoutSilencer {
  std::streambuf *saved;
  std::ostringstream devnull;
  CoutSilencer() {
    saved = std::cout.rdbuf();
    std::cout.rdbuf(devnull.rdbuf());
  }
  ~CoutSilencer() { std::cout.rdbuf(saved); }
};

void setDefaults() {
  layout = {1000, 1000, 3};
  wireUnits = {0.1, 0.2};
  bufferUnits = {122, 24, 17};
  tsvUnits = {0.035, 15};
  clockSource = {50, 0, 1, 100};
  mivUnits = MIVUnits(); // Phase 2: paper defaults {2.0 ohm, 0.1 fF}
  clockVoltage = 1.0;    // Phase 3: power operating point defaults
  clockFrequencyHz = 1e9;
  inputUnits = UnitConfig(); // Phase 5: identity conversion by default
  sinks.clear();
}

Sink mkSink(int x, int y, int z = 1, double cap = 10) {
  return Sink(x, y, z, cap);
}

// Runs fn inside a fresh empty scratch dir, then removes it.
template <typename F>
void inScratchDir(const std::string &name, F fn) {
  std::string cmd = "rmdir /s /q " + name + " 2>nul & mkdir " + name;
  std::system(cmd.c_str());
  char cwd[1024];
  _getcwd(cwd, sizeof(cwd));
  _chdir(name.c_str());
  try {
    fn();
  } catch (...) {
    _chdir(cwd);
    throw;
  }
  _chdir(cwd);
  std::system(("rmdir /s /q " + name).c_str());
}

bool fileNonEmpty(const std::string &path) {
  std::ifstream f(path.c_str());
  return f.is_open() && f.seekg(0, std::ios::end).tellg() > 0;
}

// Small hand-built tree:
//        1
//       / \
//      2   3
//         / \
//        4   5
Node *buildSampleTree() {
  Node *n4(new Node({mkSink(40, 40)}, "Gray", 0, 0, false, 4, 40, 40, 1));
  Node *n5(new Node({mkSink(50, 40)}, "Gray", 0, 0, false, 5, 50, 40, 1));
  Node *n3(new Node({}, "Gray", 0, 0, false, 3, 45, 40, 1));
  n3->leftChild = n4;
  n3->rightChild = n5;
  Node *n2(new Node({mkSink(20, 20)}, "Gray", 0, 0, false, 2, 20, 20, 1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 30, 30, 1));
  root->leftChild = n2;
  root->rightChild = n3;
  return root;
}

} // namespace

// ---------------------------------------------------------------------------
// utilities.hpp
// ---------------------------------------------------------------------------

TEST_CASE(manhattanDistance) {
  CHECK_EQ(manhattanDistance(mkSink(0, 0), mkSink(3, 4)), 7);
  CHECK_EQ(manhattanDistance(mkSink(5, 5), mkSink(5, 5)), 0);
  CHECK_EQ(manhattanDistance(mkSink(-2, 3), mkSink(4, -5)), 14);
}

TEST_CASE(euclideanDistance_345) {
  CHECK_CLOSE(euclideanDistance(Point(0, 0), Point(3, 4)), 5.0, 1e-9);
  CHECK_CLOSE(euclideanDistance(Point(1, 1), Point(1, 1)), 0.0, 1e-9);
}

TEST_CASE(median_odd_and_even) {
  std::vector<Sink> odd = {mkSink(5, 9), mkSink(1, 9), mkSink(3, 9)};
  CHECK_EQ(calculateMedianX(odd), 3);
  std::vector<Sink> even = {mkSink(1, 2), mkSink(2, 3), mkSink(8, 4),
                            mkSink(9, 5)};
  // Even count: integer average of the two middle values (2+8)/2 = 5
  CHECK_EQ(calculateMedianX(even), 5);
  std::vector<Sink> ys = {mkSink(0, 7), mkSink(0, 3), mkSink(0, 5)};
  CHECK_EQ(calculateMedianY(ys), 5);
}

TEST_CASE(min_max_and_median_helpers_empty_throws) {
  std::vector<Sink> s = {mkSink(10, 20, 1), mkSink(-5, 30, 2), mkSink(7, 1, 3)};
  CHECK_EQ(getMinX(s), -5);
  CHECK_EQ(getMaxX(s), 10);
  CHECK_EQ(getMinY(s), 1);
  CHECK_EQ(getMaxY(s), 30);
  CHECK_EQ(getMinZ(s), 1);
  CHECK_EQ(getMaxZ(s), 3);
  std::vector<Sink> empty;
  CHECK_THROWS(getMinX(empty));
  CHECK_THROWS(getMaxZ(empty));
  // Regression: the medians used to index an empty vector (UB) on empty
  // input; they now throw consistently with the min/max helpers.
  CHECK_THROWS(calculateMedianX(empty));
  CHECK_THROWS(calculateMedianY(empty));
}

TEST_CASE(displayParsedData_empty_sinks_is_safe) {
  // Regression: with zero sinks this used to call calculateMedianX/Y on an
  // empty vector (out-of-bounds indexing). It must now print a clean
  // "no sinks" summary instead of crashing or throwing.
  setDefaults();
  sinks.clear();
  std::ostringstream captured;
  std::streambuf *saved = std::cout.rdbuf(captured.rdbuf());
  bool threw = false;
  try {
    displayParsedData();
  } catch (...) {
    threw = true;
  }
  std::cout.rdbuf(saved);
  CHECK_FALSE(threw);
  CHECK_TRUE(captured.str().find("no sinks") != std::string::npos);
}

TEST_CASE(filterPoints_drops_near_duplicates) {
  std::vector<Point> pts = {Point(0, 0), Point(0.5, 0),    Point(10, 10),
                            Point(10.4, 10), Point(20, 0)};
  std::vector<Point> kept = filterPoints(pts, 1.0);
  CHECK_EQ(kept.size(), (size_t)3);
  CHECK_EQ(kept[0].x, 0.0);
  CHECK_EQ(kept[1].x, 10.0);
  CHECK_EQ(kept[2].x, 20.0);
}

TEST_CASE(roundCoordinates_mixed_direction) {
  // frac(x) >= .5 -> ceil(x), floor(y);  otherwise floor(x), ceil(y)
  Point a = roundCoordinates(Point(1.7, 2.2));
  CHECK_EQ(a.x, 2.0);
  CHECK_EQ(a.y, 2.0);
  Point b = roundCoordinates(Point(1.2, 2.8));
  CHECK_EQ(b.x, 1.0);
  CHECK_EQ(b.y, 3.0);
}

TEST_CASE(parseInput_reads_every_field) {
  inScratchDir("_ut_parse", [] {
    setDefaults();
    {
      std::ofstream f("input.txt");
      f << "1000 1000 3\n"
        << "0.1 0.2\n"
        << "122 24 17\n"
        << "0.035 15\n"
        << "50 0 1 100\n"
        << "3\n"
        << "100 100 1 50\n"
        << "200 300 2 60\n"
        << "300 200 2 70\n";
    }
    parseInput("input.txt");
    CHECK_EQ(layout.width, 1000.0);
    CHECK_EQ(layout.numDies, 3);
    CHECK_CLOSE(wireUnits.resistance, 0.1, 1e-12);
    CHECK_CLOSE(wireUnits.capacitance, 0.2, 1e-12);
    CHECK_EQ(bufferUnits.outputResistance, 122.0);
    CHECK_EQ(bufferUnits.inputCapacitance, 24.0);
    CHECK_EQ(bufferUnits.intrinsicDelay, 17.0);
    CHECK_CLOSE(tsvUnits.resistance, 0.035, 1e-12);
    CHECK_EQ(tsvUnits.capacitance, 15.0);
    CHECK_EQ(clockSource.x, 50);
    CHECK_EQ(clockSource.z, 1);
    CHECK_EQ(clockSource.outputResistance, 100.0);
    CHECK_EQ(numSinks, 3);
    CHECK_EQ(sinks.size(), (size_t)3);
    CHECK_EQ(sinks[1].x, 200);
    CHECK_EQ(sinks[1].y, 300);
    CHECK_EQ(sinks[1].z, 2);
    CHECK_CLOSE(sinks[1].inputCapacitance, 60.0, 1e-12);
    sinks.clear();
  });
}

// ---------------------------------------------------------------------------
// Phase 5: CLI parsing, unit conversion, output paths, input errors
// ---------------------------------------------------------------------------

TEST_CASE(parseCliArgs_defaults_and_positionals) {
  char a0[] = "mmm";
  char *argv0[] = {a0, nullptr};
  CliOptions opts;
  std::string err;
  CHECK_TRUE(parseCliArgs(1, argv0, opts, err));
  CHECK_EQ(opts.inputFile, std::string("benchmark10.txt"));
  CHECK_EQ(opts.bound, 150);
  CHECK_EQ(opts.outputDir, std::string(""));
  CHECK_CLOSE(opts.mivResistance, 2.0, 1e-12);   // Phase 2 paper defaults
  CHECK_CLOSE(opts.mivCapacitance, 0.1, 1e-12);
  CHECK_FALSE(opts.showHelp);

  // Backward-compatible positional form: mmm [input] [bound] [outputDir]
  char a1[] = "bench.txt";
  char a2[] = "42";
  char a3[] = "outdir";
  char *argv1[] = {a0, a1, a2, a3, nullptr};
  CHECK_TRUE(parseCliArgs(4, argv1, opts, err));
  CHECK_EQ(opts.inputFile, std::string("bench.txt"));
  CHECK_EQ(opts.bound, 42);
  CHECK_EQ(opts.outputDir, std::string("outdir"));
}

TEST_CASE(parseCliArgs_options_units_and_help) {
  char a0[] = "mmm";
  char a1[] = "in.txt";
  char a2[] = "--bound=7";
  char a3[] = "--outdir=results";
  char a4[] = "--length-unit=mm";
  char a5[] = "--cap-unit=pF";
  char a6[] = "--time-unit=ns";
  char *argv1[] = {a0, a1, a2, a3, a4, a5, a6, nullptr};
  CliOptions opts;
  std::string err;
  CHECK_TRUE(parseCliArgs(7, argv1, opts, err));
  CHECK_EQ(opts.inputFile, std::string("in.txt"));
  CHECK_EQ(opts.bound, 7);
  CHECK_EQ(opts.outputDir, std::string("results"));
  CHECK_CLOSE(opts.units.lengthToUm, 1000.0, 1e-12);
  CHECK_CLOSE(opts.units.capacitanceToFf, 1000.0, 1e-12);
  CHECK_CLOSE(opts.units.timeToPs, 1000.0, 1e-12);
  CHECK_EQ(opts.units.lengthUnit, std::string("mm"));

  // `--name value` separate form, nm/af/fs factors (case-insensitive)
  char b1[] = "--bound";
  char b2[] = "9";
  char b3[] = "--length-unit";
  char b4[] = "NM";
  char b5[] = "--cap-unit=aF";
  char b6[] = "--time-unit=fs";
  char *argv2[] = {a0, b1, b2, b3, b4, b5, b6, nullptr};
  CHECK_TRUE(parseCliArgs(7, argv2, opts, err));
  CHECK_EQ(opts.bound, 9);
  CHECK_CLOSE(opts.units.lengthToUm, 0.001, 1e-15);
  CHECK_CLOSE(opts.units.capacitanceToFf, 0.001, 1e-15);
  CHECK_CLOSE(opts.units.timeToPs, 0.001, 1e-15);

  // Phase 2: MIV overrides (both forms)
  char m1[] = "--miv-resistance=0.5";
  char m2[] = "--miv-capacitance";
  char m3[] = "15";
  char *argv4[] = {a0, m1, m2, m3, nullptr};
  CHECK_TRUE(parseCliArgs(4, argv4, opts, err));
  CHECK_CLOSE(opts.mivResistance, 0.5, 1e-12);
  CHECK_CLOSE(opts.mivCapacitance, 15.0, 1e-12);
  { // negative MIV value rejected
    char bad[] = "--miv-resistance=-1";
    char *av[] = {a0, bad, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
  }

  // Phase 3: topology bound + power operating point
  char p1[] = "--max-miv-per-tier=3";
  char p2[] = "--voltage=0.9";
  char p3[] = "--frequency=2e9";
  char *argv5[] = {a0, p1, p2, p3, nullptr};
  CHECK_TRUE(parseCliArgs(4, argv5, opts, err));
  CHECK_EQ(opts.maxMivPerTier, 3);
  CHECK_CLOSE(opts.voltage, 0.9, 1e-12);
  CHECK_CLOSE(opts.frequencyHz, 2e9, 1e-3);
  { // negative bound / non-positive voltage rejected
    char bad1[] = "--max-miv-per-tier=-1";
    char *av[] = {a0, bad1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
    char bad2[] = "--voltage=0";
    char *av2[] = {a0, bad2, nullptr};
    CHECK_FALSE(parseCliArgs(2, av2, opts, err));
  }

  // DBSCAN parameters: defaults are eps-unset (0 -> 0.085*width in main)
  // and minPts 1; overrides parse, invalid values rejected.
  CHECK_CLOSE(opts.dbscanEpsUm, 0.0, 1e-12);
  CHECK_EQ(opts.dbscanMinPts, 1);
  {
    char d1[] = "--dbscan-eps=42.5";
    char d2[] = "--dbscan-min-pts=3";
    char *av[] = {a0, d1, d2, nullptr};
    CHECK_TRUE(parseCliArgs(3, av, opts, err));
    CHECK_CLOSE(opts.dbscanEpsUm, 42.5, 1e-12);
    CHECK_EQ(opts.dbscanMinPts, 3);
    char bad1[] = "--dbscan-eps=0";
    char *av2[] = {a0, bad1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av2, opts, err));
    char bad2[] = "--dbscan-min-pts=0";
    char *av3[] = {a0, bad2, nullptr};
    CHECK_FALSE(parseCliArgs(2, av3, opts, err));
    char d3[] = "--dbscan-adaptive-k=0.85";
    char *av4[] = {a0, d3, nullptr};
    CHECK_TRUE(parseCliArgs(2, av4, opts, err));
    CHECK_CLOSE(opts.dbscanAdaptiveK, 0.85, 1e-12);
    char bad3[] = "--dbscan-adaptive-k=-1";
    char *av5[] = {a0, bad3, nullptr};
    CHECK_FALSE(parseCliArgs(2, av5, opts, err));
    // strtod accepts nan/inf tokens; parsers must reject non-finite
    char bad4[] = "--voltage=nan";
    char *av6[] = {a0, bad4, nullptr};
    CHECK_FALSE(parseCliArgs(2, av6, opts, err));
    char bad5[] = "--dbscan-eps=inf";
    char *av7[] = {a0, bad5, nullptr};
    CHECK_FALSE(parseCliArgs(2, av7, opts, err));
  }

  char h1[] = "--help";
  char *argv3[] = {a0, h1, nullptr};
  CHECK_TRUE(parseCliArgs(2, argv3, opts, err));
  CHECK_TRUE(opts.showHelp);
}

TEST_CASE(parseCliArgs_rejects_bad_usage) {
  char a0[] = "mmm";
  CliOptions opts;
  std::string err;
  { // unknown option
    char b1[] = "--frobnicate";
    char *av[] = {a0, b1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
    CHECK_FALSE(err.empty());
  }
  { // non-numeric bound (old atoi() silently made this 0)
    char b1[] = "in.txt";
    char b2[] = "abc";
    char *av[] = {a0, b1, b2, nullptr};
    CHECK_FALSE(parseCliArgs(3, av, opts, err));
  }
  { // zero / negative bound
    char b1[] = "--bound=0";
    char *av[] = {a0, b1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
    char c1[] = "--bound=-3";
    char *av2[] = {a0, c1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av2, opts, err));
  }
  { // missing option value
    char b1[] = "--bound";
    char *av[] = {a0, b1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
  }
  { // unknown unit
    char b1[] = "--length-unit=yard";
    char *av[] = {a0, b1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av, opts, err));
    char c1[] = "--cap-unit=farad";
    char *av2[] = {a0, c1, nullptr};
    CHECK_FALSE(parseCliArgs(2, av2, opts, err));
  }
  { // too many positionals
    char b1[] = "a", b2[] = "1", b3[] = "o", b4[] = "extra";
    char *av[] = {a0, b1, b2, b3, b4, nullptr};
    CHECK_FALSE(parseCliArgs(5, av, opts, err));
  }
  std::string usage = cliUsage("mmm");
  CHECK_TRUE(usage.find("Usage:") != std::string::npos);
  CHECK_TRUE(usage.find("--outdir") != std::string::npos);
  CHECK_TRUE(usage.find("Exit codes") != std::string::npos);
}

TEST_CASE(parseInput_converts_units_to_canonical) {
  inScratchDir("_ut_units", [] {
    setDefaults();
    std::string err;
    CHECK_TRUE(unitConfigForNames("mm", "pF", "ns", inputUnits, err));
    {
      std::ofstream f("input.txt");
      f << "0.1 0.2 3\n"        // layout: mm, dies
        << "500 0.003\n"        // wire: ohm/mm, pF/mm
        << "122 0.024 0.017\n"  // buffer: ohm, pF, ns
        << "0.035 0.015\n"      // TSV: ohm, pF
        << "0.05 0 1 100\n"     // clock: mm, mm, z, ohm
        << "2\n"
        << "0.1 0.2 1 0.01\n"   // sink: mm, mm, z, pF
        << "1 2 2 0.02\n";
    }
    parseInput("input.txt");
    CHECK_CLOSE(layout.width, 100.0, 1e-9);
    CHECK_CLOSE(layout.height, 200.0, 1e-9);
    CHECK_CLOSE(wireUnits.resistance, 0.5, 1e-12);     // 500 ohm/mm
    CHECK_CLOSE(wireUnits.capacitance, 0.003, 1e-15);  // 3 fF/mm
    CHECK_CLOSE(bufferUnits.inputCapacitance, 24.0, 1e-9);
    CHECK_CLOSE(bufferUnits.intrinsicDelay, 17.0, 1e-9);
    CHECK_CLOSE(tsvUnits.capacitance, 15.0, 1e-9);
    CHECK_EQ(clockSource.x, 50);
    CHECK_EQ(sinks.size(), (size_t)2);
    CHECK_EQ(sinks[0].x, 100);
    CHECK_EQ(sinks[0].y, 200);
    CHECK_CLOSE(sinks[0].inputCapacitance, 10.0, 1e-9);
    CHECK_EQ(sinks[1].x, 1000);
    CHECK_CLOSE(sinks[1].inputCapacitance, 20.0, 1e-9);
    inputUnits = UnitConfig(); // reset for later tests
    sinks.clear();
  });
}

TEST_CASE(parseInput_missing_and_malformed_throws) {
  // Phase 5: failures throw std::runtime_error (main maps to exit 1)
  // instead of exit(1) mid-stream or silently accepting short files.
  setDefaults();
  CHECK_THROWS(parseInput("does_not_exist_xyz_123.txt"));
  inScratchDir("_ut_parse_bad", [] {
    setDefaults();
    {
      std::ofstream f("truncated.txt");
      f << "1000 1000 3\n0.1 0.2\n"; // stops after the wire line
    }
    CHECK_THROWS(parseInput("truncated.txt"));
    {
      std::ofstream f("short_sinks.txt");
      f << "1000 1000 3\n0.1 0.2\n122 24 17\n0.035 15\n50 0 1 100\n"
        << "2\n100 100 1 10\n"; // promises 2 sinks, gives 1
    }
    CHECK_THROWS(parseInput("short_sinks.txt"));
    {
      std::ofstream f("negative.txt");
      f << "1000 1000 3\n0.1 0.2\n122 24 17\n0.035 15\n50 0 1 100\n-4\n";
    }
    CHECK_THROWS(parseInput("negative.txt"));
    { // zero wire resistance: ZSM equations divide by it (review fix)
      std::ofstream f("zerowire.txt");
      f << "1000 1000 3\n0 0.2\n122 24 17\n0.035 15\n50 0 1 100\n1\n"
        << "10 10 1 10\n";
    }
    CHECK_THROWS(parseInput("zerowire.txt"));
    { // negative sink capacitance
      std::ofstream f("negcap.txt");
      f << "1000 1000 3\n0.1 0.2\n122 24 17\n0.035 15\n50 0 1 100\n1\n"
        << "10 10 1 -5\n";
    }
    CHECK_THROWS(parseInput("negcap.txt"));
    { // non-finite layout dimension token
      std::ofstream f("inf.txt");
      f << "inf 1000 3\n0.1 0.2\n122 24 17\n0.035 15\n50 0 1 100\n1\n"
        << "10 10 1 10\n";
    }
    CHECK_THROWS(parseInput("inf.txt"));
    sinks.clear();
  });
}

TEST_CASE(joinPath_and_ensureOutputDirectory) {
  CHECK_EQ(joinPath("", "a.txt"), std::string("a.txt"));
  CHECK_EQ(joinPath("out", "a.txt"), std::string("out/a.txt"));
  CHECK_EQ(joinPath("out/", "a.txt"), std::string("out/a.txt"));
  CHECK_EQ(joinPath("out\\", "a.txt"), std::string("out\\a.txt"));
  CHECK_TRUE(ensureOutputDirectory("")); // cwd always ok
  inScratchDir("_ut_outdir", [] {
    CHECK_TRUE(ensureOutputDirectory("a/b/c"));
    CHECK_TRUE(ensureOutputDirectory("a/b/c")); // idempotent
    CHECK_TRUE(ensureOutputDirectory("a/b/"));  // trailing slash ok
    { std::ofstream f("afile"); f << "x"; }
    CHECK_FALSE(ensureOutputDirectory("afile/sub")); // not a directory
  });
}

TEST_CASE(cleanupPreviousFiles_uses_given_maxZ) {
  // Regression: the original hardcoded z in 1..10, so tiers above 10 left
  // stale files that append-mode exporters then mixed into new results.
  inScratchDir("_ut_cleanup", [] {
    for (int z = 1; z <= 12; ++z) {
      std::ofstream(("zeroskew_points_and_lines_z_" + std::to_string(z) + ".txt").c_str()) << "x";
      std::ofstream(("dbscan_results_z_" + std::to_string(z) + ".csv").c_str()) << "x";
    }
    cleanupPreviousFiles(12);
    for (int z = 1; z <= 12; ++z) {
      CHECK_FALSE(fileNonEmpty("zeroskew_points_and_lines_z_" + std::to_string(z) + ".txt"));
      CHECK_FALSE(fileNonEmpty("dbscan_results_z_" + std::to_string(z) + ".csv"));
    }
  });
}

// ---------------------------------------------------------------------------
// tree.hpp
// ---------------------------------------------------------------------------

TEST_CASE(areCoordsNearlyIdentical_same_tier_regression) {
  // Regression: the original also required s1.z != s2.z, so same-tier sinks
  // with identical (x,y) were never separated -> infinite recursion.
  CHECK_TRUE(areCoordsNearlyIdentical(mkSink(5, 5, 1), mkSink(5, 5, 1)));
  CHECK_TRUE(areCoordsNearlyIdentical(mkSink(5, 5, 2), mkSink(6, 6, 2)));
  CHECK_FALSE(areCoordsNearlyIdentical(mkSink(0, 0, 1), mkSink(3, 0, 1)));
  CHECK_FALSE(areCoordsNearlyIdentical(mkSink(0, 0, 1), mkSink(0, 2, 1)));
  CHECK_TRUE(areCoordsNearlyIdentical(mkSink(0, 0, 1), mkSink(2, 0, 1), 2));
}

TEST_CASE(adjustNearlyIdenticalCoords_threshold_pair_no_longer_collides) {
  // Regression: the original was single-pass and shifted by exactly (+1,+1)
  // = the threshold distance, so a pair at precisely threshold separation
  // landed on IDENTICAL coordinates after the move:
  // (115,347)/(114,346) -> both (115,347).
  std::vector<Sink> two = {mkSink(115, 347), mkSink(114, 346)};
  std::vector<Sink> adj = adjustNearlyIdenticalCoords(two);
  CHECK_EQ(adj.size(), (size_t)2);
  CHECK_FALSE(areCoordsNearlyIdentical(adj[0], adj[1]));
  CHECK_TRUE(adj[0].x != adj[1].x || adj[0].y != adj[1].y);
  // The trigger sink (earliest index) is never moved; only later sinks shift.
  CHECK_EQ(adj[0].x, 115);
  CHECK_EQ(adj[0].y, 347);
}

TEST_CASE(adjustNearlyIdenticalCoords_earlier_sink_trap) {
  // Regression: a single pass can shift a sink onto an EARLIER sink that
  // was already compared and never revisited. With one (+2,+2) pass,
  // {(3,3),(0,0),(1,1)} would end as {(3,3),(0,0),(3,3)} - identical again.
  // The fixpoint loop re-checks and separates them fully.
  std::vector<Sink> trap = {mkSink(3, 3), mkSink(0, 0), mkSink(1, 1)};
  std::vector<Sink> adj = adjustNearlyIdenticalCoords(trap);
  std::set<std::pair<int, int>> seen;
  for (const auto &s : adj)
    seen.insert({s.x, s.y});
  CHECK_EQ(seen.size(), (size_t)3);
  for (size_t a = 0; a < adj.size(); ++a)
    for (size_t b = a + 1; b < adj.size(); ++b)
      CHECK_FALSE(areCoordsNearlyIdentical(adj[a], adj[b]));
}

TEST_CASE(adjustNearlyIdenticalCoords_preserves_and_separates) {
  // Far-apart sinks must be untouched.
  std::vector<Sink> far = {mkSink(0, 0), mkSink(900, 900)};
  std::vector<Sink> adjFar = adjustNearlyIdenticalCoords(far);
  CHECK_EQ(adjFar[0].x, 0);
  CHECK_EQ(adjFar[0].y, 0);
  CHECK_EQ(adjFar[1].x, 900);
  CHECK_EQ(adjFar[1].y, 900);

  // Three coincident sinks end up on distinct, well-separated coordinates.
  std::vector<Sink> three = {mkSink(5, 5), mkSink(5, 5), mkSink(5, 5)};
  std::vector<Sink> adj3 = adjustNearlyIdenticalCoords(three);
  std::set<std::pair<int, int>> seen;
  for (const auto &s : adj3)
    seen.insert({s.x, s.y});
  CHECK_EQ(seen.size(), (size_t)3);
  for (size_t a = 0; a < adj3.size(); ++a)
    for (size_t b = a + 1; b < adj3.size(); ++b)
      CHECK_FALSE(areCoordsNearlyIdentical(adj3[a], adj3[b]));
}

TEST_CASE(adjustNearlyIdenticalCoords_dense_random_postcondition) {
  // Property test (fixed seed): on dense random configurations the fixpoint
  // loop must always reach a state where no two sinks are within the
  // threshold - which also proves the pass cap is never hit in practice.
  unsigned seed = 12345u;
  auto rnd = [&seed]() {
    seed = seed * 1103515245u + 12345u;
    return (seed >> 16) & 0x7fffu;
  };
  for (int iter = 0; iter < 150; ++iter) {
    int n = 2 + (int)(rnd() % 5); // 2..6 sinks
    std::vector<Sink> pts;
    for (int k = 0; k < n; ++k)
      pts.push_back(mkSink((int)(rnd() % 12), (int)(rnd() % 12)));
    std::vector<Sink> adj = adjustNearlyIdenticalCoords(pts);
    CHECK_EQ(adj.size(), pts.size());
    for (size_t a = 0; a < adj.size(); ++a)
      for (size_t b = a + 1; b < adj.size(); ++b)
        CHECK_FALSE(areCoordsNearlyIdentical(adj[a], adj[b]));
  }
}

TEST_CASE(extractSinks_collects_all_leaves) {
  Node *root = buildSampleTree();
  std::vector<Sink> out;
  extractSinks(root, out);
  CHECK_EQ(out.size(), (size_t)3); // 20,20 / 40,40 / 50,40
  std::set<int> xs;
  for (const auto &s : out)
    xs.insert(s.x);
  CHECK_EQ(xs.count(20), (size_t)1);
  CHECK_EQ(xs.count(40), (size_t)1);
  CHECK_EQ(xs.count(50), (size_t)1);
  deleteTree(root);
}

TEST_CASE(findLCA_and_findNodeById) {
  Node *root = buildSampleTree();
  CHECK_EQ(findLCA(root, 4, 5)->id, 3);
  CHECK_EQ(findLCA(root, 2, 4)->id, 1);
  CHECK_EQ(findLCA(root, 2, 3)->id, 1);
  CHECK_TRUE(findNodeById(root, 4) != nullptr);
  CHECK_EQ(findNodeById(root, 4)->id, 4);
  CHECK_TRUE(findNodeById(root, 99) == nullptr);
  deleteTree(root);
}

TEST_CASE(zcut_source_below_min) {
  std::vector<Sink> s = {mkSink(0, 0, 1), mkSink(0, 0, 2), mkSink(0, 0, 3)};
  ClockSource zs = {50, 0, 0, 100}; // z = 0 <= Zmin(1)
  std::vector<Sink> st, sb;
  Zcut(s, zs, st, sb);
  CHECK_EQ(sb.size(), (size_t)1); // z == Zmin goes bottom
  CHECK_EQ(sb[0].z, 1);
  CHECK_EQ(st.size(), (size_t)2);
}

TEST_CASE(zcut_source_above_max) {
  std::vector<Sink> s = {mkSink(0, 0, 1), mkSink(0, 0, 2), mkSink(0, 0, 3)};
  ClockSource zs = {50, 0, 5, 100}; // z = 5 >= Zmax(3)
  std::vector<Sink> st, sb;
  Zcut(s, zs, st, sb);
  CHECK_EQ(st.size(), (size_t)1); // z == Zmax goes top
  CHECK_EQ(st[0].z, 3);
  CHECK_EQ(sb.size(), (size_t)2);
}

TEST_CASE(zcut_source_in_middle) {
  std::vector<Sink> s = {mkSink(0, 0, 1), mkSink(0, 0, 2), mkSink(0, 0, 3)};
  ClockSource zs = {50, 0, 2, 100}; // Zmin < 2 < Zmax
  std::vector<Sink> st, sb;
  Zcut(s, zs, st, sb);
  CHECK_EQ(st.size(), (size_t)2); // z >= Zs -> top
  CHECK_EQ(sb.size(), (size_t)1); // z <  Zs -> bottom
  CHECK_EQ(sb[0].z, 1);
}

TEST_CASE(calculateWirelength_known_values) {
  CHECK_EQ(calculateWirelength({}), 0);
  CHECK_EQ(calculateWirelength({mkSink(5, 5)}), 0);
  std::vector<Sink> line = {mkSink(0, 0), mkSink(10, 0), mkSink(20, 0)};
  CHECK_EQ(calculateWirelength(line), 20); // MST of a path = 10 + 10
  std::vector<Sink> square = {mkSink(0, 0),  mkSink(10, 0),
                              mkSink(10, 10), mkSink(0, 10)};
  CHECK_EQ(calculateWirelength(square), 30); // 3 edges of 10
}

TEST_CASE(absTreeGen3D_empty_returns_null) {
  setDefaults();
  Node *root = AbsTreeGen3D({}, 150);
  CHECK_TRUE(root == nullptr); // Regression: original crashed in getMinX
}

TEST_CASE(absTreeGen3D_single_sink_is_leaf) {
  setDefaults();
  Node *root = AbsTreeGen3D({mkSink(123, 456)}, 150);
  CHECK_TRUE(root != nullptr);
  CHECK_EQ(root->sinks.size(), (size_t)1);
  CHECK_EQ(root->sinks[0].x, 123);
  deleteTree(root);
}

TEST_CASE(absTreeGen3D_coincident_sinks_do_not_hang) {
  // Regression for the benchmark6/benchmark15 crashes: near-coincident
  // sinks used to send the median partition into infinite recursion
  // (stack overflow, exit code 0xC0000409) with silent data loss.
  setDefaults();
  std::vector<Sink> s = {mkSink(115, 347), mkSink(114, 346), mkSink(115, 346),
                         mkSink(400, 400), mkSink(800, 200), mkSink(600, 900)};
  Node *root = AbsTreeGen3D(s, 150);
  CHECK_TRUE(root != nullptr);
  std::vector<Sink> out;
  extractSinks(root, out);
  CHECK_EQ(out.size(), s.size()); // every sink survives exactly once
  deleteTree(root);
}

TEST_CASE(absTreeGen3D_all_same_x_and_y_terminates) {
  // Degenerate geometry: only z differs. Original: infinite recursion.
  setDefaults();
  std::vector<Sink> s = {mkSink(7, 7, 1), mkSink(7, 7, 2), mkSink(7, 7, 3),
                         mkSink(7, 7, 1), mkSink(7, 7, 2)};
  Node *root = AbsTreeGen3D(s, 150);
  CHECK_TRUE(root != nullptr);
  std::vector<Sink> out;
  extractSinks(root, out);
  CHECK_EQ(out.size(), s.size());
  deleteTree(root);
}

TEST_CASE(findNearestFreePoint_moves_off_used_leaf) {
  setDefaults();
  Node *leaf = new Node({mkSink(10, 10)}, "Gray", 0, 0, false, 1, 10, 10, 1);
  Point used = findNearestFreePoint(leaf, Point(10, 10));
  CHECK_FALSE(used.x == 10 && used.y == 10);
  Point free_ = findNearestFreePoint(leaf, Point(500, 500));
  CHECK_TRUE(free_.x == 500 && free_.y == 500);
  deleteTree(leaf);
}

// ---------------------------------------------------------------------------
// Phase 1: cross-tier MIV delay propagation + global-skew verification
// ---------------------------------------------------------------------------

TEST_CASE(inheritedDelayBelow_miv_leaves_only_max_wins) {
  setDefaults();
  Sink mivA = mkSink(0, 0, 1, 15);
  mivA.sink_type = "MIV";
  mivA.delay = 30;
  mivA.representativeId = 1;
  Sink mivB = mkSink(10, 0, 1, 15);
  mivB.sink_type = "MIV";
  mivB.delay = 10;
  Sink real = mkSink(20, 0, 1, 15);
  real.delay = 999; // ignored: accumulated delay only rides on MIV sinks
  Node *leafA(new Node({mivA}, "Gray", 0, 0, false, 2, 0, 0, 1));
  Node *leafB(new Node({mivB}, "Gray", 0, 0, false, 3, 10, 0, 1));
  Node *leafR(new Node({real}, "Gray", 0, 0, false, 4, 20, 0, 1));
  Node *inner(new Node({}, "Gray", 0, 0, false, 5, 5, 0, 1));
  inner->leftChild = leafA;
  inner->rightChild = leafB;
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 10, 0, 1));
  root->leftChild = inner;
  root->rightChild = leafR;
  CHECK_CLOSE(inheritedDelayBelow(leafA), 30.0, 1e-9);
  CHECK_CLOSE(inheritedDelayBelow(leafR), 0.0, 1e-9);
  CHECK_CLOSE(inheritedDelayBelow(inner), 30.0, 1e-9); // max below
  CHECK_CLOSE(inheritedDelayBelow(root), 30.0, 1e-9);
  CHECK_CLOSE(inheritedDelayBelow(nullptr), 0.0, 1e-9);
  std::vector<Node *> leaves;
  collectLeafNodes(root, leaves);
  CHECK_EQ(leaves.size(), (size_t)3);
  deleteTree(root);
}

TEST_CASE(depthFirstDelay_miv_leaf_carries_inherited_delay) {
  // Phase-1 behavior under the Phase-2 model: an MIV leaf's accumulated
  // delay from the tier below shows up in its Elmore delay and in the
  // subtree delay of ancestors. With no segments assigned yet (wire
  // terms are zero), the MIV leaf delay is exactly the inherited delay.
  setDefaults();
  Sink miv = mkSink(100, 100, 1, 15);
  miv.sink_type = "MIV";
  miv.delay = 100;
  miv.representativeId = 7;
  Node *mivLeaf(new Node({miv}, "Gray", 0, 0, false, 2, 100, 100, 2));
  Node *realLeaf(new Node({mkSink(500, 100, 2, 15)}, "Gray", 0, 0, false, 3,
                          500, 100, 2));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 300, 100, 2));
  root->leftChild = mivLeaf;
  root->rightChild = realLeaf;
  depthFirstCapacitance(root);
  depthFirstDelay(root);
  CHECK_CLOSE(mivLeaf->elmoreDelay, 100.0, 1e-9);
  CHECK_CLOSE(realLeaf->elmoreDelay, 0.0, 1e-9);
  CHECK_CLOSE(root->elmoreDelay, 100.0, 1e-9); // path(0) + inherited max
  CHECK_CLOSE(getNodeDelay(root, mivLeaf->id), 100.0, 1e-9);
  // main()'s per-tier segment = leaf delay minus inherited delay:
  CHECK_CLOSE(mivLeaf->elmoreDelay - inheritedDelayBelow(mivLeaf), 0.0,
              1e-9);
  // Phase-2 subtree delay (root-to-sinks) agrees:
  CHECK_CLOSE(computeSubtreeDelay(root), 100.0, 1e-9);
  CHECK_CLOSE(mivLeaf->subtreeDelay, 100.0, 1e-9);
  deleteTree(root);
}

TEST_CASE(depthFirstDelay_buffer_delay_accumulates_to_descendants) {
  // A buffer at an internal node delays the sinks below it, not just the
  // buffered node: its delay travels down the path. Phase-2 semantics:
  // bufferDelayAt = intrinsic (17) + trim (bufferDelay) + Rout*load
  // (Rout zeroed here to isolate the accumulation).
  setDefaults();
  bufferUnits.outputResistance = 0.0;
  Node *leaf(new Node({mkSink(10, 0, 1, 10)}, "Gray", 0, 0, false, 3, 10, 0,
                      1));
  Node *buffered(new Node({}, "Gray", 0, 0, true, 2, 10, 0, 1));
  buffered->bufferDelay = 50; // trim (ps)
  buffered->leftChild = leaf;
  Node *other(new Node({mkSink(20, 0, 1, 10)}, "Gray", 0, 0, false, 4, 20, 0,
                       1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 15, 0, 1));
  root->leftChild = buffered;
  root->rightChild = other;
  depthFirstCapacitance(root);
  depthFirstDelay(root);
  CHECK_CLOSE(buffered->elmoreDelay, 67.0, 1e-9); // 17 intrinsic + 50 trim
  CHECK_CLOSE(leaf->elmoreDelay, 67.0, 1e-9);     // inherits ancestor buffer
  CHECK_CLOSE(other->elmoreDelay, 0.0, 1e-9);
  bufferUnits.outputResistance = 122.0; // restore for later tests
  deleteTree(root);
}

TEST_CASE(summarizeGlobalDelays_empty_single_multiple) {
  SkewSummary empty = summarizeGlobalDelays({});
  CHECK_EQ(empty.sinkCount, 0);
  CHECK_CLOSE(empty.skew, 0.0, 1e-9);
  SkewSummary single = summarizeGlobalDelays({{10, 20, 1, 5.0}});
  CHECK_EQ(single.sinkCount, 1);
  CHECK_CLOSE(single.minDelay, 5.0, 1e-9);
  CHECK_CLOSE(single.maxDelay, 5.0, 1e-9);
  CHECK_CLOSE(single.skew, 0.0, 1e-9);
  SkewSummary multi = summarizeGlobalDelays(
      {{0, 0, 1, 1.0}, {0, 0, 2, 4.0}, {0, 0, 3, 2.0}});
  CHECK_EQ(multi.sinkCount, 3);
  CHECK_CLOSE(multi.minDelay, 1.0, 1e-9);
  CHECK_CLOSE(multi.maxDelay, 4.0, 1e-9);
  CHECK_CLOSE(multi.skew, 3.0, 1e-9);
}

TEST_CASE(zeroSkewTree_merges_miv_and_real_leaves_with_inherited_delay) {
  // End-to-end at unit level (Phase-2 model): a tier-2 tree with one MIV
  // leaf (100 ps from below) and one real leaf, 400 um apart. The delay
  // difference (100 ps = 100000 fs) dwarfs the wire terms, so the tapping
  // point is out of range and Phase-2 buffer insertion must fire: a sized
  // buffer on the EARLY (real) leaf only, sized so its inherent delay
  // plus trim equals the required 100 ps. Segments must be assigned from
  // the placed merging point.
  setDefaults();
  Sink miv = mkSink(100, 100, 1, 15);
  miv.sink_type = "MIV";
  miv.delay = 100;
  miv.representativeId = 3;
  Node *mivLeaf(new Node({miv}, "Gray", 0, 0, false, 2, 100, 100, 2));
  Node *realLeaf(new Node({mkSink(500, 100, 2, 15)}, "Gray", 0, 0, false, 3,
                          500, 100, 2));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
  root->leftChild = mivLeaf;
  root->rightChild = realLeaf;
  Node *merged = zeroSkewTree(root);
  CHECK_TRUE(merged == root);
  CHECK_TRUE(hasPhysicalLocation(root)); // merging point was placed
  // Buffer sizing (Phase 2): early side only, never the common parent.
  CHECK_TRUE(realLeaf->isBuffered);
  CHECK_FALSE(mivLeaf->isBuffered);
  CHECK_FALSE(root->isBuffered);
  CHECK_CLOSE(realLeaf->bufferSize, 1.0, 1e-9);
  // Sizing trim = 100 - (17 + 122*15*0.001) = 81.17, then the review-fix
  // trim correction subtracts the realized path residual (wire segment
  // terms 9.52 vs 2.31 ps - the MIV leaf's segment includes +2 ohm MIV
  // resistance - incl. R_seg*Cin): 81.17 - 7.21 = 73.96.
  CHECK_CLOSE(realLeaf->bufferDelay, 73.96, 1e-6);
  depthFirstCapacitance(root);
  CHECK_CLOSE(bufferDelayAt(realLeaf), 92.79, 1e-6);
  CHECK_CLOSE(realLeaf->subtreeDelay, 92.79, 1e-6);
  CHECK_CLOSE(mivLeaf->subtreeDelay, 100.0, 1e-9); // its inherited delay
  // True leaf delays from the root must now match (the regression the
  // reviewer caught: previously ~102.3 vs ~109.5 ps):
  depthFirstDelay(root);
  CHECK_CLOSE(mivLeaf->elmoreDelay, 102.31, 1e-6);
  CHECK_CLOSE(realLeaf->elmoreDelay, 102.31, 1e-6);
  // Segment electricals assigned from the placed merging point:
  CHECK_TRUE(mivLeaf->segmentResistance > 0);
  CHECK_TRUE(realLeaf->segmentResistance > 0);
  CHECK_TRUE(mivLeaf->segmentCapacitance > 0);
  // Root subtree delay = max(wire terms) + 100 > 100:
  CHECK_TRUE(root->subtreeDelay > 100.0);
  deleteTree(root);
}

TEST_CASE(segment_elmore_hand_calculation) {
  // Phase-2 path-sum Elmore, hand-computed: one leaf 100 um from parent,
  // load 10 fF. R_seg = 0.1*100 = 10 ohm, C_seg = 0.2*100 = 20 fF.
  // Leaf delay = 10 * (20/2 + 10) * 0.001 (ohm*fF -> ps) = 0.2 ps.
  setDefaults();
  Node *leaf(new Node({mkSink(100, 0, 1, 10)}, "Gray", 0, 0, false, 2, 100,
                      0, 1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 0, 0, 1));
  root->leftChild = leaf;
  assignChildSegment(root, leaf);
  CHECK_CLOSE(leaf->segmentResistance, 10.0, 1e-9);
  CHECK_CLOSE(leaf->segmentCapacitance, 20.0, 1e-9);
  depthFirstCapacitance(root);
  CHECK_CLOSE(leaf->capacitance, 10.0, 1e-9);
  CHECK_CLOSE(root->capacitance, 30.0, 1e-9); // 10 load + 20 segment wire
  depthFirstDelay(root);
  CHECK_CLOSE(leaf->elmoreDelay, 0.2, 1e-9);
  CHECK_CLOSE(root->elmoreDelay, 0.0, 1e-9); // root-relative origin
  CHECK_CLOSE(computeSubtreeDelay(root), 0.2, 1e-9);
  deleteTree(root);
}

TEST_CASE(assignChildSegment_miv_and_tsv_vias) {
  setDefaults(); // mivUnits {2, 0.1}, tsvUnits {0.035, 15}, wire {0.1, 0.2}
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 0, 0, 1));
  // MIV leaf: segment R gets +2 ohm MIV resistance; its 0.1 fF load is
  // the sink cap (counted in loadCap), not double-counted in C_seg.
  Sink miv = mkSink(100, 0, 1, mivUnits.capacitance);
  miv.sink_type = "MIV";
  Node *mivLeaf(new Node({miv}, "Gray", 0, 0, false, 2, 100, 0, 1));
  assignChildSegment(root, mivLeaf);
  CHECK_CLOSE(mivLeaf->segmentResistance, 12.0, 1e-9); // 10 wire + 2 MIV
  CHECK_CLOSE(mivLeaf->segmentCapacitance, 20.0, 1e-9);
  depthFirstCapacitance(mivLeaf);
  CHECK_CLOSE(mivLeaf->capacitance, 0.1, 1e-9);
  // Real leaf on another tier (z differs): TSV R/C added to the segment.
  Node *realLeaf(new Node({mkSink(100, 0, 2, 10)}, "Gray", 0, 0, false, 3,
                          100, 0, 2));
  assignChildSegment(root, realLeaf);
  CHECK_CLOSE(realLeaf->segmentResistance, 10.035, 1e-9);
  CHECK_CLOSE(realLeaf->segmentCapacitance, 35.0, 1e-9);
  deleteTree(mivLeaf);
  deleteTree(realLeaf);
  delete root;
}

TEST_CASE(tryInsertSizedBuffer_picks_smallest_fitting_size) {
  setDefaults(); // buffer {122 ohm, 24 fF, 17 ps}
  Node *early(new Node({mkSink(0, 0, 1, 15)}, "Gray", 0, 0, false, 2, 0, 0,
                       1));
  // required 100 ps vs 15 fF load: size1 inherent 17 + 122*15*0.001
  // = 18.83 <= 100 -> size 1, trim 81.17.
  CHECK_TRUE(tryInsertSizedBuffer(early, 100.0, 15.0));
  CHECK_TRUE(early->isBuffered);
  CHECK_CLOSE(early->bufferSize, 1.0, 1e-9);
  CHECK_CLOSE(early->bufferDelay, 81.17, 1e-9);
  deleteTree(early);

  // Overshoot at every size (required < intrinsic 17 ps): must decline.
  Node *early2(new Node({mkSink(0, 0, 1, 15)}, "Gray", 0, 0, false, 3, 0, 0,
                        1));
  CHECK_FALSE(tryInsertSizedBuffer(early2, 10.0, 15.0));
  CHECK_FALSE(early2->isBuffered);
  deleteTree(early2);

  // Large load needs a large size: Cdown=1000, required 20 ps.
  // inherent(s) = 17 + (122/s)*1000*0.001 -> s=64: 18.906 <= 20.
  Node *early3(new Node({mkSink(0, 0, 1, 1000)}, "Gray", 0, 0, false, 4, 0,
                        0, 1));
  CHECK_TRUE(tryInsertSizedBuffer(early3, 20.0, 1000.0));
  CHECK_CLOSE(early3->bufferSize, 64.0, 1e-9);
  CHECK_CLOSE(early3->bufferDelay, 20.0 - (17.0 + (122.0 / 64.0) * 1.0),
              1e-9);
  deleteTree(early3);
}

// ---------------------------------------------------------------------------
// Phase 3: look-ahead placement, topology bound, power estimation
// ---------------------------------------------------------------------------

TEST_CASE(zeroSkewTree_lookahead_chooses_better_corner) {
  setDefaults();
  // X merges A(0,0) and B(400,400): equal delays -> tapping distance
  // 400 from each. Horiz-first corner (400,0), vert-first (0,400).
  // Sibling S at (0,500): vert corner is 100 away, horiz is 900 away,
  // so the parent merge must move X to the vert corner (look-ahead).
  {
    Node *A(new Node({mkSink(0, 0, 1, 15)}, "Gray", 0, 0, false, 4, 0, 0, 1));
    Node *B(new Node({mkSink(400, 400, 1, 15)}, "Gray", 0, 0, false, 5, 400,
                     400, 1));
    Node *X(new Node({}, "Gray", 0, 0, false, 2, -1, -1, -1));
    X->leftChild = A;
    X->rightChild = B;
    Node *S(new Node({mkSink(0, 500, 1, 15)}, "Gray", 0, 0, false, 3, 0, 500,
                     1));
    Node *GP(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
    GP->leftChild = X;
    GP->rightChild = S;
    zeroSkewTree(GP);
    CHECK_EQ(X->x, 0);
    CHECK_EQ(X->y, 400);
    // Segment lengths to A/B are invariant under the corner choice:
    CHECK_CLOSE(A->segmentResistance, 40.0, 1e-9); // 0.1 ohm/um * 400 um
    CHECK_CLOSE(B->segmentResistance, 40.0, 1e-9);
    deleteTree(GP);
  }
  // Mirror case: sibling at (500,0) - horiz corner already closer, stays.
  {
    Node *A(new Node({mkSink(0, 0, 1, 15)}, "Gray", 0, 0, false, 4, 0, 0, 1));
    Node *B(new Node({mkSink(400, 400, 1, 15)}, "Gray", 0, 0, false, 5, 400,
                     400, 1));
    Node *X(new Node({}, "Gray", 0, 0, false, 2, -1, -1, -1));
    X->leftChild = A;
    X->rightChild = B;
    Node *S(new Node({mkSink(500, 0, 1, 15)}, "Gray", 0, 0, false, 3, 500, 0,
                     1));
    Node *GP(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
    GP->leftChild = X;
    GP->rightChild = S;
    zeroSkewTree(GP);
    CHECK_EQ(X->x, 400);
    CHECK_EQ(X->y, 0);
    deleteTree(GP);
  }
}

TEST_CASE(enforceMivLimit_merges_closest_pairs_conserving_sinks) {
  std::vector<SinkGroup> groups;
  groups.push_back(SinkGroup(1, {mkSink(0, 0)}));
  groups.push_back(SinkGroup(2, {mkSink(10, 0)}));
  groups.push_back(SinkGroup(3, {mkSink(100, 0)}));
  groups.push_back(SinkGroup(4, {mkSink(110, 0)}));
  enforceMivLimit(groups, 0); // 0 = unlimited: no-op
  CHECK_EQ(groups.size(), (size_t)4);
  enforceMivLimit(groups, 2);
  CHECK_EQ(groups.size(), (size_t)2);
  int total = 0;
  for (const auto &g : groups)
    total += (int)g.sinks.size();
  CHECK_EQ(total, 4); // sink conservation
  // Closest pairs merged: {0,10} and {100,110}
  bool hasNear = false, hasFar = false;
  for (const auto &g : groups) {
    bool near = g.sinks.size() == 2 && g.sinks[0].x == 0 && g.sinks[1].x == 10;
    bool far = g.sinks.size() == 2 && g.sinks[0].x == 100 &&
               g.sinks[1].x == 110;
    hasNear = hasNear || near;
    hasFar = hasFar || far;
  }
  CHECK_TRUE(hasNear);
  CHECK_TRUE(hasFar);
  enforceMivLimit(groups, 5); // already within limit: no-op
  CHECK_EQ(groups.size(), (size_t)2);
}

TEST_CASE(computeSubtreePower_hand_calculation) {
  setDefaults(); // 1.0 V, 1e9 Hz, buffer Cin 24 fF
  Node *leaf(new Node({mkSink(100, 0, 1, 10)}, "Gray", 0, 0, false, 2, 100,
                      0, 1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 0, 0, 1));
  root->leftChild = leaf;
  assignChildSegment(root, leaf); // C_seg = 20 fF
  depthFirstCapacitance(root);    // loadCap(root) = 10 + 20 = 30 fF
  PowerSummary ps = computeSubtreePower(root);
  CHECK_CLOSE(ps.totalCapacitanceFf, 30.0, 1e-9);
  CHECK_CLOSE(ps.dynamicPowerW, 30e-15 * 1.0 * 1.0 * 1e9, 1e-18);
  CHECK_EQ(ps.bufferCount, 0);
  CHECK_CLOSE(ps.wireLengthUm, 100.0, 1e-9);
  deleteTree(root);

  // Buffered leaf: +24 fF buffer input cap, buffer counted.
  Node *bleaf(new Node({mkSink(100, 0, 1, 10)}, "Gray", 0, 0, true, 2, 100,
                       0, 1));
  Node *root2(new Node({}, "Gray", 0, 0, false, 1, 0, 0, 1));
  root2->leftChild = bleaf;
  assignChildSegment(root2, bleaf);
  depthFirstCapacitance(root2); // 10 + 24 + 20 = 54 fF
  PowerSummary ps2 = computeSubtreePower(root2);
  CHECK_CLOSE(ps2.totalCapacitanceFf, 54.0, 1e-9);
  CHECK_CLOSE(ps2.dynamicPowerW, 54e-15 * 1e9, 1e-18);
  CHECK_EQ(ps2.bufferCount, 1);
  deleteTree(root2);
}

TEST_CASE(createClusterSubtrees_noise_leaves_are_conserved) {
  // Regression: sinks DBSCAN marks as noise (-1) used to be skipped by
  // createClusterSubtrees, silently dropping them from synthesis.
  // They must form their own subtree (like the demoted cluster-0 group).
  setDefaults();
  Node *noiseLeaf(new Node({mkSink(10, 10, 1, 10)}, "Gray", 0, 0, false, 2,
                           10, 10, 1));
  noiseLeaf->cluster_id = -1;
  Node *clusterLeaf(new Node({mkSink(500, 500, 1, 10)}, "Gray", 0, 0, false,
                             3, 500, 500, 1));
  clusterLeaf->cluster_id = 1;
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 250, 250, 1));
  root->leftChild = noiseLeaf;
  root->rightChild = clusterLeaf;
  std::vector<Node *> roots = createClusterSubtrees(root);
  CHECK_EQ(roots.size(), (size_t)2); // noise group + cluster 1
  int totalSinks = 0;
  for (Node *r : roots)
    totalSinks += (int)treeToSinkVector(r).size();
  CHECK_EQ(totalSinks, 2); // both sinks conserved
  for (Node *r : roots)
    deleteClusterWrapper(r);
  deleteTree(root);
}

TEST_CASE(zeroSkewTree_coincident_children_do_not_nan) {
  // Review fix: two child roots at the same coordinates make
  // lengthOfWire == 0 and the tapping equation divide by zero.
  // The merge must place the parent (nudged off the leaf) and assign
  // finite segments instead of propagating NaN.
  setDefaults();
  Node *a(new Node({mkSink(100, 100, 1, 15)}, "Gray", 0, 0, false, 2, 100,
                   100, 1));
  Node *b(new Node({mkSink(100, 100, 1, 15)}, "Gray", 0, 0, false, 3, 100,
                   100, 1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
  root->leftChild = a;
  root->rightChild = b;
  Node *merged = zeroSkewTree(root);
  CHECK_TRUE(merged == root);
  CHECK_TRUE(hasPhysicalLocation(root));
  CHECK_TRUE(std::isfinite(root->subtreeDelay));
  CHECK_TRUE(std::isfinite(a->segmentResistance));
  CHECK_TRUE(std::isfinite(b->segmentResistance));
  deleteTree(root);
}

TEST_CASE(bufferSizeFor_and_power_aware_extension_choice) {
  setDefaults(); // buffer {122, 24, 17}
  CHECK_CLOSE(bufferSizeFor(100.0, 15.0), 1.0, 1e-9);
  CHECK_CLOSE(bufferSizeFor(10.0, 15.0), -1.0, 1e-9); // below intrinsic
  CHECK_CLOSE(bufferSizeFor(20.0, 1000.0), 64.0, 1e-9);

  // Power-aware branch: same out-of-range merge as the buffer test, but
  // with tiny wire capacitance the extension's added switched cap
  // (wireC*extension ~5.6 fF) is cheaper than buffer Cin (24 fF), so NO
  // buffer must be inserted even though sizing would fit.
  Sink miv = mkSink(100, 100, 1, 15);
  miv.sink_type = "MIV";
  miv.delay = 100;
  miv.representativeId = 3;
  Node *mivLeaf(new Node({miv}, "Gray", 0, 0, false, 2, 100, 100, 2));
  Node *realLeaf(new Node({mkSink(500, 100, 2, 15)}, "Gray", 0, 0, false, 3,
                          500, 100, 2));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
  root->leftChild = mivLeaf;
  root->rightChild = realLeaf;
  wireUnits.capacitance = 0.0001; // extension becomes power-cheap
  zeroSkewTree(root);
  CHECK_FALSE(realLeaf->isBuffered);
  CHECK_FALSE(mivLeaf->isBuffered);
  CHECK_FALSE(root->isBuffered);
  CHECK_TRUE(hasPhysicalLocation(root));
  wireUnits.capacitance = 0.2; // restore
  deleteTree(root);
}

TEST_CASE(zeroSkewTree_extension_merge_stores_no_alt_and_segments_match) {
  // Review blocker regression: extension-branch candidates realize the
  // required distance to ONE child only, so no alternate placement may
  // be stored for deferral (moving the parent later would silently
  // change the other child's segment length while its assigned
  // electricals stayed stale). Also assert assigned segment electricals
  // match the realized geometry after the merge.
  setDefaults();
  Sink miv = mkSink(100, 100, 1, 15);
  miv.sink_type = "MIV";
  miv.delay = 100;
  Node *mivLeaf(new Node({miv}, "Gray", 0, 0, false, 2, 100, 100, 2));
  Node *realLeaf(new Node({mkSink(500, 100, 2, 15)}, "Gray", 0, 0, false, 3,
                          500, 100, 2));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, -1, -1, -1));
  root->leftChild = mivLeaf;
  root->rightChild = realLeaf;
  zeroSkewTree(root);
  CHECK_TRUE(hasPhysicalLocation(root));
  CHECK_FALSE(root->hasAltPlacement); // extension merges store no alt
  // Segment electricals must match realized geometry:
  // segR = wireR*dist (+ mivR on the MIV leaf), segC = wireC*dist.
  double dMiv = abs(root->x - mivLeaf->x) + abs(root->y - mivLeaf->y);
  double dReal = abs(root->x - realLeaf->x) + abs(root->y - realLeaf->y);
  CHECK_CLOSE(mivLeaf->segmentResistance, wireUnits.resistance * dMiv +
                                              mivUnits.resistance,
              1e-9);
  CHECK_CLOSE(mivLeaf->segmentCapacitance, wireUnits.capacitance * dMiv,
              1e-9);
  CHECK_CLOSE(realLeaf->segmentResistance, wireUnits.resistance * dReal,
              1e-9);
  CHECK_CLOSE(realLeaf->segmentCapacitance, wireUnits.capacitance * dReal,
              1e-9);
  deleteTree(root);
}

TEST_CASE(cleanupPreviousFiles_cleans_z0_and_negative_tiers) {
  // Review fix: the old 1..maxZ loop missed z<=0 tiers, whose exporters
  // append - duplicated blocks on re-runs into the same directory.
  inScratchDir("_ut_cleanup_z0", [] {
    for (int z = -1; z <= 2; ++z) {
      std::ofstream(("zeroskew_points_and_lines_z_" + std::to_string(z) + ".txt").c_str()) << "x";
      std::ofstream(("dbscan_results_z_" + std::to_string(z) + ".csv").c_str()) << "x";
    }
    cleanupPreviousFiles(2, "", -1);
    for (int z = -1; z <= 2; ++z) {
      CHECK_FALSE(fileNonEmpty("zeroskew_points_and_lines_z_" + std::to_string(z) + ".txt"));
      CHECK_FALSE(fileNonEmpty("dbscan_results_z_" + std::to_string(z) + ".csv"));
    }
  });
}

TEST_CASE(computeSubtreeDelay_takes_max_segment_path) {
  setDefaults();
  Node *nearLeaf(new Node({mkSink(100, 0, 1, 10)}, "Gray", 0, 0, false, 2,
                          100, 0, 1));
  Node *farLeaf(new Node({mkSink(200, 0, 1, 10)}, "Gray", 0, 0, false, 3,
                         200, 0, 1));
  Node *root(new Node({}, "Gray", 0, 0, false, 1, 0, 0, 1));
  root->leftChild = nearLeaf;
  root->rightChild = farLeaf;
  assignChildSegment(root, nearLeaf); // 10 ohm, 20 fF -> 0.2 ps
  assignChildSegment(root, farLeaf);  // 20 ohm, 40 fF -> 0.6 ps
  depthFirstCapacitance(root);
  CHECK_CLOSE(computeSubtreeDelay(nearLeaf), 0.0, 1e-9);
  CHECK_CLOSE(computeSubtreeDelay(root), 0.6, 1e-9); // max, not sum/mean
  deleteTree(root);
}

// ---------------------------------------------------------------------------
// clustering.hpp (DBSCAN)
// ---------------------------------------------------------------------------

TEST_CASE(regionQuery_finds_neighbors_within_eps) {
  std::vector<Point> pts = {Point(0, 0), Point(1, 1), Point(10, 10)};
  std::vector<int> nb = regionQuery(pts, 0, 1.5);
  CHECK_EQ(nb.size(), (size_t)2); // self + (1,1)
}

TEST_CASE(dbscan_finds_clusters_and_marks_noise) {
  // Regression: noise used to be marked 0 (indistinguishable from
  // "demoted to unclustered"), so createClusterSubtrees treated it as a
  // real cluster. Noise must be -1.
  std::vector<Point> pts = {Point(0, 0),    Point(1, 0),    Point(2, 0),
                            Point(100, 100), Point(101, 100), Point(50, 50)};
  dbscan(pts, 2.0, 2, 2);
  int c1 = 0, c2 = 0, noise = 0;
  for (const auto &p : pts) {
    if (p.clusterId == -1)
      ++noise;
    else if (p.clusterId > 0) {
      // collect distinct positive ids below
    }
  }
  std::set<int> ids;
  for (const auto &p : pts)
    if (p.clusterId > 0)
      ids.insert(p.clusterId);
  CHECK_EQ(ids.size(), (size_t)2);
  CHECK_EQ(noise, 1);                       // (50,50) is the only noise pt
  CHECK_EQ(pts[5].clusterId, -1);           // noise marker regression
  CHECK_TRUE(pts[0].clusterId != pts[3].clusterId); // two distinct clusters
}

TEST_CASE(dbscan_bound_keeps_only_largest_cluster) {
  std::vector<Point> pts = {Point(0, 0),    Point(1, 0),    Point(2, 0),
                            Point(100, 100), Point(101, 100), Point(50, 50)};
  dbscan(pts, 2.0, 2, 1); // bound = 1 -> only the size-3 cluster survives
  int inCluster = 0;
  for (const auto &p : pts)
    if (p.clusterId > 0)
      ++inCluster;
  CHECK_EQ(inCluster, 3);
  CHECK_EQ(pts[5].clusterId, -1);  // noise still noise
  CHECK_EQ(pts[3].clusterId, 0);   // demoted, not deleted
}

// ---------------------------------------------------------------------------
// dme.hpp
// ---------------------------------------------------------------------------

TEST_CASE(findPoints_returns_four_manhattan_directions) {
  std::vector<Point> p = findPoints(10, 10, 5);
  CHECK_EQ(p.size(), (size_t)4);
  std::set<std::pair<double, double>> got;
  for (const auto &q : p)
    got.insert({q.x, q.y});
  CHECK_EQ(got.count({15, 10}), (size_t)1);
  CHECK_EQ(got.count({5, 10}), (size_t)1);
  CHECK_EQ(got.count({10, 15}), (size_t)1);
  CHECK_EQ(got.count({10, 5}), (size_t)1);
}

TEST_CASE(pointInBounds_edges_inclusive) {
  setDefaults(); // 1000 x 1000
  CHECK_TRUE(pointInBounds(Point(0, 0)));
  CHECK_TRUE(pointInBounds(Point(1000, 1000)));
  CHECK_FALSE(pointInBounds(Point(1001, 500)));
  CHECK_FALSE(pointInBounds(Point(-1, 0)));
  CHECK_FALSE(pointInBounds(Point(500, -0.5)));
}

TEST_CASE(fallbackMergePoint_midpoint_and_clamp) {
  setDefaults(); // 1000 x 1000
  Point m = fallbackMergePoint(0, 0, 10, 10);
  CHECK_CLOSE(m.x, 5.0, 1e-9);
  CHECK_CLOSE(m.y, 5.0, 1e-9);
  // Clamp to layout when the midpoint falls outside
  layout = {100, 100, 1};
  Point c = fallbackMergePoint(90, 90, 300, 300);
  CHECK_TRUE(c.x <= 100 && c.y <= 100);
  CHECK_TRUE(c.x >= 0 && c.y >= 0);
}

TEST_CASE(radius_and_center_basic_geometry) {
  std::vector<Point> pts = {Point(0, 0), Point(10, 0)};
  CHECK_CLOSE(radius(pts), 5.0, 1e-9);
  CHECK_EQ(radius({}), 0.0);
  Point c = center(pts, 5.0);
  CHECK_CLOSE(c.x, 5.0, 1e-9);
  CHECK_CLOSE(c.y, 0.0, 1e-9);
  std::vector<Point> single = {Point(42, 17)};
  Point cs = center(single, 0);
  CHECK_CLOSE(cs.x, 42.0, 1e-9);
  CHECK_CLOSE(cs.y, 17.0, 1e-9);
}

// ---------------------------------------------------------------------------

int main() {
  CoutSilencer silence; // library prints through cout; keep it out of test logs
  int failed = RUN_ALL_TESTS();
  return failed == 0 ? 0 : 1;
}
