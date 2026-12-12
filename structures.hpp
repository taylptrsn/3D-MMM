#pragma once
#include <string>
#include <vector>
using namespace std;

// Structure Definitions
struct Layout {
  double width;  // Unit: micrometers (um)
  double height; // Unit: micrometers (um)
  int numDies;   // Unit: None, simply a count
};

struct WireUnits {
  double resistance;  // Unit: ohms per micrometer (ohm/um)
  double capacitance; // Unit: femtofarads per micrometer (fF/um)
};

struct BufferUnits {
  double outputResistance; // Unit: ohms (ohm)
  double inputCapacitance; // Unit: femtofarads (fF)
  double intrinsicDelay;   // Unit: picoseconds (ps)
};

struct TSVUnits {
  double resistance;  // Unit: ohms (ohm)
  double capacitance; // Unit: femtofarads (fF)
};

// Phase 2: MIV (metal inter-layer via) parameters, separated from TSV.
// Defaults are the M3D-ZST/3D-MMM paper values (MIV 2 ohm / 0.1 fF vs
// TSV 35 mohm / 100 fF); TSVUnits still come from benchmark line 4.
// Overridable via --miv-resistance / --miv-capacitance (see utilities.hpp).
struct MIVUnits {
  double resistance;  // Unit: ohms (ohm)
  double capacitance; // Unit: femtofarads (fF)
  MIVUnits(double r = 2.0, double c = 0.1) : resistance(r), capacitance(c) {}
};

struct ClockSource {
  int x, y, z;             // Unit: None, coordinates in an unspecified grid
  double outputResistance; // Unit: ohms (ohm)
};

// Phase 5: input-unit conversion configuration. All internal computation
// uses canonical units (length um, capacitance fF, time ps - see the unit
// comments on the structs above). parseInput() converts file values into
// canonical units using these factors; the defaults are the identity, so
// existing benchmark files (already in canonical units) parse unchanged.
struct UnitConfig {
  double lengthToUm;       // micrometers per input length unit
  double capacitanceToFf;  // femtofarads per input capacitance unit
  double timeToPs;         // picoseconds per input time unit
  string lengthUnit;       // input length unit name: nm | um | mm | m
  string capacitanceUnit;  // input capacitance unit name: fF | pF | aF
  string timeUnit;         // input time unit name: ps | ns | fs
  UnitConfig()
      : lengthToUm(1.0), capacitanceToFf(1.0), timeToPs(1.0),
        lengthUnit("um"), capacitanceUnit("fF"), timeUnit("ps") {}
};

struct Point {
  double x, y;
  int clusterId; // -1 for noise, 0 for unvisited, >0 for cluster IDs
  // Default-initialized so brace construction can never leave clusterId
  // indeterminate (PointComparator sorts by it -> UB otherwise).
  Point(double x_ = 0, double y_ = 0, int cluster_ = 0)
      : x(x_), y(y_), clusterId(cluster_) {}
};

struct Sink {
  int x, y, z;             // Unit: None, coordinates in an unspecified grid
  double inputCapacitance; // Unit: femtofarads (fF)
  double capacitance;      // Unit: femtofarads (fF)
  string color;            // Unit: None, simply a descriptive string
  double delay;            // Unit: picoseconds (ps). For MIV sinks: the
                           // accumulated delay carried from the origin
                           // subtree (see inheritedDelayBelow /
                           // depthFirstDelay in tree.hpp). Real sinks: 0.
  int cluster_id;
  string sink_type;
  // Lineage tag for MIV sinks, assigned by main(): identifies the origin
  // cluster subtree this MIV represents, so global (all-tier) sink delays
  // can be accumulated across tiers. -1 for ordinary (real) sinks.
  int representativeId;
  // Constructor with default sink color set to gray/uncolored
  Sink(int x = 0, int y = 0, int z = 0, double inputCapacitance = 0,
       double capacitance = 0, string color = "Gray", double delay = 0,
       int cluster_id = -1, string sink_type = "sink",
       int representativeId = -1)
      : x(x), y(y), z(z), inputCapacitance(inputCapacitance),
        capacitance(capacitance), color(color), delay(delay),
        cluster_id(cluster_id), sink_type(sink_type),
        representativeId(representativeId) {}
};

struct Node {
  int id;
  vector<Sink> sinks;
  Node *leftChild;
  Node *rightChild;
  string color;
  int dieIndex;
  double capacitance;
  double resistance; // DEPRECATED/unused since the Phase 2 segment model
                     // (use segmentResistance below); kept only for
                     // constructor compatibility at existing call sites
  double elmoreDelay;
  bool isBuffered;
  int x, y, z;
  string node_type;
  int cluster_id;
  double bufferDelay;
  // Phase 2 segment model: electricals of the wire segment from this
  // node's parent into this node (assigned by assignChildSegment in
  // tree.hpp once both endpoints have physical locations).
  double segmentResistance;   // ohms: wireR*length (+ MIV/TSV via R)
  double segmentCapacitance;  // fF: wireC*length (+ TSV C on z-crossings)
  double bufferSize;          // Phase 2 buffer sizing multiplier (1 = the
                              // input bufferUnits operating point)
  double subtreeDelay;        // Phase 2: Elmore delay from this node to
                              // the sinks below it (max over leaves,
                              // including inherited MIV delay at leaves)
  // Phase 3: deferred (look-ahead) placement. When this node's merging
  // point was placed on an L-path between its children, the alternate
  // L-path corner is stored here; zeroSkewTree chooses between the two
  // corners at the parent merge, minimizing wirelength to the sibling.
  bool hasAltPlacement;
  int altX, altY;
  // Phase 3: segment-type flags set by assignChildSegment (for counting
  // MIV/TSV segments against the topology bound).
  bool hasMivSegment;
  bool hasTsvSegment;
  Node(const vector<Sink> &sinks, string color = "Gray",
       double capacitance = 0.0, double resistance = 0.0,
       bool isBuffered = false, int id = 0, int x = -1, int y = -1, int z = -1,
       string node_type = "undefined", int cluster_id = -1,
       double bufferDelay = 0.0, double segmentResistance = 0.0,
       double segmentCapacitance = 0.0, double bufferSize = 1.0,
       double subtreeDelay = 0.0, bool hasAltPlacement = false,
       int altX = -1, int altY = -1, bool hasMivSegment = false,
       bool hasTsvSegment = false)
      : id(id), sinks(sinks), leftChild(nullptr), rightChild(nullptr),
        color(color), capacitance(capacitance), resistance(resistance),
        isBuffered(isBuffered), x(x), y(y), z(z), node_type(node_type),
        cluster_id(cluster_id), bufferDelay(bufferDelay),
        segmentResistance(segmentResistance),
        segmentCapacitance(segmentCapacitance), bufferSize(bufferSize),
        subtreeDelay(subtreeDelay), hasAltPlacement(hasAltPlacement),
        altX(altX), altY(altY), hasMivSegment(hasMivSegment),
        hasTsvSegment(hasTsvSegment) {}
};
