#pragma once
#include "structures.hpp"
#include "globals.hpp"
#include <iostream>     // for cout, cerr
#include <vector>       // for vector<>
#include <string>       // for string
#include <cmath>        // for abs, floor, ceil
#include <algorithm>    // for max_element, min_element
#include <limits>       // for numeric_limits
#include <fstream>      // for file operations
#include <map>
#include <set>
#include <cctype>    // tolower() in the CLI unit parser (Phase 5)
#include <climits>   // INT_MAX bound check in the CLI parser
#include <cstdio>    // FIX: remove() is used below
#include <cstdlib>   // strtol() in the CLI parser
#include <stdexcept> // FIX: runtime_error is thrown by the empty-input guards
#include <sys/stat.h> // stat()/mkdir() for --outdir handling (Phase 5)
#ifdef _WIN32
#include <direct.h> // _mkdir()/_stat() declarations
#endif
using namespace std;

// Utility Functions
// Function to calculate the Manhattan distance between two sinks
int manhattanDistance(const Sink &a, const Sink &b) {
  return abs(a.x - b.x) + abs(a.y - b.y);
}
double euclideanDistance(const Point &a, const Point &b) {
  return sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}
// Helper function to collect all sinks from the tree into a vector
void collectSinks(Node *node, std::vector<Sink> &sinkVector) {
  if (node == nullptr) {
    return; // Base case: if the node is null, return.
  }

  // Add sinks from the current node to the vector
  sinkVector.insert(sinkVector.end(), node->sinks.begin(), node->sinks.end());

  // Recursively collect sinks from left and right children
  collectSinks(node->leftChild, sinkVector);
  collectSinks(node->rightChild, sinkVector);
}
std::vector<Sink> treeToSinkVector(Node *root) {
  std::vector<Sink> sinkVector;
  collectSinks(root, sinkVector);
  return sinkVector;
}
// Function to filter points based on distance
vector<Point> filterPoints(const vector<Point> &points, double minDistance) {
  vector<Point> filteredPoints;
  for (const auto &point : points) {
    bool tooClose = false;
    for (const auto &filteredPoint : filteredPoints) {
      if (euclideanDistance(point, filteredPoint) < minDistance) {
        tooClose = true;
        break;
      }
    }
    if (!tooClose) {
      filteredPoints.push_back(point);
    }
  }
  return filteredPoints;
}



// Function to calculate the median of x coordinates
int calculateMedianX(const vector<Sink> &sinks) {
  // FIX: empty input used to fall into the even-count branch and index
  // xCoordinates[(size_t)0 - 1] - undefined behavior. The min/max helpers
  // below already throw on empty input; be consistent.
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine median X.");
  }
  vector<int> xCoordinates;
  xCoordinates.reserve(sinks.size()); // Pre-allocate for efficiency
  for (const auto &sink : sinks) {
    xCoordinates.push_back(sink.x);
  }
  sort(xCoordinates.begin(), xCoordinates.end());
  if (xCoordinates.size() % 2 == 0) {
    // Even number of elements, take the average of the middle two
    size_t middleIndex = xCoordinates.size() / 2;
    return (xCoordinates[middleIndex - 1] + xCoordinates[middleIndex]) / 2;
  } else {
    // Odd number of elements, take the middle element
    return xCoordinates[xCoordinates.size() / 2];
  }
}
// Function to calculate the median of y coordinates
int calculateMedianY(const vector<Sink> &sinks) {
  // FIX: empty-input guard, same as calculateMedianX above.
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine median Y.");
  }
  vector<int> yCoordinates;
  yCoordinates.reserve(sinks.size()); // Pre-allocate for efficiency
  for (const auto &sink : sinks) {
    yCoordinates.push_back(sink.y);
  }
  sort(yCoordinates.begin(), yCoordinates.end());
  if (yCoordinates.size() % 2 == 0) {
    // Even number of elements, take the average of the middle two
    size_t middleIndex = yCoordinates.size() / 2;
    return (yCoordinates[middleIndex - 1] + yCoordinates[middleIndex]) / 2;
  } else {
    // Odd number of elements, take the middle element
    return yCoordinates[yCoordinates.size() / 2];
  }
}

// Function to return the minimum x value in the set of sinks
int getMinX(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine minimum X.");
  }
  int minX = sinks[0].x;
  for (const auto &sink : sinks) {
    if (sink.x < minX) {
      minX = sink.x;
    }
  }
  return minX;
}

// Function to return the maximum x value in the set of sinks
int getMaxX(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine maximum X.");
  }
  int maxX = sinks[0].x;
  for (const auto &sink : sinks) {
    if (sink.x > maxX) {
      maxX = sink.x;
    }
  }
  return maxX;
}

// Function to return the minimum y value in the set of sinks
int getMinY(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine minimum Y.");
  }
  int minY = sinks[0].y;
  for (const auto &sink : sinks) {
    if (sink.y < minY) {
      minY = sink.y;
    }
  }
  return minY;
}

// Function to return the maximum y value in the set of sinks
int getMaxY(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine maximum Y.");
  }
  int maxY = sinks[0].y;
  for (const auto &sink : sinks) {
    if (sink.y > maxY) {
      maxY = sink.y;
    }
  }
  return maxY;
}

// Function to return the minimum z value in the set of sinks
int getMinZ(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine minimum Z.");
  }
  int minZ = sinks[0].z;
  for (const auto &sink : sinks) {
    if (sink.z < minZ) {
      minZ = sink.z;
    }
  }
  return minZ;
}

// Function to return the maximum z value in the set of sinks
int getMaxZ(const vector<Sink> &sinks) {
  if (sinks.empty()) {
    throw runtime_error("No sinks available to determine maximum Z.");
  }
  int maxZ = sinks[0].z;
  for (const auto &sink : sinks) {
    if (sink.z > maxZ) {
      maxZ = sink.z;
    }
  }
  return maxZ;
}

// Phase 5: join an output directory and a file name. Empty directory
// means the current working directory (all pre-Phase-5 behavior).
string joinPath(const string &dir, const string &file) {
  if (dir.empty())
    return file;
  char last = dir[dir.size() - 1];
  if (last == '/' || last == '\\')
    return dir + file;
  return dir + "/" + file;
}

// Phase 5: create the output directory (including parents) if needed.
// Returns false if a path component exists but is not a directory, or a
// directory cannot be created. Empty dir (cwd) always succeeds.
bool ensureOutputDirectory(const string &dir) {
  if (dir.empty())
    return true;
  string path = dir;
  while (path.size() > 1 && (path[path.size() - 1] == '/' ||
                             path[path.size() - 1] == '\\'))
    path.erase(path.size() - 1);
  for (size_t i = 1; i <= path.size(); ++i) {
    if (i != path.size() && path[i] != '/' && path[i] != '\\')
      continue;
    string prefix = path.substr(0, i);
    if (prefix.empty() || prefix == "." ||
        (prefix.size() == 2 && prefix[1] == ':')) // Windows drive root
      continue;
#ifdef _WIN32
    struct _stat st;
    if (_stat(prefix.c_str(), &st) == 0) {
      if (!(st.st_mode & _S_IFDIR))
        return false;
    } else if (_mkdir(prefix.c_str()) != 0) {
      return false;
    }
#else
    struct stat st;
    if (stat(prefix.c_str(), &st) == 0) {
      if (!S_ISDIR(st.st_mode))
        return false;
    } else if (mkdir(prefix.c_str(), 0777) != 0) {
      return false;
    }
#endif
  }
  return true;
}

// FIX: the z-range used to be hardcoded to 1..10. Designs with more tiers
// left stale output files behind, and the exporters open those files in
// append mode, so results from a previous run would silently mix in.
// Phase 5: `outDir` (default "") selects the directory to clean.
// `minZ` (default 1) is the lowest tier present in the design; review
// fix: z=0/negative tiers append to the same filenames and were missed
// by the old 1..maxZ loop, duplicating their blocks on re-runs.
void cleanupPreviousFiles(int maxZ, const string &outDir = "", int minZ = 1) {
  // Delete DBSCAN results files
  for (int z = minZ; z <= maxZ; z++) {
    string dbscan_file =
        joinPath(outDir, "dbscan_results_z_" + to_string(z) + ".csv");
    string zeroskew_file =
        joinPath(outDir, "zeroskew_points_and_lines_z_" + to_string(z) +
                             ".txt");

    // Remove files if they exist
    if (remove(dbscan_file.c_str()) == 0) {
      cout << "Deleted previous " << dbscan_file << endl;
    }
    if (remove(zeroskew_file.c_str()) == 0) {
      cout << "Deleted previous " << zeroskew_file << endl;
    }
  }
}

void print_points(const std::string &label, const std::vector<Point> &points) {
  std::cout << label << ": ";
  for (const auto &point : points) {
    std::cout << "(" << point.x << ", " << point.y << ") ";
  }
  std::cout << std::endl;
}

Point roundCoordinates(const Point &p) {
  // Ensure one coordinate is rounded up and the other is rounded down
  if (p.x - floor(p.x) >= 0.5) {
    return {ceil(p.x), floor(p.y)};
  } else {
    return {floor(p.x), ceil(p.y)};
  }
}

bool isCoordinateUsedByLeaf(Node *root, int x, int y) {
  if (!root)
    return false;

  // If this is a leaf node (sink), check coordinates
  if (!root->leftChild && !root->rightChild) {
    if (root->x == x && root->y == y)
      return true;
  }

  // Recursively check children
  return isCoordinateUsedByLeaf(root->leftChild, x, y) ||
         isCoordinateUsedByLeaf(root->rightChild, x, y);
}
Point findNearestFreePoint(Node *root, Point original, int maxDistance = 5) {
  // If original point is free, return it
  if (!isCoordinateUsedByLeaf(root, original.x, original.y)) {
    return original;
  }

  // Search in expanding square pattern
  for (int d = 1; d <= maxDistance; d++) {
    // Check points in a square pattern around the original
    for (int dx = -d; dx <= d; dx++) {
      for (int dy = -d; dy <= d; dy++) {
        Point candidate = {original.x + dx, original.y + dy};
        if (!isCoordinateUsedByLeaf(root, candidate.x, candidate.y)) {
          return candidate;
        }
      }
    }
  }
  return original; // If no free point found, return original
}

// =====================================================================
// Phase 5: command-line parsing + input-unit conversion configuration
// =====================================================================

struct CliOptions {
  string inputFile;   // default "benchmark10.txt"
  int bound;          // default 150
  string outputDir;   // default "" (current working directory)
  UnitConfig units;   // input units to convert from (default canonical)
  double mivResistance;   // Phase 2: MIV resistance (ohm, default 2.0)
  double mivCapacitance;  // Phase 2: MIV capacitance (fF, default 0.1)
  int maxMivPerTier;      // Phase 3: topology bound (0 = use bound)
  double voltage;         // Phase 3: clock voltage (V, default 1.0)
  double frequencyHz;     // Phase 3: clock frequency (Hz, default 1e9)
  double dbscanEpsUm;     // clustering eps in um (0 = 0.085*layout.width)
  int dbscanMinPts;       // clustering minPts (default 1)
  double dbscanAdaptiveK; // if >0: per-tier eps = K*sqrt(area/N_tier),
                          // overriding dbscanEpsUm (see main.cpp)
  bool showHelp;      // -h / --help was given
  CliOptions()
      : inputFile("benchmark10.txt"), bound(150), mivResistance(2.0),
        mivCapacitance(0.1), maxMivPerTier(0), voltage(1.0),
        frequencyHz(1e9), dbscanEpsUm(0.0), dbscanMinPts(1),
        dbscanAdaptiveK(0.0), showHelp(false) {}
};

static string lowercaseAscii(const string &s) {
  string out = s;
  for (size_t i = 0; i < out.size(); ++i)
    out[i] = (char)tolower((unsigned char)out[i]);
  return out;
}

// Map unit names (case-insensitive) to conversion factors. Returns false
// with a descriptive `error` for unknown names.
bool unitConfigForNames(const string &lengthUnit, const string &capUnit,
                        const string &timeUnit, UnitConfig &out,
                        string &error) {
  string lu = lowercaseAscii(lengthUnit);
  string cu = lowercaseAscii(capUnit);
  string tu = lowercaseAscii(timeUnit);
  UnitConfig cfg;
  if (lu == "nm") {
    cfg.lengthToUm = 0.001;
    cfg.lengthUnit = "nm";
  } else if (lu == "um" || lu == "micrometer" || lu == "micrometers") {
    cfg.lengthToUm = 1.0;
    cfg.lengthUnit = "um";
  } else if (lu == "mm" || lu == "millimeter" || lu == "millimeters") {
    cfg.lengthToUm = 1000.0;
    cfg.lengthUnit = "mm";
  } else if (lu == "m" || lu == "meter" || lu == "meters") {
    cfg.lengthToUm = 1000000.0;
    cfg.lengthUnit = "m";
  } else {
    error = "unknown length unit '" + lengthUnit +
            "' (expected nm, um, mm, or m)";
    return false;
  }
  if (cu == "ff") {
    cfg.capacitanceToFf = 1.0;
    cfg.capacitanceUnit = "fF";
  } else if (cu == "pf") {
    cfg.capacitanceToFf = 1000.0;
    cfg.capacitanceUnit = "pF";
  } else if (cu == "af") {
    cfg.capacitanceToFf = 0.001;
    cfg.capacitanceUnit = "aF";
  } else {
    error = "unknown capacitance unit '" + capUnit +
            "' (expected fF, pF, or aF)";
    return false;
  }
  if (tu == "ps") {
    cfg.timeToPs = 1.0;
    cfg.timeUnit = "ps";
  } else if (tu == "ns") {
    cfg.timeToPs = 1000.0;
    cfg.timeUnit = "ns";
  } else if (tu == "fs") {
    cfg.timeToPs = 0.001;
    cfg.timeUnit = "fs";
  } else {
    error = "unknown time unit '" + timeUnit + "' (expected ps, ns, or fs)";
    return false;
  }
  out = cfg;
  return true;
}

string cliUsage(const string &prog) {
  string p = prog.empty() ? "mmm" : prog;
  return "Usage: " + p + " [inputFile] [bound] [outputDir] [options]\n"
         "  inputFile            benchmark file (default: benchmark10.txt)\n"
         "  bound                positive integer (default: 150)\n"
         "  outputDir            where log/output files go (default: .)\n"
         "Options:\n"
         "  -h, --help           show this help and exit 0\n"
         "  --bound=N            same as the bound positional\n"
         "  --outdir=DIR         same as the outputDir positional\n"
         "  --output-dir=DIR     alias for --outdir\n"
         "  --length-unit=UNIT   input length unit: nm | um | mm | m "
         "(default: um)\n"
         "  --cap-unit=UNIT      input capacitance unit: fF | pF | aF "
         "(default: fF)\n"
         "  --time-unit=UNIT     input time unit: ps | ns | fs "
         "(default: ps)\n"
         "  --miv-resistance=R   MIV resistance in ohms (default: 2.0)\n"
         "  --miv-capacitance=C  MIV capacitance in fF (default: 0.1)\n"
         "  --max-miv-per-tier=N topology bound: max MIVs inserted per "
         "tier\n"
         "                       (default: 0 = use bound)\n"
         "  --voltage=V          clock voltage in volts (default: 1.0)\n"
         "  --frequency=F        clock frequency in Hz (default: 1e9)\n"
         "  --dbscan-eps=UM      DBSCAN neighborhood radius in um "
         "(default:\n"
         "                       0.085 * layout width)\n"
         "  --dbscan-min-pts=N   DBSCAN minimum points per cluster "
         "(default: 1)\n"
         "  --dbscan-adaptive-k=K per-tier eps = K*sqrt(layout area / "
         "sinks in\n"
         "                       tier); overrides --dbscan-eps when set "
         "(e.g. 0.85)\n"
         "Unit conversion: input values are converted to canonical units "
         "(um,\nohm/um, fF/um, ohm, fF, ps) on read; all output is in "
         "canonical units.\n"
         "Exit codes: 0 = success/help, 1 = input/runtime error, "
         "2 = usage error.\n";
}

// Parse argv into opts. Backward compatible with the old minimal form
// `mmm [inputFile] [bound]`: positionals fill inputFile, bound, then
// outputDir in that order, and options may appear in any order.
// Returns false (with `error` set) on any usage problem; main maps that
// to exit code 2 with cliUsage() on stderr.
bool parseCliArgs(int argc, char **argv, CliOptions &opts, string &error) {
  opts = CliOptions();
  string lengthUnit = "um", capUnit = "fF", timeUnit = "ps";
  int positional = 0;

  struct BoundParser {
    CliOptions *opts;
    string *error;
    bool parse(const string &s) const {
      char *end = nullptr;
      long v = strtol(s.c_str(), &end, 10);
      if (end == s.c_str() || *end != '\0' || v < 1 || v > INT_MAX) {
        *error =
            "invalid bound '" + s + "' (expected a positive integer)";
        return false;
      }
      opts->bound = (int)v;
      return true;
    }
  };
  BoundParser boundParser{&opts, &error};

  // Helper for `--name=value` and `--name value` forms.
  struct OptionValue {
    const string *arg;
    int *index;
    int argc;
    char **argv;
    string *error;
    bool hasPrefix(const string &prefix) const {
      return arg->compare(0, prefix.size(), prefix) == 0;
    }
    bool valueAfter(const string &prefix, string &value) const {
      if (arg->compare(0, prefix.size(), prefix) == 0) {
        value = arg->substr(prefix.size()); // may be "" -> caller validates
        return true;
      }
      if (*index + 1 >= argc) {
        *error = "option '" + prefix.substr(0, prefix.size() - 1) +
                 "' requires a value";
        return false;
      }
      value = argv[++(*index)];
      return true;
    }
  };

  for (int i = 1; i < argc; ++i) {
    string arg = argv[i];
    OptionValue opt{&arg, &i, argc, argv, &error};
    string value;
    if (arg == "-h" || arg == "--help") {
      opts.showHelp = true;
    } else if (opt.hasPrefix("--bound=") || arg == "--bound") {
      if (!opt.valueAfter("--bound=", value) ||
          !boundParser.parse(value))
        return false;
    } else if (opt.hasPrefix("--outdir=") || arg == "--outdir" ||
               opt.hasPrefix("--output-dir=") || arg == "--output-dir") {
      string prefix = opt.hasPrefix("--output-dir") ? "--output-dir="
                                                    : "--outdir=";
      if (!opt.valueAfter(prefix, value))
        return false;
      opts.outputDir = value;
    } else if (opt.hasPrefix("--length-unit=") || arg == "--length-unit") {
      if (!opt.valueAfter("--length-unit=", value))
        return false;
      lengthUnit = value;
    } else if (opt.hasPrefix("--cap-unit=") || arg == "--cap-unit" ||
               opt.hasPrefix("--capacitance-unit=") ||
               arg == "--capacitance-unit") {
      string prefix =
          opt.hasPrefix("--capacitance") ? "--capacitance-unit=" : "--cap-unit=";
      if (!opt.valueAfter(prefix, value))
        return false;
      capUnit = value;
    } else if (opt.hasPrefix("--time-unit=") || arg == "--time-unit") {
      if (!opt.valueAfter("--time-unit=", value))
        return false;
      timeUnit = value;
    } else if (opt.hasPrefix("--miv-resistance=") ||
               arg == "--miv-resistance" ||
               opt.hasPrefix("--miv-capacitance=") ||
               arg == "--miv-capacitance") {
      bool isR = opt.hasPrefix("--miv-resistance");
      string prefix = isR ? "--miv-resistance=" : "--miv-capacitance=";
      if (!opt.valueAfter(prefix, value))
        return false;
      char *end = nullptr;
      double v = strtod(value.c_str(), &end);
      if (end == value.c_str() || *end != '\0' || v < 0 ||
          !std::isfinite(v)) {
        error = "invalid " +
                string(isR ? "miv resistance" : "miv capacitance") + " '" +
                value + "' (expected a non-negative number)";
        return false;
      }
      if (isR)
        opts.mivResistance = v;
      else
        opts.mivCapacitance = v;
    } else if (opt.hasPrefix("--max-miv-per-tier=") ||
               arg == "--max-miv-per-tier") {
      if (!opt.valueAfter("--max-miv-per-tier=", value))
        return false;
      char *end = nullptr;
      long v = strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || v < 0 || v > INT_MAX) {
        error = "invalid max-miv-per-tier '" + value +
                "' (expected a non-negative integer; 0 = use bound)";
        return false;
      }
      opts.maxMivPerTier = (int)v;
    } else if (opt.hasPrefix("--voltage=") || arg == "--voltage" ||
               opt.hasPrefix("--frequency=") || arg == "--frequency" ||
               opt.hasPrefix("--frequency-hz=") ||
               arg == "--frequency-hz") {
      bool isVoltage = opt.hasPrefix("--voltage");
      string prefix = isVoltage ? "--voltage="
                                : (opt.hasPrefix("--frequency-hz")
                                       ? "--frequency-hz="
                                       : "--frequency=");
      if (!opt.valueAfter(prefix, value))
        return false;
      char *end = nullptr;
      double v = strtod(value.c_str(), &end);
      if (end == value.c_str() || *end != '\0' || v <= 0 ||
          !std::isfinite(v)) {
        error = "invalid " +
                string(isVoltage ? "voltage" : "frequency") + " '" + value +
                "' (expected a positive number)";
        return false;
      }
      if (isVoltage)
        opts.voltage = v;
      else
        opts.frequencyHz = v;
    } else if (opt.hasPrefix("--dbscan-eps=") || arg == "--dbscan-eps") {
      if (!opt.valueAfter("--dbscan-eps=", value))
        return false;
      char *end = nullptr;
      double v = strtod(value.c_str(), &end);
      if (end == value.c_str() || *end != '\0' || v <= 0 ||
          !std::isfinite(v)) {
        error = "invalid dbscan-eps '" + value +
                "' (expected a positive number, in um)";
        return false;
      }
      opts.dbscanEpsUm = v;
    } else if (opt.hasPrefix("--dbscan-min-pts=") ||
               arg == "--dbscan-min-pts") {
      if (!opt.valueAfter("--dbscan-min-pts=", value))
        return false;
      char *end = nullptr;
      long v = strtol(value.c_str(), &end, 10);
      if (end == value.c_str() || *end != '\0' || v < 1 || v > INT_MAX) {
        error = "invalid dbscan-min-pts '" + value +
                "' (expected a positive integer)";
        return false;
      }
      opts.dbscanMinPts = (int)v;
    } else if (opt.hasPrefix("--dbscan-adaptive-k=") ||
               arg == "--dbscan-adaptive-k") {
      if (!opt.valueAfter("--dbscan-adaptive-k=", value))
        return false;
      char *end = nullptr;
      double v = strtod(value.c_str(), &end);
      if (end == value.c_str() || *end != '\0' || v <= 0 ||
          !std::isfinite(v)) {
        error = "invalid dbscan-adaptive-k '" + value +
                "' (expected a positive number)";
        return false;
      }
      opts.dbscanAdaptiveK = v;
    } else if (arg.size() > 1 && arg[0] == '-') {
      error = "unknown option '" + arg + "'";
      return false;
    } else if (positional == 0) {
      opts.inputFile = arg;
      ++positional;
    } else if (positional == 1) {
      if (!boundParser.parse(arg))
        return false;
      ++positional;
    } else if (positional == 2) {
      opts.outputDir = arg;
      ++positional;
    } else {
      error = "unexpected extra argument '" + arg + "'";
      return false;
    }
  }
  return unitConfigForNames(lengthUnit, capUnit, timeUnit, opts.units, error);
}

// Parse input from a file, converting values from the input units in the
// global `inputUnits` (Phase 5; identity by default) to canonical units
// (um, ohm/um, fF/um, ohm, fF, ps). Throws std::runtime_error with a
// descriptive message on open failure or malformed/truncated input -
// callers (main) map that to exit code 1. Previously this called exit(1)
// mid-stream (with cout redirected to the log) and silently accepted
// short files.
void parseInput(const string &filename) {
  ifstream inputFile(filename);
  if (!inputFile.is_open())
    throw runtime_error("Error opening input file '" + filename + "'");
  auto require = [&inputFile, &filename](const string &what) {
    if (!inputFile)
      throw runtime_error("Malformed input file '" + filename +
                          "': missing or invalid " + what);
  };
  // Physical-parameter validation (review fix): non-finite ("inf"/"nan"
  // tokens parse as doubles) or sign-invalid values used to flow into
  // the ZSM equations (division by wire R/C, sqrt of negative terms,
  // lround of infinity) as NaN/UB instead of a clean input error.
  auto checkBad = [&filename](bool bad, const char *what) {
    if (bad)
      throw runtime_error("Malformed input file '" + filename + "': " +
                          what);
  };
  const double lenFac = inputUnits.lengthToUm;
  const double capFac = inputUnits.capacitanceToFf;
  const double timeFac = inputUnits.timeToPs;
  auto toCoord = [lenFac](double v) { return (int)std::lround(v * lenFac); };

  double rawWidth, rawHeight;
  inputFile >> rawWidth >> rawHeight >> layout.numDies;
  require("layout line (width height numDies)");
  checkBad(!std::isfinite(rawWidth) || !std::isfinite(rawHeight) ||
               rawWidth <= 0 || rawHeight <= 0 || layout.numDies < 0,
           "layout dimensions must be positive and finite, numDies >= 0");
  layout.width = rawWidth * lenFac;
  layout.height = rawHeight * lenFac;
  inputFile.ignore(numeric_limits<streamsize>::max(),
                   '\n'); // Ignore the rest of the line
  double rawWireR, rawWireC;
  inputFile >> rawWireR >> rawWireC;
  require("wire line (resistance capacitance)");
  checkBad(!std::isfinite(rawWireR) || !std::isfinite(rawWireC) ||
               rawWireR <= 0 || rawWireC <= 0,
           "wire resistance/capacitance must be positive (merging-point "
           "equations divide by both)");
  wireUnits.resistance = rawWireR / lenFac;
  wireUnits.capacitance = rawWireC * capFac / lenFac;
  inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  inputFile >> bufferUnits.outputResistance >> bufferUnits.inputCapacitance >>
      bufferUnits.intrinsicDelay;
  require("buffer line (outputResistance inputCapacitance intrinsicDelay)");
  checkBad(!std::isfinite(bufferUnits.outputResistance) ||
               !std::isfinite(bufferUnits.inputCapacitance) ||
               !std::isfinite(bufferUnits.intrinsicDelay) ||
               bufferUnits.outputResistance < 0 ||
               bufferUnits.inputCapacitance < 0 ||
               bufferUnits.intrinsicDelay < 0,
           "buffer parameters must be finite and non-negative");
  bufferUnits.inputCapacitance *= capFac;
  bufferUnits.intrinsicDelay *= timeFac;
  inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  inputFile >> tsvUnits.resistance >> tsvUnits.capacitance;
  require("TSV line (resistance capacitance)");
  checkBad(!std::isfinite(tsvUnits.resistance) ||
               !std::isfinite(tsvUnits.capacitance) ||
               tsvUnits.resistance < 0 || tsvUnits.capacitance < 0,
           "TSV parameters must be finite and non-negative");
  tsvUnits.capacitance *= capFac;
  inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  double rawClockX, rawClockY;
  inputFile >> rawClockX >> rawClockY >> clockSource.z >>
      clockSource.outputResistance;
  require("clock source line (x y z outputResistance)");
  checkBad(!std::isfinite(rawClockX) || !std::isfinite(rawClockY) ||
               !std::isfinite(clockSource.outputResistance) ||
               clockSource.outputResistance < 0,
           "clock source coordinates/resistance must be finite, "
           "resistance non-negative");
  clockSource.x = toCoord(rawClockX);
  clockSource.y = toCoord(rawClockY);
  inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  inputFile >> numSinks;
  require("sink count line");
  if (numSinks < 0)
    throw runtime_error("Malformed input file '" + filename +
                        "': negative sink count");
  inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  sinks.clear(); // re-parsing must not accumulate into previous contents
  for (int i = 0; i < numSinks; ++i) {
    double sx, sy, scap;
    int sz;
    inputFile >> sx >> sy >> sz >> scap;
    require("sink " + to_string(i + 1) + " (x y z inputCapacitance)");
    checkBad(!std::isfinite(sx) || !std::isfinite(sy) ||
                 !std::isfinite(scap) || scap < 0,
             "sink coordinates/capacitance must be finite, capacitance "
             "non-negative");
    Sink sink;
    sink.x = toCoord(sx);
    sink.y = toCoord(sy);
    sink.z = sz;
    sink.inputCapacitance = scap * capFac;
    sinks.push_back(sink);
    inputFile.ignore(numeric_limits<streamsize>::max(), '\n');
  }
  inputFile.close();
}

void displayParsedData() {
  // Phase 5: values below are canonical (converted) units; say so when
  // the input file used different ones.
  if (inputUnits.lengthUnit != "um" ||
      inputUnits.capacitanceUnit != "fF" || inputUnits.timeUnit != "ps") {
    cout << "Input units converted to canonical (um, fF, ps): length="
         << inputUnits.lengthUnit
         << ", capacitance=" << inputUnits.capacitanceUnit
         << ", time=" << inputUnits.timeUnit << endl;
  }
  cout << "Layout Area: (" << layout.width << "," << layout.height
       << ")(x,y)(um)" << endl;
  cout << "Number Of Dies: " << layout.numDies << endl;
  cout << "Unit Wire Resistance: " << wireUnits.resistance << "(ohm/um)"
       << endl;
  cout << "Unit Wire Capacitance: " << wireUnits.capacitance << "(fF/um)"
       << endl;
  cout << "Buffer Output Resistance(ohm): " << bufferUnits.outputResistance
       << endl;
  cout << "Buffer Input Capacitance(fF): " << bufferUnits.inputCapacitance
       << endl;
  cout << "Buffer Intrinsic Delay(ps): " << bufferUnits.intrinsicDelay << endl;
  cout << "TSV Resistance(ohm): " << tsvUnits.resistance << endl;
  cout << "TSV Capacitance(fF): " << tsvUnits.capacitance << endl;
  cout << "Clock Source: (" << clockSource.x << "," << clockSource.y << ","
       << clockSource.z << ")(x,y,z) " << endl;
  cout << "Clock Output resistance(ohm): " << clockSource.outputResistance
       << endl;
  cout << endl;
  cout << "Sinks:" << endl;
  for (const auto &sink : sinks) {
    cout << "(" << sink.x << "," << sink.y << "," << sink.z
         << ")(x,y,z), Input Capacitance - " << sink.inputCapacitance << " fF"
         << endl;
  }
  cout << endl;
  // FIX: guard empty input. calculateMedianX/Y now throw on an empty vector
  // (they used to index it out of bounds), and main() rejects sinkless
  // designs before synthesis; this guard keeps the function safe to call
  // directly (e.g. from unit tests) and prints a clean summary instead.
  if (sinks.empty()) {
    cout << "Median of x coordinates: n/a (no sinks given)" << endl;
    cout << "Median of y coordinates: n/a (no sinks given)" << endl;
    return;
  }
  cout << "Median of x coordinates: " << calculateMedianX(sinks) << endl;
  cout << "Median of y coordinates: " << calculateMedianY(sinks) << endl;
}

void exportNode(Node *node, std::ofstream &file) {
  if (!node) {
    return;
  }
  // Check if the node is a leaf node or MIV node
  bool isLeaf = node->leftChild == nullptr && node->rightChild == nullptr;
  bool isMIV = node->node_type == "MIV";
  // Export the current node with special notation for leaf nodes and MIVs
  if (isLeaf) {
    file << "P " << node->x << " " << node->y << " (Leaf Node)" << std::endl;
  } else if (isMIV) {
    file << "P " << node->x << " " << node->y << " (MIV Node)" << std::endl;
  } else {
    file << "P " << node->x << " " << node->y << std::endl;
  }
  // Export the lines to children
  if (node->leftChild) {
    file << "L " << node->x << " " << node->y << " " << node->leftChild->x
         << " " << node->leftChild->y << std::endl;
    exportNode(node->leftChild, file);
  }
  if (node->rightChild) {
    file << "L " << node->x << " " << node->y << " " << node->rightChild->x
         << " " << node->rightChild->y << std::endl;
    exportNode(node->rightChild, file);
  }
}

void exportPointsAndLines(Node *root, const std::string &filename) {
  // Open file in append mode
  std::ofstream file(filename, std::ios::app);
  if (!file.is_open()) {
    std::cerr << "Error opening file for writing: " << filename << std::endl;
    return;
  }

  // Add separator between subtrees
  file << "\n# New Subtree\n";
  exportNode(root, file);
  file.close();
}
