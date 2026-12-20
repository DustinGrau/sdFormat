#pragma once

#ifdef __APPLE__
#include <string>

int resolveMacInfoTarget(const char* path, std::string& target);
#endif

int printDeviceInfo(const char* path);
