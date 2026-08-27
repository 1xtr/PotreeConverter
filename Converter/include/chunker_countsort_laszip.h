
#pragma once

#include <string>
#include <vector>

#include "Vector3.h"
#include "Attributes.h"
#include "Monitor.h"

using std::string;
using std::vector;

class Source;
class State;
struct Options;

namespace chunker_countsort_laszip {

	void doChunking(Options& options, vector<Source> sources, string chunkDir, Vector3 min, Vector3 max, State& state, Attributes outputAttributes, Monitor* monitor);

}