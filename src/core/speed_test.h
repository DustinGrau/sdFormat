#pragma once

#include <cstdint>

int runSpeedTest(const char* directory, std::uint64_t size_bytes,
                 const char* display_path = nullptr);
