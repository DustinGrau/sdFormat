// SPDX-License-Identifier: MIT
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct SdCard
{
  std::string device;
  std::optional<std::uint64_t> size_bytes;
  std::vector<std::string> mounted_volumes;
  bool mounts_available = true;
  std::optional<std::string> media_id;
};

struct JsonStatus;
int findSdCards(std::vector<SdCard>& cards);
int printSdCards(const char* executable, JsonStatus* json = nullptr);
