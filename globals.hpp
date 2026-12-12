#pragma once
#include "structures.hpp"
#include <vector>
#include <string>

using namespace std;

// Global Variables
Layout layout;
WireUnits wireUnits;
BufferUnits bufferUnits;
TSVUnits tsvUnits;
MIVUnits mivUnits; // Phase 2: paper defaults, CLI-overridable in main()
ClockSource clockSource;
UnitConfig inputUnits; // Phase 5: set from CLI before parseInput()
vector<Sink> sinks;
vector<string> dieColors = {"Gray", "Red",    "Green",
                            "Blue", "Purple", "Lime"}; // Define colors for dies
int numSinks;
int nodeID = 0;         // Global variable to keep track of the next node ID
int zCutCount = 0;      // Keeps track of the number of Z-cuts performed
int ZeroSkewMerges = 0; // Keeps track of the number of ZSMs performed
// Phase 3: power-model operating point (CLI --voltage/--frequency).
double clockVoltage = 1.0;     // volts
double clockFrequencyHz = 1e9; // Hz
