// ByteReader.h: declares ReadU16 and ReadU32.
#pragma once

#include <cstdint>
#include <vector>

uint32_t ReadU16(const std::vector<unsigned char>& d, size_t pos);
uint32_t ReadU32(const std::vector<unsigned char>& d, size_t pos);