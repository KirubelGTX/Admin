// Classifier.h — declarations for GestureEngine's classification brain.
// Exposes direction lookup, distance, polyline simplification into segments,
// and the top-level stroke classifier that returns a human-readable label. 🧠
#pragma once

#include "Types.h"

// function:gDirName — returns short ASCII name of a direction ("E","NE",...,"NONE"). calls: nothing.
const char* gDirName(GDir d);

// function:gDist — returns euclidean distance between two points. calls: sqrt.
double gDist(const GPoint& a, const GPoint& b);

// function:gClassifyDir — buckets a dx,dy vector into one of the 8 directions. calls: atan2.
GDir gClassifyDir(int dx, int dy);

// function:gExtractSegments — simplifies a raw point list into straight segments. calls: gClassifyDir, gDist.
std::vector<GSegment> gExtractSegments(const std::vector<GPoint>& pts);

// function:gClassifySegments — turns a segment list into a human label string. calls: gDirName.
std::string gClassifySegments(const std::vector<GSegment>& segs);

// function:gClassifyFull — top-level: raw points in, final label out. calls: gExtractSegments, gClassifySegments.
std::string gClassifyFull(const std::vector<GPoint>& pts);