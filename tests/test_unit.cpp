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
