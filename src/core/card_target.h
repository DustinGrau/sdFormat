// SPDX-License-Identifier: MIT
#pragma once

#include <string>

struct JsonStatus;
int resolveSpeedTestPath(const char* path, std::string& directory, JsonStatus* json = nullptr);
