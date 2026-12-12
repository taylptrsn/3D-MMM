// Integration tests for the 3D-MMM binary.
// Build:  g++ -std=c++11 -O2 -o test_integration.exe test_integration.cpp
// Run:    test_integration.exe path\to\mmm.exe     (exit 0 = all passed)
//
// Each test writes a synthetic input, runs the binary in a scratch dir, then
// verifies the exported trees: file presence, sink conservation, and
// per-subtree connectivity. The near-duplicate test is the regression case
// for the original's benchmark6/benchmark15 stack-overflow crashes.
#include "../globals.hpp"
#include "../utilities.hpp"

#include <direct.h>
#include <sys/stat.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

int g_checks = 0, g_fails = 0;

void check(bool ok, const std::string &msg) {
  ++g_checks;
  if (!ok) {
    ++g_fails;
    std::cerr << "  FAIL: " << msg << std::endl;
  }
}

void writeInput(const std::string &path, const std::vector<std::string> &sinkLines) {
  std::ofstream f(path.c_str());
  f << "1000 1000 3\n"
    << "0.1 0.2\n"
    << "122 24 17\n"
    << "0.035 15\n"
    << "50 0 1 100\n"
    << sinkLines.size() << "\n";
  for (const auto &l : sinkLines)
    f << l << "\n";
}

struct Pt { double x, y; };

struct TierFile {
  std::vector<std::vector<Pt>> blocks;                   // points per subtree block
  std::vector<std::vector<std::array<double, 4>>> segs;  // segments per block
};

// Parse one zeroskew file into "# New Subtree" blocks of points + segments.
TierFile parseFile(const std::string &path) {
  TierFile tf;
  std::ifstream f(path.c_str());
  std::string line;
  std::vector<Pt> pts;
  std::vector<std::array<double, 4>> sg;
  bool started = false;
  auto flush = [&]() {
    tf.blocks.push_back(pts);
    tf.segs.push_back(sg);
    pts.clear();
    sg.clear();
    started = false;
  };
  while (std::getline(f, line)) {
    if (line.find("# New Subtree") != std::string::npos) {
      if (started) flush();
      started = true;
      continue;
    }
    std::istringstream is(line);
    std::string tag;
    if (!(is >> tag)) continue;
    if (tag == "P") {
      double x, y;
      is >> x >> y;
      pts.push_back({x, y});
    } else if (tag == "L") {
      double x1, y1, x2, y2;
      is >> x1 >> y1 >> x2 >> y2;
      sg.push_back({x1, y1, x2, y2});
    }
  }
  if (started) flush();
  return tf;
}

// Union-find connectivity over unique coordinates within one block.
bool blockConnected(const std::vector<Pt> &pts,
                    const std::vector<std::array<double, 4>> &segs) {
  if (pts.size() < 2) return true; // degenerate single-node tier: trivially ok
  std::map<std::pair<long, long>, int> idx;
  for (size_t i = 0; i < pts.size(); ++i) {
    auto key = std::make_pair((long)std::lround(pts[i].x), (long)std::lround(pts[i].y));
    // Index by unique-coordinate position, NOT the original point index:
    // exported blocks contain duplicate coordinates, and using i here
    // made index values exceed the parent vector size (out-of-bounds).
    if (!idx.count(key)) idx[key] = (int)idx.size();
  }
  std::vector<int> parent(idx.size());
  for (size_t i = 0; i < parent.size(); ++i) parent[i] = (int)i;
  std::function<int(int)> find = [&](int a) {
    while (parent[a] != a) { parent[a] = parent[parent[a]]; a = parent[a]; }
    return a;
  };
  for (const auto &s : segs) {
    auto ka = std::make_pair((long)std::lround(s[0]), (long)std::lround(s[1]));
    auto kb = std::make_pair((long)std::lround(s[2]), (long)std::lround(s[3]));
    auto ia = idx.find(ka), ib = idx.find(kb);
    if (ia == idx.end() || ib == idx.end()) continue;
    int ra = find(ia->second), rb = find(ib->second);
    if (ra != rb) parent[ra] = rb;
  }
  int root = find(0);
  for (const auto &kv : idx)
    if (find(kv.second) != root) return false;
  return true;
}

// Wipe + recreate the scratch dir. Call this BEFORE writing inputs into it.
void prepScratch(const std::string &scratch) {
  std::string cmd = "rmdir /s /q \"" + scratch + "\" 2>nul & mkdir \"" + scratch + "\"";
  std::system(cmd.c_str());
}

struct RunResult { int exitCode; };

// captureOutput: redirect the child's stdout/stderr into run_out.txt inside
// the scratch dir instead of nul, so tests can inspect error messages.
RunResult runMmmEx(const std::string &exeAbs, const std::string &scratch,
                   const std::string &args, bool captureOutput = false) {
  char cwd[1024];
  _getcwd(cwd, sizeof(cwd));
  _chdir(scratch.c_str());
  std::string run = captureOutput
                        ? "\"" + exeAbs + "\" " + args + " >run_out.txt 2>&1"
                        : "\"" + exeAbs + "\" " + args + " >nul 2>&1";
  int rc = std::system(run.c_str());
  _chdir(cwd);
  return {rc};
}

RunResult runMmm(const std::string &exeAbs, const std::string &scratch,
                 const std::string &inputName, bool captureOutput = false) {
  return runMmmEx(exeAbs, scratch, inputName + " 150", captureOutput);
}

std::string fullpath(const std::string &p) {
  char buf[1024];
  if (!_fullpath(buf, p.c_str(), sizeof(buf))) return p;
  return std::string(buf);
}

bool existsNonEmpty(const std::string &dir, const std::string &name) {
  struct _stat st;
  if (_stat((dir + "/" + name).c_str(), &st) != 0) return false;
  return st.st_size > 0;
}

// Verify one tier's output file: exists, blocks connected, all input sinks
// present among the exported points. Default tolerance covers small export
// jitter; scenarios with near-duplicate sinks must pass an explicit larger
// tolerance, because the fixpoint de-overlap adjustment can shift a sink by
// several units (e.g. up to (6,6) on the neardup input).
void verifyTier(const std::string &scratch, int z,
                const std::vector<std::array<double, 3>> &sinksOfZ,
                double tol = 2.5) {
  std::string fname = "zeroskew_points_and_lines_z_" + std::to_string(z) + ".txt";
  check(existsNonEmpty(scratch, fname),
        "tier z=" + std::to_string(z) + ": output file exists and is non-empty");
  if (!existsNonEmpty(scratch, fname)) return;
  TierFile tf = parseFile(scratch + "/" + fname);
  check(!tf.blocks.empty(),
        "tier z=" + std::to_string(z) + ": has at least one subtree block");
  std::vector<Pt> allPts;
  for (size_t b = 0; b < tf.blocks.size(); ++b) {
    check(blockConnected(tf.blocks[b], tf.segs[b]),
          "tier z=" + std::to_string(z) + ": subtree block " + std::to_string(b) +
          " is connected");
    allPts.insert(allPts.end(), tf.blocks[b].begin(), tf.blocks[b].end());
  }
  for (const auto &s : sinksOfZ) {
    bool found = false;
    for (const auto &p : allPts)
      if (std::hypot(p.x - s[0], p.y - s[1]) <= tol) { found = true; break; }
    check(found, "tier z=" + std::to_string(z) + ": sink (" +
                 std::to_string((int)s[0]) + "," + std::to_string((int)s[1]) +
                 ") present in output");
  }
  // A log file must contain the completion marker (catches silent mid-run death)
  bool logOk = false;
  {
    // find the single log_*.txt in the scratch dir
    std::string cmd = "dir /b " + scratch + "\\log_*.txt";
    FILE *pipe = _popen(cmd.c_str(), "r");
    if (pipe) {
      char name[256];
      while (fgets(name, sizeof(name), pipe)) {
        std::string n(name);
        while (!n.empty() && (n.back() == '\r' || n.back() == '\n')) n.pop_back();
        if (n.empty()) continue;
        std::ifstream lf((scratch + "/" + n).c_str());
        std::stringstream buf;
        buf << lf.rdbuf();
        if (buf.str().find("Execution time") != std::string::npos) logOk = true;
      }
      _pclose(pipe);
    }
  }
  check(logOk, "tier z=" + std::to_string(z) +
               ": log contains 'Execution time' (run completed, not silently killed)");
}

// Parse the Phase-1 global-skew summary main() prints to stdout:
//   "Global sinks checked: <N>"
//   "Global skew (max-min) = <value> ps"
bool parseGlobalSkew(const std::string &output, double &skewOut,
                     int &countOut) {
  const std::string skewMarker = "Global skew (max-min) = ";
  size_t p = output.rfind(skewMarker);
  if (p == std::string::npos) return false;
  std::istringstream is(output.substr(p + skewMarker.size()));
  if (!(is >> skewOut)) return false;
  const std::string countMarker = "Global sinks checked: ";
  size_t q = output.rfind(countMarker);
  if (q == std::string::npos) return false;
  std::istringstream ic(output.substr(q + countMarker.size()));
  return (bool)(ic >> countOut);
}

} // namespace

int main(int argc, char **argv) {
  if (argc < 2) {
    std::cerr << "usage: test_integration.exe path\\to\\mmm.exe\n";
    return 2;
  }
  std::string exe = fullpath(argv[1]);

  // --- Test 1: simple single-tier ------------------------------------------
  {
    std::vector<std::string> lines = {
        "100 100 1 10",   "300 200 1 10",   "500 700 1 10",
        "200 800 1 10",   "700 300 1 10",   "900 900 1 10"};
    std::vector<std::array<double, 3>> in = {{100,100,1},{300,200,1},{500,700,1},
                                             {200,800,1},{700,300,1},{900,900,1}};
    prepScratch("_it_simple");
    writeInput("_it_simple/in_simple.txt", lines);
    RunResult r = runMmm(exe, "_it_simple", "in_simple.txt");
    check(r.exitCode == 0, "simple: exit code 0 (got " + std::to_string(r.exitCode) + ")");
    verifyTier("_it_simple", 1, in);
  }

  // --- Test 2: near-duplicate sinks (original's crash regression) -----------
  {
    std::vector<std::string> lines = {
        "115 347 1 10", "114 346 1 10", "115 346 1 10",
        "400 400 1 10", "800 200 1 10", "600 900 1 10"};
    std::vector<std::array<double, 3>> in = {{115,347,1},{114,346,1},{115,346,1},
                                             {400,400,1},{800,200,1},{600,900,1}};
    prepScratch("_it_neardup");
    writeInput("_it_neardup/in_neardup.txt", lines);
    RunResult r = runMmm(exe, "_it_neardup", "in_neardup.txt");
    check(r.exitCode == 0, "neardup: exit code 0 (got " + std::to_string(r.exitCode) + ")");
    // tol 12: the fixpoint adjustment moves the duplicate cluster by up to
    // ~(6,6) (hypot ~8.5) from the original coordinates; other sinks in this
    // input are hundreds of units away, so conservation is still checked.
    verifyTier("_it_neardup", 1, in, 12.0);
  }

  // --- Test 3: multi-tier (z = 1, 2, 3) -------------------------------------
  {
    std::vector<std::string> lines = {
        "100 100 1 10", "300 300 1 10",
        "500 500 2 10", "700 200 2 10",
        "200 800 3 10", "900 600 3 10"};
    std::vector<std::array<double, 3>> z1 = {{100,100,1},{300,300,1}};
    std::vector<std::array<double, 3>> z2 = {{500,500,2},{700,200,2}};
    std::vector<std::array<double, 3>> z3 = {{200,800,3},{900,600,3}};
    prepScratch("_it_multitier");
    writeInput("_it_multitier/in_multitier.txt", lines);
    RunResult r = runMmm(exe, "_it_multitier", "in_multitier.txt");
    check(r.exitCode == 0, "multitier: exit code 0 (got " + std::to_string(r.exitCode) + ")");
    verifyTier("_it_multitier", 1, z1);
    verifyTier("_it_multitier", 2, z2);
    verifyTier("_it_multitier", 3, z3);
  }

  // --- Test 4: single sink ---------------------------------------------------
  {
    std::vector<std::string> lines = {"123 456 1 10"};
    std::vector<std::array<double, 3>> in = {{123,456,1}};
    prepScratch("_it_single");
    writeInput("_it_single/in_single.txt", lines);
    RunResult r = runMmm(exe, "_it_single", "in_single.txt");
    check(r.exitCode == 0, "single: exit code 0 (got " + std::to_string(r.exitCode) + ")");
    verifyTier("_it_single", 1, in);
  }

  // --- Test 5: zero sinks (empty-design guard) ------------------------------
  {
    // Regression: an input with no sinks used to hit undefined behaviour in
    // calculateMedianX/Y (empty-vector indexing) inside displayParsedData().
    // The binary must now fail fast with a clear error (exit code 1) and
    // write no tier output.
    prepScratch("_it_empty");
    writeInput("_it_empty/in_empty.txt", {});
    RunResult r = runMmm(exe, "_it_empty", "in_empty.txt", true);
    check(r.exitCode == 1, "empty: exit code 1 (got " + std::to_string(r.exitCode) + ")");
    check(!existsNonEmpty("_it_empty", "zeroskew_points_and_lines_z_1.txt"),
          "empty: no tier output written");
    std::ifstream cap("_it_empty/run_out.txt");
    std::stringstream buf;
    buf << cap.rdbuf();
    check(buf.str().find("no sinks") != std::string::npos,
          "empty: error message mentions 'no sinks'");
  }

  // --- Test 6: global all-tier skew (Phase 1) --------------------------------
  {
    // Three tiers, two sinks each, every capacitance = 15 fF. The binary
    // must report a global (all-tier) skew over all 6 real sinks:
    // cross-tier MIV delay propagation is what makes this number meaning-
    // ful - before Phase 1 the MIV delay was dropped and no global figure
    // existed at all.
    //
    // Phase-2 model expectation: delays are path-sum segment Elmore
    // terms (wireR/wireC x placed segment lengths, MIV via R/C from the
    // Phase-2 defaults). With the current DBSCAN defaults
    // (eps=0.085*width=85um here) these three tiers' points are all
    // >85um apart, so every sink is a singleton cluster and the measured
    // skew is 0 ps. The bound below (25 ps) is a regression guard
    // against runaway/unpropagated accounting, not a tight expectation:
    // under the earlier eps=width default the same input measured
    // ~5.5 ps, and clustered inputs on real benchmarks measure up to
    // ~10^2-10^4 ps on the large generated ones (see runs/summary.csv).
    std::vector<std::string> lines = {
        "100 100 1 15", "300 300 1 15",
        "500 500 2 15", "700 200 2 15",
        "200 800 3 15", "900 600 3 15"};
    std::vector<std::array<double, 3>> z1 = {{100,100,1},{300,300,1}};
    std::vector<std::array<double, 3>> z2 = {{500,500,2},{700,200,2}};
    std::vector<std::array<double, 3>> z3 = {{200,800,3},{900,600,3}};
    prepScratch("_it_globalskew");
    writeInput("_it_globalskew/in_globalskew.txt", lines);
    RunResult r = runMmm(exe, "_it_globalskew", "in_globalskew.txt", true);
    check(r.exitCode == 0, "globalskew: exit code 0 (got " +
                               std::to_string(r.exitCode) + ")");
    std::ifstream cap("_it_globalskew/run_out.txt");
    std::stringstream buf;
    buf << cap.rdbuf();
    double skew = -1;
    int checked = -1;
    check(parseGlobalSkew(buf.str(), skew, checked),
          "globalskew: 'Global skew' summary printed to stdout");
    check(checked == 6, "globalskew: all 6 real sinks checked (got " +
                            std::to_string(checked) + ")");
    check(skew >= 0.0 && skew <= 25.0,
          "globalskew: measured all-tier skew within expected bound (got " +
              std::to_string(skew) + " ps)");
    check(buf.str().find("Total dynamic power = ") != std::string::npos,
          "globalskew: Phase 3 power summary printed to stdout");
    check(buf.str().find("MIVs per tier (limit ") != std::string::npos,
          "globalskew: Phase 3 MIV-per-tier report printed to stdout");
    verifyTier("_it_globalskew", 1, z1);
    verifyTier("_it_globalskew", 2, z2);
    verifyTier("_it_globalskew", 3, z3);
  }

  // --- Test 7: CLI / output directory / exit codes (Phase 5) -----------------
  {
    std::vector<std::string> lines = {
        "100 100 1 10", "300 200 1 10", "500 700 1 10", "200 800 1 10"};
    prepScratch("_it_cli");
    writeInput("_it_cli/in_cli.txt", lines);

    // --outdir routes every output (log + tier files) into out/
    RunResult r = runMmmEx(exe, "_it_cli", "in_cli.txt 150 --outdir=out", true);
    check(r.exitCode == 0, "cli: --outdir run exit 0 (got " +
                               std::to_string(r.exitCode) + ")");
    check(existsNonEmpty("_it_cli/out", "zeroskew_points_and_lines_z_1.txt"),
          "cli: tier output written under --outdir");
    check(!existsNonEmpty("_it_cli", "zeroskew_points_and_lines_z_1.txt"),
          "cli: no tier output leaked into cwd when --outdir is set");
    bool logInOut = false;
    {
      FILE *pipe = _popen("dir /b _it_cli\\out\\log_*.txt", "r");
      if (pipe) {
        char name[256];
        if (fgets(name, sizeof(name), pipe)) logInOut = true;
        _pclose(pipe);
      }
    }
    check(logInOut, "cli: log file written under --outdir");
    {
      std::ifstream cap("_it_cli/run_out.txt");
      std::stringstream buf;
      buf << cap.rdbuf();
      check(buf.str().find("Global skew") != std::string::npos,
            "cli: console summary still printed with --outdir");
    }

    // --help: exit 0, usage on stdout, no synthesis
    r = runMmmEx(exe, "_it_cli", "--help", true);
    check(r.exitCode == 0, "cli: --help exit 0 (got " +
                               std::to_string(r.exitCode) + ")");
    {
      std::ifstream cap("_it_cli/run_out.txt");
      std::stringstream buf;
      buf << cap.rdbuf();
      check(buf.str().find("Usage:") != std::string::npos &&
                buf.str().find("--outdir") != std::string::npos,
            "cli: --help prints usage with --outdir");
    }

    // Invalid bound: usage error -> exit 2 (atoi used to silently make 0)
    r = runMmmEx(exe, "_it_cli", "in_cli.txt notanumber", true);
    check(r.exitCode == 2, "cli: invalid bound exit 2 (got " +
                               std::to_string(r.exitCode) + ")");
    {
      std::ifstream cap("_it_cli/run_out.txt");
      std::stringstream buf;
      buf << cap.rdbuf();
      check(buf.str().find("invalid bound") != std::string::npos,
            "cli: invalid bound message mentions the bound");
    }

    // Missing input file: runtime error -> exit 1 with a clear message
    r = runMmmEx(exe, "_it_cli", "no_such_input.txt 150", true);
    check(r.exitCode == 1, "cli: missing input exit 1 (got " +
                               std::to_string(r.exitCode) + ")");
    {
      std::ifstream cap("_it_cli/run_out.txt");
      std::stringstream buf;
      buf << cap.rdbuf();
      check(buf.str().find("Error opening input file") !=
                std::string::npos,
            "cli: missing input message names the file");
    }
  }

  // --- Test 8: topology bound --max-miv-per-tier (Phase 3) -------------------
  {
    // Same multi-tier input as Test 3, but with the MIV-per-tier bound
    // forced to 1: cluster groups must merge down to a single MIV per
    // tier while every sink is still synthesized and exported.
    std::vector<std::string> lines = {
        "100 100 1 10", "300 300 1 10",
        "500 500 2 10", "700 200 2 10",
        "200 800 3 10", "900 600 3 10"};
    std::vector<std::array<double, 3>> z1 = {{100,100,1},{300,300,1}};
    std::vector<std::array<double, 3>> z2 = {{500,500,2},{700,200,2}};
    std::vector<std::array<double, 3>> z3 = {{200,800,3},{900,600,3}};
    prepScratch("_it_bound");
    writeInput("_it_bound/in_bound.txt", lines);
    RunResult r = runMmmEx(exe, "_it_bound",
                           "in_bound.txt 150 --max-miv-per-tier=1", true);
    check(r.exitCode == 0, "bound: exit code 0 (got " +
                               std::to_string(r.exitCode) + ")");
    std::ifstream cap("_it_bound/run_out.txt");
    std::stringstream buf;
    buf << cap.rdbuf();
    std::string out = buf.str();
    // Parse every "z<N>=<count>" token on the MIVs-per-tier console line.
    std::string marker = "MIVs per tier (limit 1):";
    size_t p = out.rfind(marker);
    check(p != std::string::npos, "bound: MIV-per-tier report present");
    bool withinLimit = false;
    if (p != std::string::npos) {
      std::istringstream is(out.substr(p + marker.size()));
      std::string tok;
      withinLimit = true;
      int tiersSeen = 0;
      while (is >> tok) {
        if (tok[0] != 'z') break;
        size_t eq = tok.find('=');
        if (eq == std::string::npos) { withinLimit = false; break; }
        int count = std::atoi(tok.substr(eq + 1).c_str());
        if (count > 1) withinLimit = false;
        tiersSeen++;
      }
      check(tiersSeen >= 1, "bound: per-tier counts parsed");
    }
    check(withinLimit, "bound: every tier within max-miv-per-tier=1");
    verifyTier("_it_bound", 1, z1);
    verifyTier("_it_bound", 2, z2);
    verifyTier("_it_bound", 3, z3);
  }

  // --- Test 9: non-consecutive tiers / z=0 start (review fix) ----------------
  {
    // Sinks only at z=0 and z=2. The old z-1 lookup (with z>1 guard)
    // never chained tier-0 MIVs into tier 2. With previous-present-tier
    // chaining, tier 2's group must contain the tier-0 MIV sinks:
    // tier0 points (100,100),(900,900) are >eps apart (2 singleton
    // clusters -> 2 MIVs), tier2 real sink (500,500) is >eps from both
    // MIV roots -> z2 group = 3 singleton clusters -> MIVs z2=3.
    std::vector<std::string> lines = {
        "100 100 0 10", "900 900 0 10", "500 500 2 10"};
    std::vector<std::array<double, 3>> z0 = {{100,100,0},{900,900,0}};
    std::vector<std::array<double, 3>> z2 = {{500,500,2}};
    prepScratch("_it_tiergap");
    writeInput("_it_tiergap/in_tiergap.txt", lines);
    RunResult r = runMmmEx(exe, "_it_tiergap", "in_tiergap.txt 150", true);
    check(r.exitCode == 0, "tiergap: exit code 0 (got " +
                               std::to_string(r.exitCode) + ")");
    std::ifstream cap("_it_tiergap/run_out.txt");
    std::stringstream buf;
    buf << cap.rdbuf();
    std::string out = buf.str();
    check(out.find("Global sinks checked: 3") != std::string::npos,
          "tiergap: all 3 sinks accounted in global skew");
    check(out.find("z2=3") != std::string::npos,
          "tiergap: tier-0 MIVs chained into tier 2 (z2=3 MIVs)");
    verifyTier("_it_tiergap", 0, z0);
    verifyTier("_it_tiergap", 2, z2);
  }

  std::cerr << "\n" << g_checks << " checks run, " << g_fails << " failed." << std::endl;
  return g_fails == 0 ? 0 : 1;
}
