// SPDX-License-Identifier: MIT

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#ifndef _WIN32
#include <sys/stat.h>
#else
#include <cctype>
#endif

#include "card_list.h"
#include "card_target.h"
#include "json.h"

namespace {

bool sameDevice(const std::string& requested, const std::string& device)
{
#ifdef _WIN32
  std::string name = requested;
  if(name.size() < 4 || name.compare(0, 4, "\\\\.\\") != 0)
    name = "\\\\.\\" + name;
  if(name.size() != device.size())
    return false;
  for(std::size_t i = 0; i < name.size(); ++i)
    if(std::tolower(static_cast<unsigned char>(name[i])) !=
       std::tolower(static_cast<unsigned char>(device[i])))
      return false;
  return true;
#else
  if(requested == device)
    return true;
  struct stat requested_info{};
  struct stat device_info{};
  if(::stat(requested.c_str(), &requested_info) != 0 ||
     ::stat(device.c_str(), &device_info) != 0)
    return false;
  if(S_ISBLK(requested_info.st_mode) && S_ISBLK(device_info.st_mode))
    return requested_info.st_rdev == device_info.st_rdev;
#ifdef __APPLE__
  if(S_ISCHR(requested_info.st_mode) && S_ISBLK(device_info.st_mode) &&
     device.rfind("/dev/disk", 0) == 0 &&
     requested_info.st_rdev == device_info.st_rdev)
  {
    std::error_code error;
    const auto resolved = std::filesystem::canonical(requested, error);
    return !error && resolved == std::filesystem::path("/dev/r" + device.substr(5));
  }
#endif
  return false;
#endif
}

} // namespace

int resolveSpeedTestPath(const char* path, std::string& directory, JsonStatus* json)
{
  std::error_code error;
  const auto status = std::filesystem::status(path, error);
  if(std::filesystem::is_directory(status))
  {
    directory = path;
    return 0;
  }
  if(std::filesystem::is_regular_file(status))
  {
    jsonError(json, "invalid_test_target", "The test target must be a card or mounted folder.");
    std::fprintf(stderr, "Cannot test '%s'. Run --list to find the card PATH.\n", path);
    return 1;
  }
#ifndef _WIN32
  if(error && error != std::errc::no_such_file_or_directory)
  {
    jsonError(json, "test_target_inaccessible", "Cannot access the test target; see standard error.");
    std::fprintf(stderr, "Cannot access '%s': %s\n", path, error.message().c_str());
    return 1;
  }
#endif

  std::vector<SdCard> cards;
  const int result = findSdCards(cards);
  if(result != 0)
  {
    jsonError(json, "card_discovery_failed", "Unable to find SD cards; see standard error.");
    return result;
  }
  for(const SdCard& card : cards)
  {
    if(!sameDevice(path, card.device))
      continue;
    if(!card.mounts_available)
    {
      jsonError(json, "mounts_unavailable", "Cannot identify the card's mounted location.");
      std::fprintf(stderr, "Cannot identify the mounted location for '%s'.\n", path);
      return 1;
    }
    if(card.mounted_volumes.empty())
    {
      jsonError(json, "card_not_mounted", "Mount the card before testing.");
      std::fprintf(stderr, "Cannot test '%s': mount the card and retry.\n", path);
      return 1;
    }
    directory = card.mounted_volumes.front();
    if(card.mounted_volumes.size() > 1)
    {
      std::cerr << "Multiple locations found; testing the first: " << directory << "\n";
      if(json)
        json->warnings.push_back("Multiple locations found; testing the first: " + directory);
    }
    return 0;
  }
  jsonError(json, "card_not_found", "Card not found. Run --list to find its path.");
  std::fprintf(stderr, "Card '%s' was not found. Run --list to find its path.\n", path);
  return 1;
}
