#pragma once

#include <cstdint>

struct JsonStatus;
int runSpeedTest(const char* directory, std::uint64_t size_bytes,
                 const char* display_path = nullptr, JsonStatus* json = nullptr);
