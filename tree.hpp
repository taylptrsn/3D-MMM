#pragma once
#include "structures.hpp"
#include "utilities.hpp"
#include "globals.hpp"
#include <vector>
#include <unordered_map>
using namespace std;


Node *createClockSourceNode() {
  Node *clockNode = new Node({}, "ClockSource", 0.0, 0.0, false, nodeID++);
  clockNode->x = clockSource.x;
  clockNode->y = clockSource.y;
  clockNode->z = clockSource.z;
  return clockNode;
}

bool areCoordsNearlyIdentical(const Sink &s1, const Sink &s2,
                              int threshold = 1) {
  // FIX: previously also required s1.z != s2.z, so same-tier sinks with
  // identical (x,y) were never adjusted - exactly the case that breaks the
  // median partition in AbsTreeGen3D (empty side -> infinite recursion or
  // crash in getMinX on an empty vector).
  return abs(s1.x - s2.x) <= threshold && abs(s1.y - s2.y) <= threshold;
}
// Add this function to adjust coordinates
vector<Sink> adjustNearlyIdenticalCoords(vector<Sink> sinks) {
  // FIX: two defects in the original single-pass (+1,+1) version:
  //  1) A shift of exactly the threshold distance can land the moved sink
  //     precisely on top of the sink it was being separated from: the pair
  //     (115,347)/(114,346) both ended at (115,347). Shifting by
  //     (threshold+1, threshold+1) makes the moved sink always differ from
  //     the trigger by at least threshold+1 in x (and in y).
  //  2) One pass is not enough: a sink shifted away from sinks[i] can land
  //     on - or within the threshold of - an *earlier* sink that was already
  //     compared and never revisited (e.g. {(3,3),(0,0),(1,1)} ends as
  //     {(3,3),(0,0),(3,3)} with a single (+2,+2) pass). Passes now repeat
  //     until no pair is within the threshold anymore, so the postcondition
  //     is: no two sinks are nearly identical (in particular, none equal).
  // The pass cap keeps pathological input from hanging; the degenerate-
  // partition safety net in AbsTreeGen3D remains the ultimate backstop.
  // (Empirically: <= 6 passes on exhaustive 3/4-point configs over a dense
  // grid and on clustered random configs up to n=200; the cap is >10x that.)
  const int kThreshold = 1; // keep in sync with areCoordsNearlyIdentical()'s default
  const int kShift = kThreshold + 1;
  const int kMaxPasses = 64;
  for (int pass = 0; pass < kMaxPasses; ++pass) {
    bool moved = false;
    for (size_t i = 0; i < sinks.size(); i++) {
      for (size_t j = i + 1; j < sinks.size(); j++) {
        if (areCoordsNearlyIdentical(sinks[i], sinks[j], kThreshold)) {
          // Offset the later sink diagonally away from the earlier one
          sinks[j].x += kShift;
          sinks[j].y += kShift;
          moved = true;
        }
      }
    }
    if (!moved)
      break;
  }
  return sinks;
}

void extractSinks(Node *node, std::vector<Sink> &sinks) {
  if (!node) {
    return;
  }
  sinks.insert(sinks.end(), node->sinks.begin(), node->sinks.end());
  extractSinks(node->leftChild, sinks);
  extractSinks(node->rightChild, sinks);
}

Node *findLCA(Node *root, int node1ID, int node2ID) {
  if (root == nullptr || root->id == node1ID || root->id == node2ID) {
    return root;
  }

  Node *leftLCA = findLCA(root->leftChild, node1ID, node2ID);
  Node *rightLCA = findLCA(root->rightChild, node1ID, node2ID);

  if (leftLCA && rightLCA)
    return root;
  return (leftLCA != nullptr) ? leftLCA : rightLCA;
}
// Helper function to find a node by its ID
Node *findNodeById(Node *node, int id) {
  if (node == nullptr)
    return nullptr; // Base case: node is null
  if (node->id == id)
    return node;

  // Recursively search in the left subtree
  Node *leftResult = findNodeById(node->leftChild, id);
  if (leftResult != nullptr)
    return leftResult; // Found in the left subtree

  // Recursively search in the right subtree
  return findNodeById(node->rightChild,
                      id); // Could return nullptr if not found
}

// Helper: physical location of a node. Internal nodes no longer carry copies
// of the sink vector (see AbsTreeGen3D), so prefer assigned coordinates and
// fall back to the first sink for leaves.
static bool nodeLocation(const Node *node, int &x, int &y) {
  if (node->x != -1 && node->y != -1) {
    x = node->x;
    y = node->y;
    return true;
  }
  if (!node->sinks.empty()) {
    x = node->sinks.front().x;
    y = node->sinks.front().y;
    return true;
  }
  return false;
}

// Function to calculate the Manhattan distance between two nodes by their IDs
int calculateManhattanDistance(Node *root, int id1, int id2) {
  Node *node1 = findNodeById(root, id1);
  Node *node2 = findNodeById(root, id2);
  if (node1 == nullptr || node2 == nullptr) {
    cout << "One of the nodes could not be found." << endl;
    return -1;
  }

  int x1, y1, x2, y2;
  if (!nodeLocation(node1, x1, y1) || !nodeLocation(node2, x2, y2)) {
    cout << "One of the nodes has no known location." << endl;
    return -1;
  }
  return abs(x2 - x1) + abs(y2 - y1); // Manhattan distance
}
// Function to assign physical locations from the sink objects to their leaf
// nodes
void assignPhysicalLocations(Node *node) {
  if (!node) {
    return;
  }

  if (node->leftChild == nullptr && node->rightChild == nullptr) {
    if (!node->sinks.empty()) {
      // Assign the location of the first sink to the leaf node
      node->x = node->sinks.front().x;
      node->y = node->sinks.front().y;
      node->z = node->sinks.front().z;
      node->node_type = "Leaf";
    }
  }

  // Recursively assign physical locations to child nodes
  assignPhysicalLocations(node->leftChild);
  assignPhysicalLocations(node->rightChild);
}

// Phase 2: assignPhysicalCharacteristics() was removed. It was never
// called (main had it commented out as WIP), and it read the wrong field
// (Sink::capacitance, which the parser never fills) - wiring it in would
// have zeroed leaf capacitances. Its job is done by
// assignPhysicalLocations + depthFirstCapacitance + depthFirstDelay.

// Helper function to check if a node has a physical location
bool hasPhysicalLocation(const Node *node) {
  return node != nullptr && !(node->x == -1 && node->y == -1 && node->z == -1);
}

// Collect every node of the tree (pre-order). Used for Phase 3
// MIV/TSV segment counting and power accounting.
void collectAllNodes(Node *node, std::vector<Node *> &nodes) {
  if (!node)
    return;
  nodes.push_back(node);
  collectAllNodes(node->leftChild, nodes);
  collectAllNodes(node->rightChild, nodes);
}

// Collect every leaf node of the tree (left-to-right order).
void collectLeafNodes(Node *node, std::vector<Node *> &leaves) {
  if (!node)
    return;
  if (!node->leftChild && !node->rightChild) {
    leaves.push_back(node);
    return;
  }
  collectLeafNodes(node->leftChild, leaves);
  collectLeafNodes(node->rightChild, leaves);
}

// Cross-tier accumulated delay carried into this subtree by MIV leaves.
//
// An MIV sink is the root of a subtree synthesized on a lower tier; its
// `delay` field is that subtree's (representative) Elmore delay, i.e. the
// delay already incurred between the MIV connection point and the sinks
// below it. When the MIV sink becomes a leaf on the next tier, that delay
// must be added on top of the upper tier's own delay so that
// depthFirstDelay / ZeroSkewMerge see global (all-tier) arrival times.
//
// Convention: for a leaf, the maximum `delay` over its MIV sinks (0 if it
// holds none - ordinary sinks carry no accumulated delay). For an internal
// node, the maximum over its subtree, i.e. the representative accumulated
// delay ZeroSkewMerge should attribute to that whole subtree. Delays on
// non-MIV sinks are ignored so parsed input (delay == 0) is unaffected.
double inheritedDelayBelow(Node *node) {
  if (!node)
    return 0.0;
  if (!node->leftChild && !node->rightChild) {
    double inherited = 0.0;
    for (const auto &sink : node->sinks) {
      if (sink.sink_type == "MIV")
        inherited = max(inherited, sink.delay);
    }
    return inherited;
  }
  return max(inheritedDelayBelow(node->leftChild),
             inheritedDelayBelow(node->rightChild));
}

// One real sink's accumulated clock-to-sink delay, used by the global
// (all-tier) skew verification in main().
struct SinkDelayRecord {
  int x, y, z;     // sink location (z = origin tier)
  double delay;    // accumulated delay in ps, summed across every tier
                   // segment on the path from the sink up through its
                   // chain of MIV representatives
};

struct SkewSummary {
  int sinkCount;
  double minDelay;
  double maxDelay;
  double skew; // maxDelay - minDelay (0 for fewer than 2 sinks)
};

// Summarize a set of global sink delays. Empty input yields all zeros so
// callers never have to special-case "no sinks recorded".
SkewSummary summarizeGlobalDelays(const std::vector<SinkDelayRecord> &records) {
  SkewSummary summary{0, 0.0, 0.0, 0.0};
  if (records.empty())
    return summary;
  summary.sinkCount = (int)records.size();
  summary.minDelay = records[0].delay;
  summary.maxDelay = records[0].delay;
  for (const auto &record : records) {
    summary.minDelay = min(summary.minDelay, record.delay);
    summary.maxDelay = max(summary.maxDelay, record.delay);
  }
  summary.skew = summary.maxDelay - summary.minDelay;
  return summary;
}


// =====================================================================
// Phase 2: segment electrical model
//
// Every tree edge parent->child is a wire segment whose resistance and
// capacitance are assigned by assignChildSegment() once both endpoints
// have physical locations:
//   R_seg = wireR * ManhattanLength (+ via resistance, see below)
//   C_seg = wireC * ManhattanLength (+ TSV capacitance on z-crossings)
// Vertical connections: an edge into an MIV leaf (sink_type == "MIV")
// adds mivUnits.resistance in series (its capacitance is already the
// leaf's sink load, mivUnits.capacitance, counted in loadCap); any other
// edge whose endpoints are on different tiers adds tsvUnits R and C.
// (Internal merging points inherit a child's z, so z-crossing detection
// on internal edges is approximate - documented limitation.)
//
// loadCap(node) == Node::capacitance after depthFirstCapacitance():
// sink input caps + buffer input caps in the subtree + segment caps of
// edges *below* node (the segment into node is excluded; parents add it).
// =====================================================================

void assignChildSegment(Node *parent, Node *child) {
  if (!child)
    return;
  child->segmentResistance = 0.0;
  child->segmentCapacitance = 0.0;
  child->hasMivSegment = false;
  child->hasTsvSegment = false;
  if (!parent || !hasPhysicalLocation(parent) ||
      !hasPhysicalLocation(child))
    return;
  double length = abs(parent->x - child->x) + abs(parent->y - child->y);
  child->segmentResistance = wireUnits.resistance * length;
  child->segmentCapacitance = wireUnits.capacitance * length;
  if (!child->leftChild && !child->rightChild) {
    bool hasMiv = false;
    for (const auto &sink : child->sinks)
      if (sink.sink_type == "MIV")
        hasMiv = true;
    if (hasMiv) {
      child->segmentResistance += mivUnits.resistance;
      child->hasMivSegment = true;
      return;
    }
  }
  if (parent->z >= 0 && child->z >= 0 && parent->z != child->z) {
    child->segmentResistance += tsvUnits.resistance;
    child->segmentCapacitance += tsvUnits.capacitance;
    child->hasTsvSegment = true;
  }
}

// Sized buffer input capacitance / output resistance at a node
// (size 1 == the input bufferUnits operating point; Rout scales 1/size,
// Cin scales with size, intrinsic delay is size-independent here).
double bufferInputCapacitance(const Node *node) {
  if (!node || !node->isBuffered)
    return 0.0;
  double size = node->bufferSize > 0 ? node->bufferSize : 1.0;
  return bufferUnits.inputCapacitance * size;
}
double bufferOutputResistance(const Node *node) {
  if (!node || !node->isBuffered)
    return 0.0;
  double size = node->bufferSize > 0 ? node->bufferSize : 1.0;
  return bufferUnits.outputResistance / size;
}

// Unit note (Phase 2): node resistances are in ohms and capacitances in
// fF, so R*C products are in femtoseconds (1 ohm * 1 fF = 1e-15 s =
// 1 fs). Delays elsewhere in the program are documented in ps, so every
// R*C Elmore term is multiplied by kOhmFfToPs to express it in ps. (The
// pre-Phase-2 model silently treated ohm*fF as ps.)
const double kOhmFfToPs = 0.001;

// Delay contribution of a buffer located AT `node` itself: intrinsic
// delay + equalization trim (Node::bufferDelay, set by the sizing logic
// in dme.hpp) + Rout driving the load below the buffer. Requires
// node->capacitance (loadCap) to be current.
double bufferDelayAt(Node *node) {
  if (!node || !node->isBuffered)
    return 0.0;
  double below = max(0.0, node->capacitance - bufferInputCapacitance(node));
  return bufferUnits.intrinsicDelay + node->bufferDelay +
         bufferOutputResistance(node) * below * kOhmFfToPs;
}

// Elmore term of the wire segment from parent into `node`:
// R_seg * (C_seg/2 + loadCap(node)). Requires loadCap current.
double wireSegmentDelay(Node *node) {
  if (!node)
    return 0.0;
  return node->segmentResistance *
         (node->segmentCapacitance / 2.0 + node->capacitance) *
         kOhmFfToPs;
}

// Bottom-up subtree delay: Node::subtreeDelay = Elmore delay from this
// node (after its own buffer, if any) to the sinks below it, taking the
// max over leaves. Leaves contribute their inherited cross-tier delay
// (Phase 1). Requires segments assigned and loadCaps current; callers
// refresh via depthFirstCapacitance + computeSubtreeDelay after merges.
double computeSubtreeDelay(Node *node) {
  if (!node)
    return 0.0;
  if (!node->leftChild && !node->rightChild) {
    node->subtreeDelay = bufferDelayAt(node) + inheritedDelayBelow(node);
    return node->subtreeDelay;
  }
  double best = 0.0;
  if (node->leftChild) {
    double cand =
        wireSegmentDelay(node->leftChild) +
        computeSubtreeDelay(node->leftChild);
    best = max(best, cand);
  }
  if (node->rightChild) {
    double cand =
        wireSegmentDelay(node->rightChild) +
        computeSubtreeDelay(node->rightChild);
    best = max(best, cand);
  }
  node->subtreeDelay = bufferDelayAt(node) + best;
  return node->subtreeDelay;
}

// Phase 3: dynamic-power estimation for a synthesized subtree.
// Clock nets toggle every cycle (activity factor 1), so dynamic power
// is P = C_switched * V^2 * f, where C_switched is the total load
// capacitance driven by the subtree root (loadCap: sink caps + buffer
// input caps + segment wire caps, from depthFirstCapacitance - callers
// must refresh it first). Leakage/static power is not estimated: the
// input format has no leakage parameters, and inventing one would be
// false precision; buffer count is reported instead.
struct PowerSummary {
  double totalCapacitanceFf; // switched capacitance (fF)
  double dynamicPowerW;      // watts at clockVoltage/clockFrequencyHz
  int bufferCount;           // buffered nodes in the subtree
  double wireLengthUm;       // sum of placed segment lengths (um)
};

PowerSummary computeSubtreePower(Node *root) {
  PowerSummary summary;
  summary.totalCapacitanceFf = 0.0;
  summary.dynamicPowerW = 0.0;
  summary.bufferCount = 0;
  summary.wireLengthUm = 0.0;
  if (!root)
    return summary;
  summary.totalCapacitanceFf = root->capacitance;
  summary.dynamicPowerW = root->capacitance * 1e-15 * clockVoltage *
                          clockVoltage * clockFrequencyHz;
  std::vector<Node *> all;
  collectAllNodes(root, all);
  for (size_t i = 0; i < all.size(); ++i) {
    if (all[i]->isBuffered)
      summary.bufferCount++;
    Node *n = all[i];
    if ((n->leftChild && hasPhysicalLocation(n) &&
         hasPhysicalLocation(n->leftChild)))
      summary.wireLengthUm += abs(n->x - n->leftChild->x) +
                              abs(n->y - n->leftChild->y);
    if ((n->rightChild && hasPhysicalLocation(n) &&
         hasPhysicalLocation(n->rightChild)))
      summary.wireLengthUm += abs(n->x - n->rightChild->x) +
                              abs(n->y - n->rightChild->y);
  }
  return summary;
}

double depthFirstCapacitance(Node *node) {
  if (!node)
    return 0.0; // Base case

  double nodeCapacitance = 0.0;
  // Downstream load below this node: children's loadCaps plus the wire
  // capacitance of each child segment.
  if (node->leftChild)
    nodeCapacitance += depthFirstCapacitance(node->leftChild) +
                       node->leftChild->segmentCapacitance;
  if (node->rightChild)
    nodeCapacitance += depthFirstCapacitance(node->rightChild) +
                       node->rightChild->segmentCapacitance;

  // Leaf sinks contribute their input capacitances.
  if (!node->leftChild && !node->rightChild) {
    for (const auto &sink : node->sinks)
      nodeCapacitance += sink.inputCapacitance;
  }
  // A buffer at this node presents its (sized) input capacitance upstream.
  nodeCapacitance += bufferInputCapacitance(node);
  node->capacitance = nodeCapacitance; // loadCap(node)
  return nodeCapacitance;
}

// Phase 2: standard path-sum Elmore delay, top-down from the subtree
// root. delay(node) = delay(parent) + wireSegmentDelay(node) +
// bufferDelayAt(node), accumulated along the path; the value stored in
// elmoreDelay additionally includes the cross-tier delay inherited from
// MIV leaves at/below the node (inheritedDelayBelow, max) so that
// main's per-tier segment bookkeeping (elmoreDelay - inherited at a
// leaf) telescopes across tiers exactly as in Phase 1. Requires segment
// electricals (assignChildSegment) and loadCaps (depthFirstCapacitance)
// to be current. The old signature's accumulatedResistance parameter is
// gone: segment resistances now live on the child nodes themselves.
void depthFirstDelay(Node *node, double accumulatedDelay = 0.0) {
  if (!node)
    return; // Base case: node is null

  double pathDelay = accumulatedDelay + wireSegmentDelay(node) +
                     bufferDelayAt(node);
  node->elmoreDelay = pathDelay + inheritedDelayBelow(node);

  if (node->leftChild)
    depthFirstDelay(node->leftChild, pathDelay);
  if (node->rightChild)
    depthFirstDelay(node->rightChild, pathDelay);
}

// Delay for a whole tree rooted at the clock source: the source output
// resistance is the root segment resistance, then path-sum Elmore.
void hierarchicalDelay(Node *node) {
  if (!node)
    return;
  depthFirstCapacitance(node);
  node->segmentResistance = clockSource.outputResistance;
  node->segmentCapacitance = 0.0;
  depthFirstDelay(node);
}

double getNodeCapacitance(Node *node, int id) {
  if (node == nullptr) {
    return -1.0;
  }
  if (node->id == id) {
    return node->capacitance;
  }
  double leftSearch = getNodeCapacitance(node->leftChild, id);
  if (leftSearch >= 0) {
    return leftSearch;
  }
  return getNodeCapacitance(node->rightChild, id);
}

double getNodeDelay(Node *node, int id) {
  if (node == nullptr) {
    return -1.0;
  }
  if (node->id == id) {
    return node->elmoreDelay;
  }
  double leftSearch = getNodeDelay(node->leftChild, id);
  if (leftSearch >= 0) {
    return leftSearch;
  }
  return getNodeDelay(node->rightChild, id);
}

double distance(const Point &a, const Point &b) {
  return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

// Core Logic

// Function to perform Z-cut
void Zcut(const vector<Sink> &S, const ClockSource &Zs, vector<Sink> &St,
          vector<Sink> &Sb) {
  cout << endl;
  cout << "Z-cut!" << endl;
  int Zmin = getMinZ(S); // Set your Zmin value
  int Zmax = getMaxZ(S); // Set your Zmax value
  //  If Zs is less than or equal to Zmin
  if (Zs.z <= Zmin) {
    cout << "Zs is less than or equal to Zmin" << endl;
    // if (!S.empty()) {
    for (const auto &sink : S) {
      if (sink.z == Zmin) {
        Sb.push_back(sink);
      } else {
        St.push_back(sink);
      }
    }
    //}
  }
  // If Zs is greater than or equal to Zmax
  else if (Zs.z >= Zmax) {
    cout << "If Zs is greater than or equal to Zmax" << endl;
    for (const auto &sink : S) {
      if (sink.z == Zmax) {
        St.push_back(sink);
      } else {
        Sb.push_back(sink);
      }
    }
    //}
  }
  // If Zs is between Zmin and Zmax
  else {
    cout << "If Zs is between Zmin and Zmax" << endl;
    for (const auto &sink : S) {
      if (sink.z >= Zs.z) {
        St.push_back(sink); // S top
      } else {
        Sb.push_back(sink); // S bottom
      }
    }
  }
  zCutCount++;
}

// Abstract Tree Generation
Node *AbsTreeGen3D(const vector<Sink> &S, int B) {
  // FIX: guard against empty input (previously crashed in getMinX).
  if (S.empty())
    return nullptr;
  // fixes edge case, where points are too close together to partition
  vector<Sink> adjustedSinks = adjustNearlyIdenticalCoords(S);
  int B1 = 0;
  int B2 = 0;
  // int deltaX = getMaxX(S) - getMinX(S);
  // int deltaY = getMaxY(S) - getMinY(S);
  // int deltaZ = getMaxZ(S) - getMinZ(S);
  // fixes edge case, where points are too close together to partition
  int deltaX = getMaxX(adjustedSinks) - getMinX(adjustedSinks);
  int deltaY = getMaxY(adjustedSinks) - getMinY(adjustedSinks);
  int deltaZ = getMaxZ(adjustedSinks) - getMinZ(adjustedSinks);
  vector<Sink> St, Sb;
  ClockSource Zs = clockSource;
  if (adjustedSinks.size() == 1) {
    // Base case: if die span = 1, 2d tree
    // FIX: return the adjusted sinks (old code returned unadjusted S).
    return new Node(adjustedSinks, "Gray", 0.0, 0.0, false,
                    nodeID++); // Assign a unique id to the node

    //} else if (deltaZ > 1 && B==1) {
  } else if (deltaX == 0 && deltaY == 0 && deltaZ >= 1) {
    // New condition for the edge case where all x and y are the same, but z
    // differs
    cout << "Special case: All x and y coordinates are the same. Performing "
            "Z-cut based on z coordinates."
         << endl;
    Zcut(adjustedSinks, Zs, St, Sb);
  } else if (deltaZ >= 1 && B == 1) {
    Zcut(adjustedSinks, Zs, St, Sb);
    //  Display St and Sb
    cout << "St (Top most die group):" << endl;
    for (const auto &sink : St) {
      cout << "(" << sink.x << "," << sink.y << "," << sink.z
           << ")(x,y,z), Input Capacitance - " << sink.inputCapacitance << " fF"
           << endl;
    }
    cout << "Sb (Bottom most die group):" << endl;
    for (const auto &sink : Sb) {
      cout << "(" << sink.x << "," << sink.y << "," << sink.z
           << ")(x,y,z), Input Capacitance - " << sink.inputCapacitance << " fF"
           << endl;
    }
    B1 = B2 = 1;

  } else {
    int medianX = calculateMedianX(adjustedSinks);
    int medianY = calculateMedianY(adjustedSinks);
    for (const auto &sink : adjustedSinks) {
      if (deltaX > deltaY) {
        if (sink.x < medianX) {
          St.push_back(sink); // top subset
        } else {
          Sb.push_back(sink); // bottom subset
        }
      } else {
        if (sink.y < medianY) {
          St.push_back(sink); // top subset
        } else {
          Sb.push_back(sink); // bottom subset
        }
      }
    }
    B1 = B / 2;
    B2 = B - B1;
  }
  // FIX: safety net against degenerate partitions. The median/Z-cut splits
  // above can produce an empty side (e.g. all x >= medianX when many sinks
  // share the median value), which previously caused infinite recursion or
  // an uncaught runtime_error from getMinX on an empty vector. Force an even
  // split so recursion always terminates.
  if (adjustedSinks.size() > 1 && (St.empty() || Sb.empty())) {
    cout << "Warning: degenerate partition detected; forcing even split."
         << endl;
    size_t mid = adjustedSinks.size() / 2;
    St.assign(adjustedSinks.begin(), adjustedSinks.begin() + mid);
    Sb.assign(adjustedSinks.begin() + mid, adjustedSinks.end());
  }

  // FIX: internal nodes no longer store a copy of the full sink vector S.
  // Previously every node on a sink's root-to-leaf path held that sink, so
  // extractSinks/collectSinks/treeToSinkVector returned each sink once per
  // tree level, skewing DBSCAN cluster sizes and duplicating subtrees.
  Node *root = new Node({}, "Gray", 0.0, 0.0, false,
                        nodeID++); // Assign a unique id to the node

  root->leftChild = AbsTreeGen3D(St, B1);
  root->rightChild = AbsTreeGen3D(Sb, B2);
  return root;
}

// Function to delete the tree nodes recursively
void deleteTree(Node *node) {
  if (node) {
    deleteTree(node->leftChild);
    deleteTree(node->rightChild);
    delete node;
  }
}

void printTree(Node *node, int level = 0) {
  if (!node) {
    return; // Base case: if the node is null, return.
  }
  string indent = string(level * 8, ' '); // Adjust indentation for each level.
  // Print the left branch (child) first.
  if (node->leftChild) {
    printTree(node->leftChild, level + 1);
  }
  // Print the current node along with its color, memory address, capacitance,
  // and Elmore delay.
  cout << indent << node->node_type << " Node ID: " << node->id
       << " Cluster ID: " << node->cluster_id << " at position: (" << node->x
       << ", " << node->y << ", " << node->z << ") -  Depth " << level
       << " - Color: " << node->color
       << " - Total Capacitance: " << node->capacitance << " fF"
       << " - Elmore Delay: " << node->elmoreDelay
       << " ps" << (node->isBuffered ? " (buffered)" : "")
       << endl; // FIX: was labeled fs; structures.hpp documents ps

  // If the node is a leaf, also print its sinks.
  if (!node->leftChild && !node->rightChild) {
    for (const auto &sink : node->sinks) {
      cout << indent << "    Sink: (" << sink.x << ", " << sink.y << ", "
           << sink.z << "), Input Capacitance: " << sink.inputCapacitance
           << " fF, Color: " << sink.color << endl;
    }
  }
  cout << endl;
  if (node->rightChild) {
    printTree(node->rightChild, level + 1);
  }
}

void printLeaves(const Node *node) {
  if (node == nullptr) {
    return;
  }
  if (node->leftChild == nullptr && node->rightChild == nullptr) {
    for (const auto &sink : node->sinks) {
      cout << "Color: " << sink.color
           << " - Sink: ("
              "Leaf Nodes(Sinks):  ("
           << sink.x << ", " << sink.y << ", " << sink.z << ")" << endl;
    }
  } else {
    printLeaves(node->leftChild);
    printLeaves(node->rightChild);
  }
}

void colorTree(Node *node, const vector<string> &dieColors,
               const ClockSource &source, int depth = 0) {
  if (node == nullptr) {
    return;
  }
  // Determine the color of the source based on its z-coordinate
  string sourceColor = dieColors[source.z % dieColors.size()];

  if (depth == 0) { // If the node is the root
    node->color = sourceColor;
  } else {
    int Zmin = getMinZ(node->sinks);
    int Zmax = getMaxZ(node->sinks);
    if (Zmin > source.z) {
      // If Zmin is greater than the z-coordinate of the source, set to the
      // color of Zmin
      node->color = dieColors[Zmin % dieColors.size()];
    } else if (Zmax < source.z) {
      // If Zmax is less than the z-coordinate of the source, set to the color
      // of Zmax
      node->color = dieColors[Zmax % dieColors.size()];
    } else {
      // Otherwise, set to the color of the source
      node->color = sourceColor;
    }
  }
  // Assign colors to the sinks within this node
  for (auto &sink : node->sinks) {
    sink.color = node->color;
  }
  colorTree(node->leftChild, dieColors, source, depth + 1);
  colorTree(node->rightChild, dieColors, source, depth + 1);
}

// Function to search for a node by its children's coordinates with verbose
// output
Node *findNodeByChildren(Node *root, int childX, int childY) {
  if (root == nullptr) {
    cout << "Reached a null node. Returning nullptr." << endl;
    return nullptr;
  }

  cout << "Visiting Node ID: " << root->id << " with coordinates (" << root->x
       << ", " << root->y << ", " << root->z << ")" << endl;

  // Check left child
  if (root->leftChild != nullptr) {
    cout << "Checking left child of Node ID: " << root->id << endl;
    if (root->leftChild->x == childX && root->leftChild->y == childY) {
      cout << "Match found in left child of Node ID: " << root->id << endl;
      return root;
    }
  } else {
    cout << "No left child for Node ID: " << root->id << endl;
  }

  // Check right child
  if (root->rightChild != nullptr) {
    cout << "Checking right child of Node ID: " << root->id << endl;
    if (root->rightChild->x == childX && root->rightChild->y == childY) {
      cout << "Match found in right child of Node ID: " << root->id << endl;
      return root;
    }
  } else {
    cout << "No right child for Node ID: " << root->id << endl;
  }

  // Recursively search in the left subtree
  cout << "Recursively searching left subtree of Node ID: " << root->id << endl;
  Node *foundNode = findNodeByChildren(root->leftChild, childX, childY);
  if (foundNode != nullptr) {
    return foundNode;
  }

  // Recursively search in the right subtree
  cout << "Recursively searching right subtree of Node ID: " << root->id
       << endl;
  return findNodeByChildren(root->rightChild, childX, childY);
}
// Function to find the minimum spanning tree using Prim's algorithm
int calculateWirelength(const vector<Sink> &sinks) {
  int n = sinks.size();
  if (n == 0)
    return 0;

  vector<bool> inMST(n, false);
  vector<int> minDist(n, numeric_limits<int>::max());
  minDist[0] = 0; // Start from the first sink

  int totalWirelength = 0;

  for (int i = 0; i < n; ++i) {
    // Find the sink with the minimum distance that is not yet included in MST
    int minDistance = numeric_limits<int>::max();
    int u = -1;
    for (int j = 0; j < n; ++j) {
      if (!inMST[j] && minDist[j] < minDistance) {
        minDistance = minDist[j];
        u = j;
      }
    }

    // Add the selected sink to MST
    inMST[u] = true;
    totalWirelength += minDistance;

    // Update the distances for adjacent sinks
    for (int v = 0; v < n; ++v) {
      if (!inMST[v]) {
        int dist = manhattanDistance(sinks[u], sinks[v]);
        if (dist < minDist[v]) {
          minDist[v] = dist;
        }
      }
    }
  }
  return totalWirelength;
}
int calculateZeroSkewTreeWirelength(Node *root) {
  if (!root)
    return 0;

  int wirelength = 0;
  if (root->leftChild) {
    wirelength +=
        abs(root->x - root->leftChild->x) + abs(root->y - root->leftChild->y);
    wirelength += calculateZeroSkewTreeWirelength(root->leftChild);
  }
  if (root->rightChild) {
    wirelength +=
        abs(root->x - root->rightChild->x) + abs(root->y - root->rightChild->y);
    wirelength += calculateZeroSkewTreeWirelength(root->rightChild);
  }
  return wirelength;
}

void collectNodesByClusterId(Node *node,
                             std::map<int, std::vector<Node *>> &clusters) {
  if (!node)
    return;

  // Add the node to the corresponding cluster
  clusters[node->cluster_id].push_back(node);

  // Recursively collect nodes from the left and right children
  collectNodesByClusterId(node->leftChild, clusters);
  collectNodesByClusterId(node->rightChild, clusters);
}

void printNodesByClusterId(Node *root) {
  std::map<int, std::vector<Node *>> clusters;
  collectNodesByClusterId(root, clusters);

  for (const auto &cluster : clusters) {
    int clusterId = cluster.first;
    const auto &nodes = cluster.second;

    std::cout << "Cluster ID: " << clusterId << std::endl;
    for (const auto &node : nodes) {
      std::cout << "Node ID: " << node->id << ", Position: (" << node->x << ", "
                << node->y << ", " << node->z << ")" << std::endl;
    }
    std::cout << std::endl;
  }
}

void collectNodesByClusterId(
    Node *node, std::unordered_map<int, std::vector<Node *>> &clusters) {
  if (!node)
    return;
  clusters[node->cluster_id].push_back(node);
  collectNodesByClusterId(node->leftChild, clusters);
  collectNodesByClusterId(node->rightChild, clusters);
}

// Modified function to calculate and store cluster midpoints
std::unordered_map<int, std::pair<double, double>>
calculateClusterMidpoints(Node *root) {
  std::unordered_map<int, std::vector<Node *>> clusters;
  collectNodesByClusterId(root, clusters);

  std::unordered_map<int, std::pair<double, double>> clusterMidpoints;

  for (const auto &cluster : clusters) {
    int clusterId = cluster.first;
    const auto &nodes = cluster.second;

    double sumX = 0.0;
    double sumY = 0.0;
    int count = 0;

    for (const auto &node : nodes) {
      if (node->leftChild == nullptr &&
          node->rightChild == nullptr) { // Only consider leaf nodes (sinks)
        sumX += node->x;
        sumY += node->y;
        count++;
      }
    }

    if (count > 0) {
      double midpointX = sumX / count;
      double midpointY = sumY / count;
      std::cout << "Cluster ID: " << clusterId << ", Midpoint: ("
                << ceil(midpointX) << ", " << floor(midpointY) << ")"
                << std::endl;
      // Store the midpoint in the map
      clusterMidpoints[clusterId] = {ceil(midpointX), floor(midpointY)};
    }
  }

  return clusterMidpoints; // Return the map of midpoints
}
Node *createClusterSubtree(const std::vector<Node *> &clusterNodes) {
  if (clusterNodes.empty()) {
    return nullptr;
  }

  // Create a new root node for this cluster
  Node *clusterRoot = new Node({}, "ClusterRoot", 0.0, 0.0, false, nodeID++);
  clusterRoot->cluster_id = clusterNodes[0]->cluster_id;
  // FIX: marker so deleteClusterWrapper() can tell wrappers apart from the
  // original tree nodes they wrap ("ClusterRoot" was only the color before).
  clusterRoot->node_type = "ClusterWrapper";

  // Calculate the average position for the cluster root
  double sumX = 0, sumY = 0;
  for (const auto &node : clusterNodes) {
    sumX += node->x;
    sumY += node->y;
  }
  clusterRoot->x = sumX / clusterNodes.size();
  clusterRoot->y = sumY / clusterNodes.size();
  clusterRoot->z =
      clusterNodes[0]
          ->z; // Assuming all nodes in a cluster are on the same tier
  // If there's only one node, make it the root
  if (clusterNodes.size() == 1) {
    delete clusterRoot; // FIX: was leaked on this path
    return clusterNodes[0];
  }

  // Recursively build the subtree
  std::vector<Node *> leftNodes, rightNodes;
  for (size_t i = 0; i < clusterNodes.size(); ++i) {
    if (i < clusterNodes.size() / 2) {
      leftNodes.push_back(clusterNodes[i]);
    } else {
      rightNodes.push_back(clusterNodes[i]);
    }
  }

  clusterRoot->leftChild = createClusterSubtree(leftNodes);
  clusterRoot->rightChild = createClusterSubtree(rightNodes);

  return clusterRoot;
}

// FIX: free the wrapper nodes allocated by createClusterSubtree WITHOUT
// touching the original tree nodes they point at (those are owned by the
// abstract tree and freed by deleteTree(root)).
void deleteClusterWrapper(Node *node) {
  if (!node)
    return;
  if (node->node_type == "ClusterWrapper") {
    deleteClusterWrapper(node->leftChild);
    deleteClusterWrapper(node->rightChild);
    delete node;
  }
}

std::vector<Node *> createClusterSubtrees(Node *root) {
  std::map<int, std::vector<Node *>> clusters;
  collectNodesByClusterId(root, clusters);

  std::vector<Node *> clusterRoots;
  for (const auto &cluster : clusters) {
    if (cluster.first == -1) {
      // Noise group (-1): leaf sinks marked noise must still be
      // synthesized (sink conservation) as their own subtree/MIV, like
      // the demoted cluster-0 group. Only leaves are passed on -
      // internal scaffold nodes also carry cluster_id -1 but hold no
      // sinks. (Previously this group was skipped entirely, silently
      // dropping noise sinks; unreachable with the old minPts=1.)
      std::vector<Node *> leaves;
      for (Node *n : cluster.second)
        if (!n->leftChild && !n->rightChild)
          leaves.push_back(n);
      if (!leaves.empty())
        clusterRoots.push_back(createClusterSubtree(leaves));
      continue;
    }
    Node *clusterRoot = createClusterSubtree(cluster.second);
    clusterRoots.push_back(clusterRoot);
  }

  return clusterRoots;
}

// Phase 3: one cluster's sinks, for topology-bound enforcement in main.
// Each group becomes one synthesized subtree and hence one MIV inserted
// into the next tier, so the number of groups per tier IS the MIV count.
struct SinkGroup {
  int clusterId;
  std::vector<Sink> sinks;
  SinkGroup() : clusterId(-1) {}
  SinkGroup(int id, const std::vector<Sink> &s)
      : clusterId(id), sinks(s) {}
};

// Phase 3 (3D-MMM topology bound): merge closest cluster groups until
// their count is within `limit` (MIVs per tier). limit <= 0 means
// unlimited (no-op). Merging only unions sink lists - sink conservation
// is preserved; the surviving group keeps the first group's cluster id.
void enforceMivLimit(std::vector<SinkGroup> &groups, int limit) {
  if (limit <= 0)
    return;
  auto centroid = [](const SinkGroup &g, double &cx, double &cy) {
    cx = cy = 0.0;
    if (g.sinks.empty())
      return;
    for (const auto &s : g.sinks) {
      cx += s.x;
      cy += s.y;
    }
    cx /= (double)g.sinks.size();
    cy /= (double)g.sinks.size();
  };
  while (groups.size() > 1 && (int)groups.size() > limit) {
    double bestDist = numeric_limits<double>::max();
    size_t bestI = 0, bestJ = 1;
    for (size_t i = 0; i < groups.size(); ++i) {
      double xi, yi;
      centroid(groups[i], xi, yi);
      for (size_t j = i + 1; j < groups.size(); ++j) {
        double xj, yj;
        centroid(groups[j], xj, yj);
        double d = abs(xi - xj) + abs(yi - yj);
        if (d < bestDist) {
          bestDist = d;
          bestI = i;
          bestJ = j;
        }
      }
    }
    cout << "MIV bound: merging clusters " << groups[bestI].clusterId
         << " and " << groups[bestJ].clusterId << " (" << groups.size()
         << " -> " << groups.size() - 1 << " MIVs this tier)" << endl;
    groups[bestI].sinks.insert(groups[bestI].sinks.end(),
                               groups[bestJ].sinks.begin(),
                               groups[bestJ].sinks.end());
    groups.erase(groups.begin() + bestJ);
  }
}

// Function to convert a vector of nodes to a vector of sinks
std::vector<Sink> convertNodesToSinks(const std::vector<Node *> &nodes) {
  std::vector<Sink> allSinks;

  for (const auto &node : nodes) {
    // Add all sinks from the current node to the allSinks vector
    allSinks.insert(allSinks.end(), node->sinks.begin(), node->sinks.end());
  }

  return allSinks;
}

void assignClusterIdToTree(Node *node, int clusterId) {
  if (!node)
    return; // Base case: if node is nullptr, return
  // Assign the cluster ID to the current node
  node->cluster_id = clusterId;
  // Recursively assign the cluster ID to the left and right subtrees
  assignClusterIdToTree(node->leftChild, clusterId);
  assignClusterIdToTree(node->rightChild, clusterId);
}
// Function to print a specific midpoint by cluster ID
void printMidpointById(
    const std::unordered_map<int, std::pair<double, double>> &midpoints,
    int clusterId) {
  try {
    const auto &midpoint = midpoints.at(clusterId);
    std::cout << "~Cluster ID: " << clusterId << ", Midpoint: ("
              << midpoint.first << ", " << midpoint.second << ")" << std::endl;
  } catch (const std::out_of_range &) {
    std::cout << "Cluster ID " << clusterId << " not found." << std::endl;
  }
}
// Global variable to store midpoints
std::unordered_map<int, std::pair<double, double>> clusterMidpoints;
Point getMidpointByClusterId(int clusterId) {
  auto it = clusterMidpoints.find(clusterId);
  if (it != clusterMidpoints.end()) {
    return Point{it->second.first, it->second.second};
  }
  // Return a default Point or throw an exception if the cluster ID is not found
  return Point{-1, -1};
}