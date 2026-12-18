// Classifier.cc — GestureEngine's classification brain.
// Pipeline: raw touch points → downsample → per-step direction → runs →
// drop/merge short runs → segments → final label string.
// Label = compass letters joined by "_" (e.g. "N_SE_N" for letter N).
// Plain C++ only — no android/jni/system headers. 🧠
#include "Classifier.h"

#include <cmath>
#include <cstdlib>

namespace {

// kMinStep — points closer than this (px) are treated as noise and dropped.
constexpr double kMinStep = 15.0;

// kMinRun — a direction run shorter than this many steps is dropped as jitter.
constexpr int kMinRun = 3;

// kMinMove — dx,dy below this length is treated as NONE (no movement).
constexpr double kMinMove = 6.0;

// kPi — local pi so we don't depend on M_PI being defined.
constexpr double kPi = 3.14159265358979323846;

// function:isSimilar — true if two dirs sit in the same or adjacent 45° sector. calls: nothing.
bool isSimilar(GDir a, GDir b) {
    if (a == b) return true;
    if (a == GDir::NONE || b == GDir::NONE) return false;
    int d = std::abs((int)a - (int)b);
    return (d == 1 || d == 7);
}

} // namespace

// function:gDirName — returns short ASCII name of a direction ("E","NE",...,"NONE"). calls: nothing.
const char* gDirName(GDir d) {
    switch (d) {
        case GDir::E:  return "E";
        case GDir::NE: return "NE";
        case GDir::N:  return "N";
        case GDir::NW: return "NW";
        case GDir::W:  return "W";
        case GDir::SW: return "SW";
        case GDir::S:  return "S";
        case GDir::SE: return "SE";
        default:       return "NONE";
    }
}

// function:gDist — returns euclidean distance between two points. calls: sqrt.
double gDist(const GPoint& a, const GPoint& b) {
    double dx = a.x - b.x;
    double dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

// function:gClassifyDir — buckets a dx,dy vector into one of the 8 directions. calls: atan2.
GDir gClassifyDir(int dx, int dy) {
    double len = std::sqrt((double)dx * dx + (double)dy * dy);
    if (len < kMinMove) return GDir::NONE;

    // +y is down on screen, so angle goes clockwise from +x axis.
    double ang = std::atan2((double)dy, (double)dx);
    if (ang < 0) ang += 2.0 * kPi;

    // 30°-third buckets per quadrant: 0-30 horizontal, 30-60 diagonal,
    // 60-90 vertical. Wider cardinal zones = human finger tolerance.
    double deg = ang * 180.0 / kPi; // 0..360
    if (deg <  30.0 || deg >= 330.0) return GDir::E;
    if (deg <  60.0) return GDir::SE;
    if (deg < 120.0) return GDir::S;
    if (deg < 150.0) return GDir::SW;
    if (deg < 210.0) return GDir::W;
    if (deg < 240.0) return GDir::NW;
    if (deg < 300.0) return GDir::N;
    return GDir::NE;
}

// function:gExtractSegments — simplifies a raw point list into straight segments. calls: gClassifyDir, gDist.
std::vector<GSegment> gExtractSegments(const std::vector<GPoint>& pts) {
    std::vector<GSegment> segs;
    if (pts.size() < 2) return segs;

    // Fast-path: tiny strokes skip jitter filtering and emit one segment
    // directly, so a simple 2-dot line still classifies.
    if (pts.size() <= 3) {
        GSegment seg;
        seg.start = pts.front();
        seg.end   = pts.back();
        seg.dir   = gClassifyDir(seg.end.x - seg.start.x,
                                 seg.end.y - seg.start.y);
        seg.length = gDist(seg.start, seg.end);
        if (seg.dir != GDir::NONE) segs.push_back(seg);
        return segs;
    }

    // Step 1: downsample — keep points at least kMinStep apart.
    std::vector<GPoint> clean;
    clean.push_back(pts.front());
    for (const auto& p : pts) {
        if (gDist(clean.back(), p) >= kMinStep) clean.push_back(p);
    }
    if (gDist(clean.back(), pts.back()) >= 1.0) clean.push_back(pts.back());
    if (clean.size() < 2) return segs;

    // Step 2: classify each step (i-1 → i).
    std::vector<GDir> stepDirs(clean.size() - 1);
    for (size_t i = 1; i < clean.size(); i++) {
        stepDirs[i - 1] = gClassifyDir(clean[i].x - clean[i - 1].x,
                                       clean[i].y - clean[i - 1].y);
    }

    // Step 3: merge consecutive same-dir steps into runs (indices into clean).
    struct Run { GDir d; size_t s; size_t e; };
    std::vector<Run> runs;
    size_t i = 0;
    while (i < stepDirs.size()) {
        GDir d = stepDirs[i];
        size_t j = i;
        while (j < stepDirs.size() && stepDirs[j] == d) j++;
        runs.push_back({ d, i, j }); // run covers clean[i] .. clean[j]
        i = j;
    }

    // Step 4: drop pure NONE runs and runs shorter than kMinRun.
    std::vector<Run> kept;
    for (auto& r : runs) {
        int steps = (int)(r.e - r.s);
        if (r.d == GDir::NONE) continue;
        if (steps < kMinRun) continue;
        kept.push_back(r);
    }
    if (kept.empty()) return segs;

    // Step 5: merge adjacent runs — same dir always merges; similar dirs merge
    // only when one is much shorter (noise absorption).
    std::vector<Run> merged;
    merged.push_back(kept[0]);
    for (size_t k = 1; k < kept.size(); k++) {
        Run& prev = merged.back();
        Run& cur  = kept[k];
        if (prev.d == cur.d) {
            prev.e = cur.e;
            continue;
        }
        if (isSimilar(prev.d, cur.d)) {
            int prevSteps = (int)(prev.e - prev.s);
            int curSteps  = (int)(cur.e  - cur.s);
            if (curSteps <= prevSteps / 2) { prev.e = cur.e; continue; }
            if (prevSteps <= curSteps / 2) { prev.d = cur.d; prev.e = cur.e; continue; }
        }
        merged.push_back(cur);
    }

    // Step 6: build GSegments from merged runs.
    for (auto& r : merged) {
        GSegment seg;
        seg.start = clean[r.s];
        size_t endIdx = (r.e < clean.size()) ? r.e : (clean.size() - 1);
        seg.end = clean[endIdx];
        seg.dir = r.d;
        seg.length = gDist(seg.start, seg.end);
        if (seg.length >= kMinStep) segs.push_back(seg);
    }
    return segs;
}

// function:gClassifySegments — turns a segment list into a human label string. calls: gDirName.
std::string gClassifySegments(const std::vector<GSegment>& segs) {
    if (segs.empty()) return "UNKNOWN";

    // Single segment: descriptive name for common straight/diagonal draws.
    if (segs.size() == 1) {
        switch (segs[0].dir) {
            case GDir::E:  return "STRAIGHT_LR";   // left  → right
            case GDir::W:  return "STRAIGHT_RL";   // right → left
            case GDir::S:  return "STRAIGHT_TD";   // top   → down
            case GDir::N:  return "STRAIGHT_BU";   // bottom→ up
            case GDir::SE: return "DIAG_TL_BR";    // top-left  → bottom-right
            case GDir::NW: return "DIAG_BR_TL";    // bottom-rt → top-left
            case GDir::SW: return "DIAG_TR_BL";    // top-right → bottom-left
            case GDir::NE: return "DIAG_BL_TR";    // bottom-lt → top-right
            default:       return "UNKNOWN";
        }
    }

    // Multi segment: join compass letters with "_".
    std::string out;
    for (size_t i = 0; i < segs.size(); i++) {
        if (i) out += "_";
        out += gDirName(segs[i].dir);
    }
    return out;
}

// function:gClassifyFull — top-level: raw points in, final label out. calls: gExtractSegments, gClassifySegments.
std::string gClassifyFull(const std::vector<GPoint>& pts) {
    return gClassifySegments(gExtractSegments(pts));
}