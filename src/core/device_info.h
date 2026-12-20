#pragma once

#ifdef __APPLE__
#include <string>

int resolveMacInfoTarget(const char* path, std::string& target);
#endif

struct JsonStatus;
int printDeviceInfo(const char* path, JsonStatus* json = nullptr);
