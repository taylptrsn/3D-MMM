#pragma once
#include "structures.hpp"
#include "utilities.hpp"
#include "tree.hpp"
#include <vector>
#include <set>
#include <fstream>
#include <map>
#include <set>
using namespace std;

vector<Point> findPoints(double x1, double y1, double mDist) {
  return {
      {x1 + mDist, y1}, // Right
      {x1 - mDist, y1}, // Left
      {x1, y1 + mDist}, // Up
      {x1, y1 - mDist}  // Down
  };
}

double radius(const std::vector<Point> &sinks) {
  double max_dist = 0;
  for (size_t i = 0; i < sinks.size(); ++i) {
    for (size_t j = i + 1; j < sinks.size(); ++j) {
      max_dist = std::max(max_dist, distance(sinks[i], sinks[j]));
    }
  }
  return max_dist / 2;
}

Point center(const std::vector<Point> &sinks, double r) {
  if (sinks.empty()) {
    return {0, 0};
  }

  if (sinks.size() == 1) {
    return {sinks[0].x, sinks[0].y};
  }

  // For multiple sinks, find the actual midpoint between them
  int min_x = sinks[0].x, max_x = sinks[0].x;
  int min_y = sinks[0].y, max_y = sinks[0].y;

  for (const auto &sink : sinks) {
    min_x = std::min(min_x, (int)sink.x);
    max_x = std::max(max_x, (int)sink.x);
    min_y = std::min(min_y, (int)sink.y);
    max_y = std::max(max_y, (int)sink.y);
  }

  // Calculate the midpoint
  double midpoint_x = (min_x + max_x) / 2.0;
  double midpoint_y = (min_y + max_y) / 2.0;

  // Round to nearest integer since we're working with a grid
  return {round(midpoint_x), round(midpoint_y)};
}

void linear_planar_dme_sub(std::vector<Point> &S_prime, const Point &P_S_prime,
                           std::vector<Point> &tree_points) {
  if (S_prime.size() <= 1) // FIX: was == 1; an empty list fell through to radius()/center() -> UB
    return;
  // cout<<"DME SUB"<<endl;
  double r_prime = radius(S_prime);
  Point ms_v = center(S_prime, r_prime);
  ms_v = roundCoordinates(ms_v);
  // Add node v at ms_v to the tree
  tree_points.push_back(ms_v);
  // Divide S' into S1' and S2'
  std::vector<Point> S1_prime, S2_prime;

  bool identicalPoints = true; // Flag to detect identical points condition
  // Detect if all points are identical
  Point firstSink = S_prime.front();
  for (const auto &sink : S_prime) {
    if (sink.x != firstSink.x || sink.y != firstSink.y) {
      identicalPoints = false;
      break;
    }
  }

  if (identicalPoints) {
    // Handle identical points by creating two arbitrary groups
    // Arbitrarily choose the half for the partitioning
    S1_prime.assign(S_prime.begin(), S_prime.begin() + S_prime.size() / 2);
    S2_prime.assign(S_prime.begin() + S_prime.size() / 2, S_prime.end());
  } else {
    for (auto &sink : S_prime) {
      if (sink.x <= ms_v.x) {
        S1_prime.push_back(sink);
      } else if (sink.x > ms_v.x) {
        S2_prime.push_back(sink);
      }
    }

    // Attempt split by y-coordinate if x-coordinate doesn't work
    if (S1_prime.empty() || S2_prime.empty()) {
      S1_prime.clear();
      S2_prime.clear();
      for (auto &sink : S_prime) {
        if (sink.y <= ms_v.y) {
          S1_prime.push_back(sink);
        } else if (sink.y > ms_v.y) {
          S2_prime.push_back(sink);
        }
      }
    }
  }
  if (S1_prime.empty() || S2_prime.empty()) {
    S1_prime.clear();
    S2_prime.clear();
    // First try diagonal-based partitioning
    double diagonal_threshold = ms_v.x + ms_v.y;
    for (const auto &sink : S_prime) {
      if (sink.x + sink.y <= diagonal_threshold) {
        S1_prime.push_back(sink);
      } else {
        S2_prime.push_back(sink);
      }
    }
    // If diagonal partitioning fails, use quadrant-based approach
    if (S1_prime.empty() || S2_prime.empty()) {
      S1_prime.clear();
      S2_prime.clear();

      // Determine quadrants relative to merging point
      for (const auto &sink : S_prime) {
        if ((sink.x <= ms_v.x && sink.y <= ms_v.y) ||
            (sink.x > ms_v.x && sink.y > ms_v.y)) {
          S1_prime.push_back(sink);
        } else {
          S2_prime.push_back(sink);
        }
      }
      // Final fallback: force even split based on x+y coordinates
      if (S1_prime.empty() || S2_prime.empty()) {
        std::vector<Point> sorted_points = S_prime;
        std::sort(sorted_points.begin(), sorted_points.end(),
                  [](const Point &a, const Point &b) {
                    return (a.x + a.y) < (b.x + b.y);
                  });

        S1_prime.clear();
        S2_prime.clear();

        size_t mid = sorted_points.size() / 2;
        S1_prime.assign(sorted_points.begin(), sorted_points.begin() + mid);
        S2_prime.assign(sorted_points.begin() + mid, sorted_points.end());
      }
    }
  }
  print_points("DME Sinks S'", S_prime);
  print_points("DME Sinks S1'", S1_prime);
  print_points("DME Sinks S2'", S2_prime);
  cout << "DME Merging point: (" << ms_v.x << ", " << ms_v.y << ")" << endl;
  // Recursive calls
  linear_planar_dme_sub(S1_prime, ms_v, tree_points);
  linear_planar_dme_sub(S2_prime, ms_v, tree_points);
}

std::vector<Point> linear_planar_dme(std::vector<Point> &sinks,
                                     const Point &clk_location = {-1, -1}) {
  // FIX: empty candidate lists used to reach radius()/center() -> UB.
  if (sinks.empty()) {
    cerr << "linear_planar_dme: empty sink list." << endl;
    return {};
  }
  cout << "clock location dme: (" << clk_location.x << ", " << clk_location.y
       << ")" << endl;
  double r = radius(sinks);
  cout << " " << endl;
  // Build Manhattan Disks
  Point c_S = center(sinks, r);
  // Print the input sinks
  std::cout << "DME Input Sinks:" << std::endl;
  for (const auto &sink : sinks) {
    std::cout << "(" << sink.x << ", " << sink.y << ")" << std::endl;
  }
  cout << " " << endl;
  // Container for tree points
  std::vector<Point> tree_points;

  // Use clock location or center of sinks as starting point
  Point start_point =
      clk_location.x == -1 && clk_location.y == -1 ? c_S : clk_location;

  // tree_points.push_back(start_point);
  tree_points.push_back(roundCoordinates(start_point));
  // Recursive DME Sub
  linear_planar_dme_sub(sinks, c_S, tree_points);

  // Round all points in tree_points
  for (auto &point : tree_points) {
    point = roundCoordinates(point);
  }

  return tree_points;
}

// ===================== FIX: ZeroSkewMerge helpers =====================
// These helpers replace ~90% duplicated code that appeared three times
// inside ZeroSkewMerge(), and centralize the layout bounds checks that the
// original code applied inconsistently (lower-only, no upper bound).
bool pointInBounds(const Point &p) {
  return p.x >= 0 && p.y >= 0 && p.x <= layout.width && p.y <= layout.height;
}

// Fallback merging point used when no candidate survives filtering.
Point fallbackMergePoint(double x1, double y1, double x2, double y2) {
  double mx = min(max(round((x1 + x2) / 2.0), 0.0), (double)layout.width);
  double my = min(max(round((y1 + y2) / 2.0), 0.0), (double)layout.height);
  return Point(mx, my);
}

// Assign computed DME merging points to the parent/ancestor chain.
void placeMergePointsOnAncestors(Node *root, Node *node1, Node *node2,
                                 const std::vector<Point> &mergingPoints) {
  Node *parent = findLCA(root, node1->id, node2->id);
  if (parent == nullptr) {
    cerr << "placeMergePointsOnAncestors: LCA of " << node1->id << " and "
         << node2->id << " not found." << endl;
    return;
  }
  std::vector<Node *> ancestors;
  Node *current = parent;
  while (current != nullptr) {
    ancestors.push_back(current);
    if (current == root)
      break;
    current = findLCA(root, current->id, root->id);
  }
  for (size_t i = 0; i < min(mergingPoints.size(), ancestors.size()); ++i) {
    Point roundedPoint = roundCoordinates(mergingPoints[i]);
    Point freePoint = findNearestFreePoint(root, roundedPoint);
    ancestors[i]->x = freePoint.x;
    ancestors[i]->y = freePoint.y;
    ancestors[i]->z = node1->z;
    ancestors[i]->node_type = "Merging Point";
  }
}

// Phase 2 buffer sizing/placement. Inserts a buffer at the root of the
// early-arrival subtree (delays only that subtree - the old code buffered
// the common parent, delaying both sides equally) sized from a discrete
// library derived from the input buffer operating point: size s has
// Rout = Rout0/s, Cin = Cin0*s, intrinsic delay unchanged. Delay a size-s
// buffer inherently provides against downstream load Cdown is
// intrinsic + Rout(s)*Cdown; we pick the smallest size whose inherent
// delay does not exceed the required equalization delay and store the
// remainder as an exact trim (Node::bufferDelay). If even the largest
// size overshoots, buffering cannot equalize this merge - return false
// and let the caller fall back to wire extension. Returns true on insert.

// Smallest library size whose inherent delay does not exceed the
// required equalization delay, or -1 if even the largest overshoots.
double bufferSizeFor(double requiredDelay, double downstreamCap) {
  if (requiredDelay <= 0.0 || downstreamCap < 0.0 ||
      !std::isfinite(requiredDelay) || !std::isfinite(downstreamCap))
    return -1.0;
  static const double kSizes[] = {1, 2, 4, 8, 16, 32, 64};
  for (size_t i = 0; i < sizeof(kSizes) / sizeof(kSizes[0]); ++i) {
    double size = kSizes[i];
    double achievable = bufferUnits.intrinsicDelay +
                        (bufferUnits.outputResistance / size) * downstreamCap *
                            kOhmFfToPs; // ohm*fF -> ps
    if (achievable <= requiredDelay)
      return size;
  }
  return -1.0;
}

bool insertSizedBuffer(Node *earlyChild, double size, double requiredDelay,
                       double downstreamCap) {
  if (!earlyChild || size <= 0)
    return false;
  double achievable = bufferUnits.intrinsicDelay +
                      (bufferUnits.outputResistance / size) * downstreamCap *
                          kOhmFfToPs;
  earlyChild->isBuffered = true;
  earlyChild->bufferSize = size;
  earlyChild->bufferDelay = requiredDelay - achievable; // trim (ps)
  cout << "Buffer inserted on early subtree root " << earlyChild->id
       << ": size " << size << "x, inherent delay " << achievable
       << " ps + trim " << earlyChild->bufferDelay << " ps (required "
       << requiredDelay << " ps)" << endl;
  return true;
}

bool tryInsertSizedBuffer(Node *earlyChild, double requiredDelay,
                          double downstreamCap) {
  if (!earlyChild)
    return false;
  double size = bufferSizeFor(requiredDelay, downstreamCap);
  if (size < 0) {
    cout << "No buffer size can equalize: even 64x inherent delay exceeds "
         << "required " << requiredDelay
         << " ps; using wire extension instead." << endl;
    return false;
  }
  return insertSizedBuffer(earlyChild, size, requiredDelay, downstreamCap);
}

// Phase 3 power-aware choice between buffering and wire extension (both
// equalize the merge). Incremental switched capacitance: buffer adds
// Cin(size); extension adds wireC*extensionLength of wire. Pick the
// cheaper in capacitance (= dynamic power at fixed V/f). Returns true
// iff a buffer was inserted (extension cancelled by caller).
bool tryInsertBufferIfPowerCheaper(Node *earlyChild, double requiredDelay,
                                   double downstreamCap, int extensionLength) {
  double size = bufferSizeFor(requiredDelay, downstreamCap);
  if (size < 0)
    return false;
  double bufferCapCost = bufferUnits.inputCapacitance * size;
  double extensionCapCost = wireUnits.capacitance * extensionLength;
  // Significance threshold: prefer the buffer (wirelength-friendlier)
  // unless extension is at least 2x cheaper in added capacitance.
  if (bufferCapCost <= extensionCapCost * 2.0)
    return insertSizedBuffer(earlyChild, size, requiredDelay, downstreamCap);
  cout << "Power-aware choice: wire extension (" << extensionCapCost
       << " fF added) at least 2x cheaper than buffer Cin " << bufferCapCost
       << " fF; extending wire instead of buffering." << endl;
  return false;
}

double ZeroSkewMerge(Node *root, int id1, int id2) {
  // Use global variables for resistance and capacitance per unit length
  const double resistancePerUnitLength = wireUnits.resistance;
  const double capacitancePerUnitLength = wireUnits.capacitance;
  Node *node1 = findNodeById(root, id1);
  Node *node2 = findNodeById(root, id2);
  Node *parent = findLCA(root, id1, id2);
  // FIX: the old code dereferenced parent->id / node1->x without checks.
  if (node1 == nullptr || node2 == nullptr || parent == nullptr) {
    cerr << "ZeroSkewMerge: could not find node " << id1 << ", " << id2
         << " or their LCA." << endl;
    return -1.0;
  }
  cout << "Parent: " << parent->id << endl;
  // double delaySegment1 =
  //    getNodeDelay(root, parent->id) - getNodeDelay(root, id1);
  // double delaySegment2 =
  //    getNodeDelay(root, parent->id) - getNodeDelay(root, id2);
  // Phase 2: segment delays are the subtree-root-to-sink Elmore delays
  // (Node::subtreeDelay, maintained by zeroSkewTree's refresh passes),
  // not clock-to-node values. This is the quantity the tapping-point
  // equation equalizes. The equation below is the standard ZSM form in
  // consistent units (ohm, fF, fs): subtreeDelay is in ps, so convert
  // x1000 to fs for the formula; buffer sizing below works in ps.
  double delaySegment1 = node1->subtreeDelay * 1000.0; // ps -> fs
  double delaySegment2 = node2->subtreeDelay * 1000.0; // ps -> fs
  double delayDifferencePs =
      abs(node1->subtreeDelay - node2->subtreeDelay);
  // cout << delaySegment1 << endl;
  // cout << delaySegment2 << endl;
  double capacitanceSegment1 = getNodeCapacitance(root, id1);
  cout << "CapSeg1: " << capacitanceSegment1 << endl;
  double capacitanceSegment2 = getNodeCapacitance(root, id2);
  cout << "CapSeg2: " << capacitanceSegment2 << endl;
  int lengthOfWire = calculateManhattanDistance(root, id1, id2);
  int sink1_distance, sink2_distance;
  cout << endl;
  double x1 = node1->x;
  double y1 = node1->y;
  double x2 = node2->x;
  double y2 = node2->y;
  cout << "x1: " << x1 << endl;
  cout << "y1: " << y1 << endl;
  cout << "x2: " << x2 << endl;
  cout << "y2: " << y2 << endl;
  cout << endl;
  // Degenerate geometry guard: coincident child roots (or an unknown
  // location, reported as -1) would make the tapping equation divide
  // by zero (lengthOfWire in both numerator and denominator) and
  // produce NaN merging points. Place the parent at child 1 instead.
  if (lengthOfWire <= 0) {
    cout << "Warning: zero/unknown length between merging subtrees; "
            "placing parent at child 1." << endl;
    std::vector<Point> mp{Point(x1, y1)};
    placeMergePointsOnAncestors(root, node1, node2, mp);
    return 0.0;
  }
  // Calculate the initial merging point x
  double numerator =
      (delaySegment2 - delaySegment1) +
      resistancePerUnitLength * lengthOfWire *
          (capacitanceSegment2 + (capacitancePerUnitLength * lengthOfWire / 2));
  double denominator = resistancePerUnitLength * lengthOfWire *
                       (capacitancePerUnitLength * lengthOfWire +
                        capacitanceSegment1 + capacitanceSegment2);
  double mergingPointX = numerator / denominator;
  if (!std::isfinite(mergingPointX)) {
    // Defensive: with validated inputs (wire R/C > 0, length > 0 above)
    // the denominator is positive, but never propagate NaN/inf into
    // ceil/floor distance computations (UB on cast).
    cout << "Warning: non-finite merging point; using subtree midpoint."
         << endl;
    std::vector<Point> mp{fallbackMergePoint(x1, y1, x2, y2)};
    placeMergePointsOnAncestors(root, node1, node2, mp);
    return lengthOfWire / 2.0;
  }

  // Assign distances based on which sink should be closer
  if (delaySegment2 > delaySegment1) {
    // If sink2 has more delay, it should be closer to the merging point
    sink2_distance = ceil(mergingPointX * lengthOfWire);
    sink1_distance = floor((1 - mergingPointX) * lengthOfWire);
  } else {
    // If sink1 has more delay, it should be closer to the merging point
    sink1_distance = ceil(mergingPointX * lengthOfWire);
    sink2_distance = floor((1 - mergingPointX) * lengthOfWire);
  }

  if (mergingPointX >= 0 && mergingPointX <= 1) {
    cout << "Tapping point in range, calculating merging point X: "
         << mergingPointX << endl;
    cout << "length of wire: " << lengthOfWire << endl;
    cout << "merge point distance for sink 1 :" << sink1_distance << endl;
    cout << "merge point distance for sink 2 :" << sink2_distance << endl;
    vector<Point> points1 = findPoints(x1, y1, sink1_distance);
    vector<Point> points2 = findPoints(x2, y2, sink2_distance);
    cout << endl;
    cout << "All solutions for point 1 are:\n";
    for (const Point &point : points1) {
      cout << "(" << point.x << ", " << point.y << ")\n";
    }
    cout << endl;

    cout << "All solutions for point 2 are:\n";
    for (const Point &point : points2) {
      cout << "(" << point.x << ", " << point.y << ")\n";
    }
    cout << endl;
    vector<Point> solutions1, solutions2;
    cout << "Valid solutions for point 1 are:\n";
    for (const Point &point : points1) {
      // FIX: candidates were restricted to the sink's column (point.x == x1)
      // and had no upper-bounds check; now any in-bounds candidate is kept.
      if (pointInBounds(point)) {
        solutions1.push_back(point);
      }
    }
    for (const Point &point : solutions1) {
      cout << "(" << point.x << ", " << point.y << ")\n";
    }
    cout << endl;
    cout << "Valid solutions for point 2 are:\n";
    for (const Point &point : points2) {
      // FIX: see note above; keep every in-bounds candidate.
      if (pointInBounds(point)) {
        solutions2.push_back(point);
      }
    }

    for (const Point &point : solutions2) {
      cout << "(" << point.x << ", " << point.y << ")\n";
    }

    // Phase 2 placement: realized segment lengths must match the tapping
    // distances the ZSM equation solved for, or segment Elmore delays
    // won't equalize. Best realization: a point on an L-shaped Manhattan
    // path between the child roots, at Manhattan distance sink1_distance
    // from child 1 (hence sink2_distance from child 2, up to rounding),
    // with total parent->children wirelength exactly lengthOfWire.
    // (Previously the DME center of pooled cardinal candidates was used,
    // which generally realizes neither distance.) Fall back to the
    // closest cardinal-candidate pair, then to pooled DME, when the
    // path point is unavailable/out of bounds.
    std::vector<Point> filtered1 = filterPoints(solutions1, 1.5);
    vector<Point> mergingPoints;
    bool placedByTapping = false;
    {
      int adx = (int)abs(x2 - x1), ady = (int)abs(y2 - y1);
      int d1 = max(0, min(sink1_distance, lengthOfWire));
      int sx = (x2 > x1) ? 1 : (x2 < x1 ? -1 : 0);
      int sy = (y2 > y1) ? 1 : (y2 < y1 ? -1 : 0);
      // Horizontal-first L path: (x1,y1) -> (x2,y1) -> (x2,y2)
      Point horizFirst = (d1 <= adx)
                             ? Point(x1 + sx * d1, y1)
                             : Point(x2, y1 + sy * (d1 - adx));
      // Vertical-first L path: (x1,y1) -> (x1,y2) -> (x2,y2)
      Point vertFirst = (d1 <= ady)
                            ? Point(x1, y1 + sy * d1)
                            : Point(x1 + sx * (d1 - ady), y2);
      Point chosen = pointInBounds(horizFirst) ? horizFirst : vertFirst;
      // Phase 3 look-ahead: stash the alternate L-path corner on the
      // parent node. Both corners realize the same child distances
      // (hence identical segment electricals/subtreeDelay), but they
      // differ in distance to the sibling subtree - the parent merge
      // will choose the corner minimizing that distance (wirelength).
      // Caveat: placeMergePointsOnAncestors may nudge the chosen point
      // by a few units to avoid a leaf coordinate, which breaks the
      // exact-distance invariance slightly (accepted; look-ahead
      // refinement is Phase 3+ territory).
      parent->hasAltPlacement = false;
      {
        Point alt =
            (chosen.x == horizFirst.x && chosen.y == horizFirst.y)
                ? vertFirst
                : horizFirst;
        if (pointInBounds(alt) &&
            (alt.x != chosen.x || alt.y != chosen.y)) {
          parent->hasAltPlacement = true;
          parent->altX = (int)alt.x;
          parent->altY = (int)alt.y;
        }
      }
      if (pointInBounds(chosen)) {
        std::vector<Point> single{chosen};
        mergingPoints = linear_planar_dme(single);
        placedByTapping = true;
      }
    }
    if (!placedByTapping && !filtered1.empty() && !solutions2.empty()) {
      double bestGap = numeric_limits<double>::max();
      Point chosen = filtered1.front();
      for (const Point &p1 : filtered1)
        for (const Point &p2 : solutions2) {
          double gap = abs(p1.x - p2.x) + abs(p1.y - p2.y);
          if (gap < bestGap) {
            bestGap = gap;
            chosen = p1;
          }
        }
      std::vector<Point> single{chosen};
      mergingPoints = linear_planar_dme(single);
      placedByTapping = true;
    }
    if (!placedByTapping) {
      std::vector<Point> solutions(solutions1.begin(), solutions1.end());
      solutions = filterPoints(solutions, 1.5);
      solutions.insert(solutions.end(), solutions2.begin(), solutions2.end());
      // FIX: if filtering removed every candidate, the old code handed an
      // empty list to linear_planar_dme() (UB) or left points unassigned.
      if (solutions.empty()) {
        cout << "Warning: no valid merging points in range; using subtree midpoint."
             << endl;
        solutions.push_back(fallbackMergePoint(x1, y1, x2, y2));
      }
      mergingPoints = linear_planar_dme(solutions);
    }

    // FIX: deduplicated (was identical to the two copies in the extension
    // branches); now a single helper with an LCA null check.
    placeMergePointsOnAncestors(root, node1, node2, mergingPoints);

    return mergingPointX *
           lengthOfWire; // length for sink 1 = l*x, length for sink 2 = l*(1-x)

  } else {
    vector<Point> solutions;
    double lPrime = 0;
    int extension = 0;
    if (mergingPointX > 1) {
      // For x > 1, tapping point exactly on subtree 2
      cout << "Tapping point out of range( > 1), extending from Subtree 2"
           << endl;
      // max(0,...) guards sqrt against a negative argument when the
      // delay-difference sign opposes the extension direction (which
      // the tapping equation alone does not guarantee) - sqrt(<0) is
      // NaN and round(NaN) cast to int is UB.
      lPrime = (sqrt(max(0.0, pow(resistancePerUnitLength * capacitanceSegment1, 2) +
                     2 * resistancePerUnitLength * capacitancePerUnitLength *
                         (delaySegment2 - delaySegment1))) -
                resistancePerUnitLength * capacitanceSegment1) /
               (resistancePerUnitLength * capacitancePerUnitLength);
      extension = round(lPrime);

      double totalLength = lengthOfWire + extension;
      // Check if buffer is needed (1.5x threshold)
      if (totalLength > (lengthOfWire * 1.5)) {
        cout << "Adding buffer at merging point due to extended length: "
             << totalLength << " (original: " << lengthOfWire << ")" << endl;

        // Phase 2: buffer the early-arrival subtree only, sized to the
        // required equalization delay (see tryInsertSizedBuffer). If no
        // size can equalize without overshoot, fall through to wire
        // extension below instead of inserting a harmful buffer.
        double requiredBufferDelay = delayDifferencePs;
        Node *earlyChild =
            (delaySegment1 < delaySegment2) ? node1 : node2;
        double earlyCap = getNodeCapacitance(root, earlyChild->id);
        if (tryInsertBufferIfPowerCheaper(earlyChild, requiredBufferDelay,
                                          earlyCap, extension)) {
          extension = 0;
          lPrime = lengthOfWire;
        }
      }
      cout << "lPrime rounded = " << round(lPrime) << endl;
      cout << "Extending L from " << lengthOfWire << " to "
           << extension + lengthOfWire << endl;
      vector<Point> points = findPoints(x2, y2, (extension + lengthOfWire));
      cout << endl;
      cout << "Unique points satisfying the equation are:\n";
      for (const Point &point : points) {
        cout << "(" << point.x << ", " << point.y << ")\n";
      }
      cout << endl;
      cout << "Valid solution(s) rooted at subtree 2 are:\n";
      std::vector<Point> validPoints;
      for (const Point &point : points) {
        if (point.x == x2 && point.x >= 0 && point.y >= 0 &&
            point.x <= layout.width && point.y <= layout.height) {
          validPoints.push_back(point);
          solutions.push_back(point);
        }
      }
      for (const Point &point : solutions) {
        cout << "(" << point.x << ", " << point.y << ")\n";
      }
      // Phase 2 placement: candidates are at exactly extension+length
      // from subtree 2 by construction; pick the one closest to subtree
      // 1 so the realized segment lengths match the extension equation.
      vector<Point> mergingPoints;
      if (!validPoints.empty()) {
        Point chosen = validPoints.front();
        double bestGap = numeric_limits<double>::max();
        for (const Point &p : validPoints) {
          double gap = abs(p.x - x1) + abs(p.y - y1);
          if (gap < bestGap) {
            bestGap = gap;
            chosen = p;
          }
        }
        std::vector<Point> single{chosen};
        mergingPoints = linear_planar_dme(single);
        parent->hasAltPlacement = false; // explicit: no alt (see below)
        // NOTE: no alt placement is stored for extension merges.
        // Candidates here all sit at the required distance from
        // subtree 2 only; their distances to subtree 1 differ, so
        // deferring the choice would break segment electricals assigned
        // at this merge for subtree 1's segment. Only in-range L-path
        // corners (equidistant to both children) are deferrable.
      } else {
        cout << "Warning: no valid merging points while extending; using subtree midpoint."
             << endl;
        solutions.push_back(fallbackMergePoint(x1, y1, x2, y2));
        mergingPoints = linear_planar_dme(solutions);
      }

      // FIX: deduplicated; see helper above.
      placeMergePointsOnAncestors(root, node1, node2, mergingPoints);

    } else {
      vector<Point> solutions;
      double lPrime = 0;
      int extension = 0;
      // For x < 0, tapping point on root of subtree 1
      cout << "Tapping point out of range( < 0), extending from Subtree 1"
           << endl;
      // max(0,...): see the subtree-2 extension branch above.
      lPrime = (sqrt(max(0.0, pow(resistancePerUnitLength * capacitanceSegment2, 2) +
                     2 * resistancePerUnitLength * capacitancePerUnitLength *
                         (delaySegment1 - delaySegment2))) -
                resistancePerUnitLength * capacitanceSegment2) /
               (resistancePerUnitLength * capacitancePerUnitLength);
      extension = round(lPrime);

      double totalLength = lengthOfWire + extension;
      // Check if buffer is needed (1.5x threshold)
      if (totalLength > (lengthOfWire * 1.5)) {
        cout << "Adding buffer at merging point due to extended length: "
             << totalLength << " (original: " << lengthOfWire << ")" << endl;

        // Phase 2: buffer the early-arrival subtree only, sized to the
        // required equalization delay (see tryInsertSizedBuffer). If no
        // size can equalize without overshoot, fall through to wire
        // extension below instead of inserting a harmful buffer.
        double requiredBufferDelay = delayDifferencePs;
        Node *earlyChild =
            (delaySegment1 < delaySegment2) ? node1 : node2;
        double earlyCap = getNodeCapacitance(root, earlyChild->id);
        if (tryInsertBufferIfPowerCheaper(earlyChild, requiredBufferDelay,
                                          earlyCap, extension)) {
          extension = 0;
          lPrime = lengthOfWire;
        }
      }
      cout << "lPrime rounded = " << round(lPrime) << endl;
      cout << "L from " << lengthOfWire << " to " << extension + lengthOfWire
           << endl;
      vector<Point> points = findPoints(x1, y1, extension + lengthOfWire);
      cout << endl;
      cout << "Unique points satisfying the equation are:\n";
      for (const Point &point : points) {
        cout << "(" << point.x << ", " << point.y << ")\n";
      }
      cout << endl;
      cout << "Valid solution(s) rooted at subtree 1 are:\n";
      std::vector<Point> validPoints;
      for (const Point &point : points) {
        if (point.x == x1 && point.x >= 0 && point.y >= 0 &&
            point.x <= layout.width && point.y <= layout.height) {
          validPoints.push_back(point);
          solutions.push_back(point);
        }
      }
      for (const Point &point : solutions) {
        cout << "(" << point.x << ", " << point.y << ")\n";
      }

      // Phase 2 placement: see the subtree-2 extension branch above.
      vector<Point> mergingPoints;
      if (!validPoints.empty()) {
        Point chosen = validPoints.front();
        double bestGap = numeric_limits<double>::max();
        for (const Point &p : validPoints) {
          double gap = abs(p.x - x2) + abs(p.y - y2);
          if (gap < bestGap) {
            bestGap = gap;
            chosen = p;
          }
        }
        std::vector<Point> single{chosen};
        mergingPoints = linear_planar_dme(single);
        parent->hasAltPlacement = false; // explicit: no alt (see above)
        // No alt placement for extension merges: see subtree-2 branch.
      } else {
        cout << "Warning: no valid merging points while extending; using subtree midpoint."
             << endl;
        solutions.push_back(fallbackMergePoint(x1, y1, x2, y2));
        mergingPoints = linear_planar_dme(solutions);
      }

      // FIX: deduplicated; see helper above.
      placeMergePointsOnAncestors(root, node1, node2, mergingPoints);
    }
    cout << endl;
    return lPrime;
  }
}
// // Main recursive function to perform zero skew merging
Node *zeroSkewTree(Node *root) {
  if (!root || (root->leftChild == nullptr && root->rightChild == nullptr)) {
    return root;
  }

  root->leftChild = zeroSkewTree(root->leftChild);
  root->rightChild = zeroSkewTree(root->rightChild);

  if (hasPhysicalLocation(root->leftChild) &&
      hasPhysicalLocation(root->rightChild)) {
    // Phase 3 look-ahead (M3D-ZSTLA style): each child may carry an
    // alternate placement for its merging point, deferred from the
    // child's own merge. Both placements realize identical distances
    // to the child's children (identical segment terms and
    // subtreeDelay), so choosing here only affects this merge's
    // parent->child segment lengths. Evaluate SEQUENTIALLY (left
    // against right's current position, apply, then right against the
    // NEW left position): each accepted move strictly reduces the
    // current pair distance, so the final distance is guaranteed no
    // worse than staying - a simultaneous snapshot decision cannot
    // guarantee that (both children moving toward each other's old
    // positions can cross and end up farther apart).
    {
      Node *L = root->leftChild, *R = root->rightChild;
      if (L->hasAltPlacement &&
          abs(L->altX - R->x) + abs(L->altY - R->y) <
              abs(L->x - R->x) + abs(L->y - R->y)) {
        cout << "Look-ahead: moving node " << L->id << " merging point ("
             << L->x << "," << L->y << ") -> (" << L->altX << "," << L->altY
             << ") to shorten parent segment" << endl;
        L->x = L->altX;
        L->y = L->altY;
      }
      L->hasAltPlacement = false;
      if (R->hasAltPlacement &&
          abs(R->altX - L->x) + abs(R->altY - L->y) <
              abs(R->x - L->x) + abs(R->y - L->y)) {
        cout << "Look-ahead: moving node " << R->id << " merging point ("
             << R->x << "," << R->y << ") -> (" << R->altX << "," << R->altY
             << ") to shorten parent segment" << endl;
        R->x = R->altX;
        R->y = R->altY;
      }
      R->hasAltPlacement = false;
    }
    // Phase 2: refresh loadCaps and subtree delays before merging so
    // ZeroSkewMerge compares current root-to-sink segment delays
    // (including buffers inserted by lower merges and cross-tier MIV
    // delays). Refreshing after every merge cascaded under the pre-
    // Phase-2 delay model (~1e11 ps on benchmark15); with segment
    // Elmore terms and sized buffers (a buffer's inherent delay never
    // exceeds the difference it equalizes) it is stable.
    depthFirstCapacitance(root);
    computeSubtreeDelay(root);
    ZeroSkewMerge(root, root->leftChild->id, root->rightChild->id);
    ZeroSkewMerges++;
    // Both endpoints are now located: assign this merge's segment
    // electricals, then refresh this subtree's caps/delays for ancestors.
    assignChildSegment(root, root->leftChild);
    assignChildSegment(root, root->rightChild);
    depthFirstCapacitance(root);
    computeSubtreeDelay(root);
    // Buffer trim correction (one iteration): the sizing trim makes
    // bufferDelayAt(early) equal the required difference, but realized
    // root-to-sink delays also include the incoming wire segment terms
    // - notably R_seg*Cin (the buffer's input cap now loads the upstream
    // segment) and the actual placed geometry, which the sizing pass
    // could not know. If exactly one direct child carries a buffer
    // (inserted by this merge), adjust its trim by the realized path
    // residual so both sides' root-to-sink delays match. Trim is
    // floored so bufferDelayAt stays >= 0.
    {
      Node *bufferedChild = nullptr, *otherChild = nullptr;
      int bufferedCount = 0;
      Node *kids[2] = {root->leftChild, root->rightChild};
      for (int i = 0; i < 2; ++i) {
        if (kids[i]->isBuffered) {
          bufferedCount++;
          bufferedChild = kids[i];
          otherChild = kids[1 - i];
        }
      }
      // Exactly one buffered direct child is the invariant (only the
      // early child of this merge can be buffered here); if both were
      // somehow set, skip the correction rather than guess.
      if (bufferedCount == 1 && bufferedChild && otherChild) {
        double pathBuffered = wireSegmentDelay(bufferedChild) +
                              bufferedChild->subtreeDelay;
        double pathOther = wireSegmentDelay(otherChild) +
                           otherChild->subtreeDelay;
        double residual = pathBuffered - pathOther;
        if (residual != 0.0) {
          double below = max(0.0, bufferedChild->capacitance -
                                      bufferInputCapacitance(bufferedChild));
          double minTrim = -(bufferUnits.intrinsicDelay +
                             bufferOutputResistance(bufferedChild) * below *
                                 kOhmFfToPs);
          double newTrim = max(bufferedChild->bufferDelay - residual, minTrim);
          if (newTrim != bufferedChild->bufferDelay) {
            cout << "Buffer trim correction on node " << bufferedChild->id
                 << ": " << bufferedChild->bufferDelay << " -> " << newTrim
                 << " ps (residual " << residual << " ps)" << endl;
            bufferedChild->bufferDelay = newTrim;
            computeSubtreeDelay(root);
          }
        }
      }
    }
    cout << "Merged At: (" << root->x << ", " << root->y << ")" << endl;
    cout << "ZeroSkewMerges: " << ZeroSkewMerges << endl;
  }
  return root;
}