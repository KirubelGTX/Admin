// Types.h — shared data types for GestureEngine helper lib.
// Defines GPoint (int x,y), GDir (8 compass dirs + NONE), GSegment
// (start,end,dir,length), GStroke (points + segments + final label).
// No logic — pure data shapes, included by Classifier.cc and main.cc.
// Direction names use compass letters, screen coords: +x right, +y down. 🧠
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct GPoint {
    int x = 0;
    int y = 0;
};

// enum:GDir — 8 directions in clockwise order so adjacent sectors are numerically adjacent (E,NE,N,NW,W,SW,S,SE).
enum class GDir : uint8_t {
    NONE = 0,
    E  = 1,  // right
    NE = 2,  // up-right
    N  = 3,  // up
    NW = 4,  // up-left
    W  = 5,  // left
    SW = 6,  // down-left
    S  = 7,  // down
    SE = 8   // down-right
};

struct GSegment {
    GPoint start;
    GPoint end;
    GDir   dir    = GDir::NONE;
    double length = 0.0;
};

struct GStroke {
    std::vector<GPoint>   points;
    std::vector<GSegment> segments;
    std::string           label;
};