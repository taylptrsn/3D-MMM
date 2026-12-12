#include "clustering.hpp"
#include "dme.hpp"
#include "globals.hpp"
#include "structures.hpp"
#include "tree.hpp"
#include "utilities.hpp"
#include <chrono>
#include <cstdlib>  // FIX: atoi() below
#include <ctime>    // FIX: localtime() - was only compiling via transitive includes
#include <iomanip>
#include <set>      // consumedRepresentatives below (Phase 1: global skew)
#include <sstream>  // FIX: std::stringstream on line 28 - the original file does
                    // NOT compile with modern libc++ without this include

/* TODO
- Split into header files
- Check delay calculations
- (Done, Phase 1) MIV delay/cap from previous tier is carried into the next
  tier's leaves and global skew is reported; see TODO.md section 1.
- (Done, Phase 5) CLI parsing, input-unit conversion, output directory,
  and exit codes (0 success/help, 1 input/runtime, 2 usage); --help.
- Note: This program is fairly robust, but there are still some edge cases that
may cause it to throw an error or infinite loop!
*/

using namespace std;

int main(int argc, char **argv) {
  // Phase 5: full CLI parsing (see cliUsage). Positional form remains
  // compatible: mmm [inputFile] [bound] [outputDir] [options...]
  // Exit codes: 0 success/help, 1 input/runtime error, 2 usage error.
  CliOptions opts;
  string cliError;
  const char *prog = argc > 0 ? argv[0] : "";
  if (!parseCliArgs(argc, argv, opts, cliError)) {
    cerr << "Error: " << cliError << "\n\n" << cliUsage(prog);
    return 2;
  }
  if (opts.showHelp) {
    cout << cliUsage(prog);
    return 0;
  }
  const string &inputFile = opts.inputFile;
  const int bound = opts.bound;
  const string &outputDir = opts.outputDir;
  inputUnits = opts.units; // parseInput converts to canonical units
  mivUnits = MIVUnits(opts.mivResistance, opts.mivCapacitance); // Phase 2
  clockVoltage = opts.voltage;         // Phase 3: power operating point
  clockFrequencyHz = opts.frequencyHz;
  // Phase 3 topology bound: effective MIV-per-tier limit.
  const int mivLimitEffective =
      opts.maxMivPerTier > 0 ? opts.maxMivPerTier : bound;
  if (!ensureOutputDirectory(outputDir)) {
    cerr << "Error: could not create output directory '" << outputDir
         << "'" << endl;
    return 1;
  }
  auto start = std::chrono::high_resolution_clock::now();
  // Create log file with timestamp
  auto now = std::chrono::system_clock::now();
  auto time_t_now = std::chrono::system_clock::to_time_t(now);
  std::stringstream timestamp;
  timestamp << std::put_time(std::localtime(&time_t_now), "%Y%m%d_%H%M%S");
  const string logPath = joinPath(outputDir, "log_" + timestamp.str() + ".txt");
  std::ofstream logFile(logPath);
  if (!logFile.is_open()) {
    std::cerr << "Error opening log file '" << logPath << "'!" << std::endl;
    return 1;
  }

  // Redirect cout to the log file
  std::streambuf *coutBuf = std::cout.rdbuf();
  std::cout.rdbuf(logFile.rdbuf());
  // bound: Inserts Bound+1 MIVs per tier, Bound MIVs + 1 MIV for the
  //        unclustered sinks, total MIVs inserted = (Bound * Tier)
  int idealSum = 0;
  int subtreeTotalSum = 0;
  try {
    parseInput(inputFile);
  } catch (const std::exception &e) {
    // Log the reason, restore stdout (see the sinks.empty() note below
    // about not exiting with cout still redirected), report, exit 1.
    cout << "Error: " << e.what() << endl;
    std::cout.rdbuf(coutBuf);
    cerr << "Error: " << e.what() << endl;
    return 1;
  }
  displayParsedData();
  // FIX: a sinkless design used to hit undefined behaviour in
  // calculateMedianX/Y (empty-vector indexing) inside displayParsedData().
  // The helpers are guarded now; fail fast here with a clear message
  // instead of silently synthesizing an empty design.
  if (sinks.empty()) {
    const string msg =
        "Error: input file contains no sinks - nothing to synthesize.";
    cout << msg << endl;
    // Restore stdout before returning: logFile is a local destroyed during
    // unwinding, and exiting with cout still pointing at its (closed)
    // streambuf makes the runtime flush std::cout into a dead buffer.
    std::cout.rdbuf(coutBuf);
    cerr << msg << endl;
    return 1;
  }
  // FIX: cleanup used to run BEFORE parsing with a hardcoded z-range of 1..10,
  // so designs with more tiers left stale files behind (outputs are appended).
  int maxZ = sinks.empty() ? 0 : sinks[0].z;
  int minZ = maxZ;
  for (const auto &sink : sinks) {
    maxZ = max(maxZ, sink.z);
    minZ = min(minZ, sink.z);
  }
  cleanupPreviousFiles(maxZ, outputDir, minZ);
  // Separate sinks by their z-coordinate
  map<int, vector<Sink>> sinksByZ;
  std::map<int, std::vector<Sink>> tierMIVSinks;
  // Phase 1 (TODO.md section 1): global all-tier skew bookkeeping.
  // globalSinkDelays holds one record per real input sink; its delay starts
  // as the sink's within-origin-tier leaf segment and gains one segment per
  // upper tier as its cluster root is carried upward as an MIV sink.
  // membersByRepresentative maps each finalized cluster's representative id
  // (stamped onto its MIV rootSink) to the record indices it represents, so
  // the next tier can find and extend exactly those records.
  // Phase 3: running totals for the topology-bound/power summary.
  int totalTsvSegments = 0;
  int totalBuffers = 0;
  double totalDynamicPowerW = 0.0;
  std::vector<SinkDelayRecord> globalSinkDelays;
  std::map<int, std::vector<int>> membersByRepresentative;
  std::set<int> consumedRepresentatives;
  int nextRepresentativeId = 1;
  for (const auto &sink : sinks) {
    sinksByZ[sink.z].push_back(sink);
  }

  int prevTierZ = 0;
  bool havePrevTier = false;
  for (const auto &pair : sinksByZ) {
    int z = pair.first;
    // const auto &sinksGroup = pair.second;
    vector<Sink> sinksGroup = pair.second;
    int tierZsmSum = 0;
    int tierTsvSegments = 0;
    int tierBuffers = 0;
    double tierDynamicPowerW = 0.0;

    // Add MIV sinks from the previous PRESENT tier. (Previously this
    // looked up numeric z-1 and required z > 1, so MIVs were silently
    // dropped when tiers were non-consecutive - e.g. sinks only at
    // z=1 and z=3 - or when the stack starts at z=0.)
    if (havePrevTier && tierMIVSinks.find(prevTierZ) != tierMIVSinks.end()) {
      const auto &mivSinks = tierMIVSinks[prevTierZ];
      sinksGroup.insert(sinksGroup.end(), mivSinks.begin(), mivSinks.end());
    }

    // For each z-coordinate, generate the tree and then perform zero skew tree
    Node *root = AbsTreeGen3D(sinksGroup, bound - 1);
    int wireLength = calculateWirelength(sinksGroup);
    root->z = z; // Assign the z coordinate of the sink group to the root node
    cout << "\nProcessing z-coordinate: " << z << endl;
    // Create the tier-specific filename
    string tierFilename = joinPath(
        outputDir, "zeroskew_points_and_lines_z_" + to_string(z) + ".txt");
    assignPhysicalLocations(root);
    // DBSCAN parameters (Phase 5 CLI, tuned Phase 6 follow-up): the old
    // hardcoded eps=layout.width with minPts=1 chained every tier into a
    // single cluster on all realistic layouts, so no clustering ever
    // happened. Default is now the author's intended baseline
    // eps=0.085*layout.width (~13 clusters/tier measured across the
    // bundled benchmarks), overridable via --dbscan-eps/--dbscan-min-pts.
    double eps = opts.dbscanEpsUm > 0 ? opts.dbscanEpsUm
                                     : layout.width * 0.085;
    if (opts.dbscanAdaptiveK > 0) {
      // Density-adaptive eps (sweep winner for dense layouts, e.g.
      // benchmark20 where the width-fraction eps still chains into one
      // cluster): eps scales with mean sink spacing in this tier.
      double nTier = sinksGroup.empty() ? 1.0 : (double)sinksGroup.size();
      eps = opts.dbscanAdaptiveK *
            sqrt(layout.width * layout.height / nTier);
    }
    int minPts = opts.dbscanMinPts;
    runDBSCANAndAssignClusters(root, eps, minPts, bound - 1, outputDir);
    clusterMidpoints = calculateClusterMidpoints(root);
    //  Create subtrees for each cluster
    std::vector<Node *> clusterRoots = createClusterSubtrees(root);
    printNodesByClusterId(root);
    // Phase 3: the number of cluster groups this tier IS its MIV count
    // (each group becomes one subtree root promoted to the next tier).
    // Enforce the topology bound by merging closest groups; sink
    // conservation is preserved (groups only union).
    std::vector<SinkGroup> clusterGroups;
    for (Node *subtreeRoot : clusterRoots)
      clusterGroups.push_back(
          SinkGroup(subtreeRoot->cluster_id, treeToSinkVector(subtreeRoot)));
    enforceMivLimit(clusterGroups, mivLimitEffective);
    // Print each subtree using printTree function
    for (const SinkGroup &group : clusterGroups) {
      std::cout << "Printing subtree with Cluster ID: " << group.clusterId
                << std::endl;
      Point currMidpoint = getMidpointByClusterId(group.clusterId);
      std::cout << "Cluster " << group.clusterId << " midpoint ("
                << currMidpoint.x << "," << currMidpoint.y << ")" << endl;
      const std::vector<Sink> &subtreeSinks = group.sinks;
      Node *AbstractSubtree = AbsTreeGen3D(subtreeSinks, bound - 1);
      if (!AbstractSubtree) {
        // Empty cluster (no sinks): skip instead of dereferencing null in
        // the synthesis calls below.
        cout << "Warning: empty subtree for cluster " << group.clusterId
             << "; skipping." << endl;
        continue;
      }
      std::cout << "***********************************" << std::endl;
      assignPhysicalLocations(AbstractSubtree);
      assignClusterIdToTree(AbstractSubtree, group.clusterId);
      depthFirstCapacitance(AbstractSubtree);
      depthFirstDelay(AbstractSubtree);
      Node *zeroSkewSubtree = zeroSkewTree(AbstractSubtree);
      zeroSkewSubtree->node_type = "MIV";
      depthFirstCapacitance(zeroSkewSubtree);
      depthFirstDelay(zeroSkewSubtree);
      computeSubtreeDelay(zeroSkewSubtree); // Phase 2: root-to-sink delay

      // Phase 3 cross-tier look-ahead: if this subtree root (the future
      // MIV) carries a deferred alternate corner, choose now - with the
      // whole design known - the corner closer to the next tier. The
      // consuming cluster is unknown until next-tier clustering runs
      // (and the choice itself can perturb it), so this is a heuristic:
      // minimize distance to the NEAREST next-tier sink (the likely
      // consumer cluster's region), not the next-tier centroid (an
      // east-edge MIV destined for an east cluster would be dragged
      // west by a west-heavy centroid). Top tier: clock source.
      // Both corners realize identical distances to this subtree's
      // children, so this only affects upcoming inter-tier routing.
      // The choice happens before export, so tier files stay consistent.
      if (zeroSkewSubtree->hasAltPlacement) {
        double curDist, altDist;
        auto nextTier = sinksByZ.upper_bound(z);
        if (nextTier != sinksByZ.end() && !nextTier->second.empty()) {
          curDist = altDist = numeric_limits<double>::max();
          for (const auto &s : nextTier->second) {
            curDist = min(curDist, (double)(abs(zeroSkewSubtree->x - s.x) +
                                            abs(zeroSkewSubtree->y - s.y)));
            altDist = min(altDist, (double)(abs(zeroSkewSubtree->altX - s.x) +
                                            abs(zeroSkewSubtree->altY - s.y)));
          }
        } else {
          curDist = abs(zeroSkewSubtree->x - clockSource.x) +
                    abs(zeroSkewSubtree->y - clockSource.y);
          altDist = abs(zeroSkewSubtree->altX - clockSource.x) +
                    abs(zeroSkewSubtree->altY - clockSource.y);
        }
        if (altDist < curDist) {
          cout << "Cross-tier look-ahead: moving MIV root (" 
               << zeroSkewSubtree->x << "," << zeroSkewSubtree->y << ") -> ("
               << zeroSkewSubtree->altX << "," << zeroSkewSubtree->altY
               << ") toward next tier" << endl;
          zeroSkewSubtree->x = zeroSkewSubtree->altX;
          zeroSkewSubtree->y = zeroSkewSubtree->altY;
        }
        zeroSkewSubtree->hasAltPlacement = false;
      }

      // Phase 3: power estimation + TSV segment counting for this subtree.
      {
        PowerSummary ps = computeSubtreePower(zeroSkewSubtree);
        tierDynamicPowerW += ps.dynamicPowerW;
        tierBuffers += ps.bufferCount;
        std::vector<Node *> allNodes;
        collectAllNodes(zeroSkewSubtree, allNodes);
        for (Node *n : allNodes)
          if (n->hasTsvSegment)
            tierTsvSegments++;
      }

      // Phase 1: record this cluster's contribution to the global
      // (all-tier) delay of every real sink it contains or represents.
      // Each leaf's within-tier segment is its Elmore delay minus the
      // cross-tier delay it inherited from an MIV sink below it
      // (inheritedDelayBelow), so segments telescope across tiers with no
      // double counting: a tier-1 sink's global delay ends up as its
      // tier-1 segment + tier-2 segment + ... up to the top tier.
      const int representativeId = nextRepresentativeId++;
      std::vector<int> memberIndices;
      {
        std::vector<Node *> leaves;
        collectLeafNodes(zeroSkewSubtree, leaves);
        for (Node *leaf : leaves) {
          double segmentDelay =
              leaf->elmoreDelay - inheritedDelayBelow(leaf);
          for (const auto &leafSink : leaf->sinks) {
            if (leafSink.sink_type == "MIV") {
              // Ultimate sinks below this MIV gain this tier's segment.
              if (leafSink.representativeId < 0 ||
                  consumedRepresentatives.count(leafSink.representativeId)) {
                cout << "Warning: MIV sink at (" << leafSink.x << ","
                     << leafSink.y << ") has unknown/duplicate "
                     << "representative id " << leafSink.representativeId
                     << "; its sinks' global delays will be undercounted."
                     << endl;
                continue;
              }
              consumedRepresentatives.insert(leafSink.representativeId);
              auto membersIt =
                  membersByRepresentative.find(leafSink.representativeId);
              if (membersIt == membersByRepresentative.end()) {
                cout << "Warning: MIV representative "
                     << leafSink.representativeId << " has no member sinks."
                     << endl;
                continue;
              }
              for (int idx : membersIt->second) {
                globalSinkDelays[idx].delay += segmentDelay;
                memberIndices.push_back(idx);
              }
            } else {
              int idx = (int)globalSinkDelays.size();
              globalSinkDelays.push_back({leafSink.x, leafSink.y, leafSink.z,
                                          segmentDelay});
              memberIndices.push_back(idx);
            }
          }
        }
      }
      membersByRepresentative[representativeId] = memberIndices;

      // Store the subtree information in map
      Sink rootSink;
      rootSink.x = zeroSkewSubtree->x;
      rootSink.y = zeroSkewSubtree->y;
      rootSink.z = z;
      // Phase 2: MIV load is the MIV capacitance (separated from TSV);
      // its resistance is added to the segment into the MIV leaf by
      // assignChildSegment on the next tier.
      rootSink.inputCapacitance = mivUnits.capacitance;
      // This delay is consumed by the next tier (Phase 1):
      // depthFirstDelay/computeSubtreeDelay add it (via
      // inheritedDelayBelow) at the MIV leaf, so ZeroSkewMerge equalizes
      // global arrival times. Phase 2 definition: subtreeDelay =
      // Elmore delay from this subtree's root to its sinks.
      rootSink.delay = zeroSkewSubtree->subtreeDelay;
      rootSink.cluster_id = zeroSkewSubtree->cluster_id;
      rootSink.sink_type = "MIV";
      rootSink.representativeId = representativeId;
      tierMIVSinks[z].push_back(rootSink);
      printTree(zeroSkewSubtree);

      int subtreeZsmWireLength =
          calculateZeroSkewTreeWirelength(AbstractSubtree);
      cout << "~~~Zero Skew Tree Wirelength for cluster " << group.clusterId
           << ": " << subtreeZsmWireLength << endl;
      std::cout << "---------------------------------" << std::endl;
      tierZsmSum += subtreeZsmWireLength;
      cout << "subtreeZsmSum for z " << z << "=" << tierZsmSum << endl;

      // Export each subtree to the tier-specific file in append mode
      exportPointsAndLines(zeroSkewSubtree, tierFilename);
      cout << "Exported subtree for cluster " << group.clusterId
           << " to tier " << z << " file" << endl;
      deleteTree(zeroSkewSubtree); // Clean up after exporting
    }

    // FIX: the "ClusterRoot" wrapper nodes allocated by createClusterSubtrees()
    // used to leak here; deleteClusterWrapper() frees only the wrappers and
    // leaves the original tree nodes (owned by root) alone.
    for (Node *subtreeRoot : clusterRoots)
      deleteClusterWrapper(subtreeRoot);

    // Phase 3: per-tier topology-bound and power summary.
    {
      int tierMivCount = tierMIVSinks.count(z) ? (int)tierMIVSinks[z].size() : 0;
      cout << "Tier z=" << z << ": MIVs inserted=" << tierMivCount
           << " (limit " << mivLimitEffective << ")"
           << ", TSV segments=" << tierTsvSegments
           << ", buffers=" << tierBuffers
           << ", dynamic power=" << tierDynamicPowerW << " W" << endl;
      if (tierMivCount > mivLimitEffective)
        cout << "Warning: MIV count exceeds topology bound on tier z=" << z
             << endl;
    }
    totalTsvSegments += tierTsvSegments;
    totalBuffers += tierBuffers;
    totalDynamicPowerW += tierDynamicPowerW;

    cout << "Completed exporting all subtrees for tier " << z << " to "
         << tierFilename << endl;

    idealSum += wireLength;
    subtreeTotalSum += tierZsmSum;
    deleteTree(root); // Clean up after exporting
    prevTierZ = z;
    havePrevTier = true;
  }
  // To print/access the information:
  for (const auto &pair : tierMIVSinks) {
    cout << "Tier " << pair.first << " subtree roots:" << endl;
    for (const auto &sink : pair.second) {
      cout << "Sink type: " << sink.sink_type << "Cluster " << sink.cluster_id
           << " at (" << sink.x << "," << sink.y << ") with delay "
           << sink.delay << endl;
    }
  }
  // Phase 1: global (all-tier) skew verification over every real sink.
  SkewSummary globalSkew = summarizeGlobalDelays(globalSinkDelays);
  cout << "=== Global (all-tier) skew verification ===" << endl;
  cout << "Global sinks checked: " << globalSkew.sinkCount << endl;
  if (globalSkew.sinkCount == 0) {
    cout << "Warning: no sink delays were recorded; skew is undefined."
         << endl;
  } else {
    cout << "Global min delay = " << globalSkew.minDelay << " ps" << endl;
    cout << "Global max delay = " << globalSkew.maxDelay << " ps" << endl;
    cout << "Global skew (max-min) = " << globalSkew.skew << " ps" << endl;
    // Per-origin-tier breakdown, to see whether residual skew is uniform
    // or concentrated in sinks from one part of the stack.
    std::map<int, std::vector<SinkDelayRecord>> recordsByTier;
    for (const auto &record : globalSinkDelays)
      recordsByTier[record.z].push_back(record);
    for (const auto &tierRecords : recordsByTier) {
      SkewSummary s = summarizeGlobalDelays(tierRecords.second);
      cout << "Global skew tier z=" << tierRecords.first
           << ": count=" << s.sinkCount << " min=" << s.minDelay
           << " max=" << s.maxDelay << " skew=" << s.skew << " ps" << endl;
    }
  }
  // Phase 3: topology-bound and power totals (log + console).
  cout << "=== Topology bound & power ===" << endl;
  cout << "MIVs per tier (limit " << mivLimitEffective << "):";
  for (const auto &pair : tierMIVSinks)
    cout << " z" << pair.first << "=" << pair.second.size();
  cout << endl;
  cout << "Total TSV segments: " << totalTsvSegments << endl;
  cout << "Total buffers: " << totalBuffers << endl;
  cout << "Total dynamic power = " << totalDynamicPowerW << " W" << endl;
  auto end = std::chrono::high_resolution_clock::now();
  // Calculate runtime
  auto duration =
      std::chrono::duration_cast<std::chrono::microseconds>(end - start);
  // Cout to logfile
  cout << "Ideal Wirelength Sum = " << idealSum << endl;
  cout << "Cluster ZST total = " << subtreeTotalSum << endl;
  std::cout << "Execution time: " << duration.count() << " microseconds"
            << std::endl;
  // Cout to console
  std::cout.rdbuf(coutBuf);
  cout << "Ideal Wirelength Sum = " << idealSum << endl;
  cout << "Cluster ZST total = " << subtreeTotalSum << endl;
  cout << "Global sinks checked: " << globalSkew.sinkCount << endl;
  cout << "Global skew (max-min) = " << globalSkew.skew << " ps" << endl;
  cout << "MIVs per tier (limit " << mivLimitEffective << "):";
  for (const auto &pair : tierMIVSinks)
    cout << " z" << pair.first << "=" << pair.second.size();
  cout << endl;
  cout << "Total TSV segments: " << totalTsvSegments << endl;
  cout << "Total buffers: " << totalBuffers << endl;
  cout << "Total dynamic power = " << totalDynamicPowerW << " W" << endl;
  std::cout << "Execution time: " << duration.count() << " microseconds"
            << std::endl;
  return 0;
}
