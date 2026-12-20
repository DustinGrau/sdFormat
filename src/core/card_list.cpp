// SPDX-License-Identifier: MIT

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

#include "card_list.h"
#include "json.h"

namespace {

std::string readableSize(std::uint64_t bytes)
{
  const char* unit = "GB";
  double divisor = 1000000000.0;
  if(bytes < 1000000)
  {
    unit = "KB";
    divisor = 1000.0;
  }
  else if(bytes < 1000000000)
  {
    unit = "MB";
    divisor = 1000000.0;
  }
  if(bytes < 1000)
    return std::to_string(bytes) + " bytes";
  std::ostringstream result;
  result << std::fixed << std::setprecision(1) << bytes / divisor << ' ' << unit
         << " (" << bytes << " bytes)";
  return result.str();
}

std::string quoteForShell(const std::string& value)
{
#ifndef _WIN32
  if(!value.empty() && value[0] != '-' &&
     std::all_of(value.begin(), value.end(), [](unsigned char c) {
       return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '/' || c == '.' || c == '_' || c == '-';
     }))
    return value;
#endif
  std::string quoted = "'";
  for(char c : value)
  {
    if(c == '\'')
    {
#ifdef _WIN32
      quoted += "''";
#else
      quoted += "'\\''";
#endif
    }
    else
      quoted += c;
  }
  return quoted + "'";
}

} // namespace

int printSdCards(const char* executable, JsonStatus* json)
{
  std::vector<SdCard> cards;
  const int result = findSdCards(cards);
  if(result != 0)
  {
    jsonError(json, "card_discovery_failed", "Unable to find SD cards; see standard error.");
    return result;
  }

  std::sort(cards.begin(), cards.end(), [](const SdCard& a, const SdCard& b) {
    return a.device < b.device;
  });
  if(json)
  {
    std::ostringstream out;
    json->warnings.push_back("Some card readers do not identify their media as SD and may not appear.");
    out << "{\"schema_version\":1,\"command\":\"list\",\"ok\":true,\"cards\":[";
    for(std::size_t i = 0; i < cards.size(); ++i)
    {
      if(i) out << ',';
      const SdCard& card = cards[i];
      out << "{\"device\":";
      jsonString(out, card.device);
      out << ",\"size_bytes\":";
      if(card.size_bytes) out << *card.size_bytes;
      else out << "null";
      out << ",\"mounted_volumes\":[";
      for(std::size_t j = 0; j < card.mounted_volumes.size(); ++j)
      {
        if(j) out << ',';
        jsonString(out, card.mounted_volumes[j]);
      }
      out << "],\"mounts_available\":" << (card.mounts_available ? "true" : "false")
          << ",\"media_id\":";
      if(card.media_id) jsonString(out, *card.media_id);
      else out << "null";
      out << '}';
    }
    out << ']';
    jsonWarnings(out, json->warnings);
    out << "}\n";
    std::cout << out.str();
    return 0;
  }
  if(cards.empty())
    std::cout << "No SD cards found.\n";
  else
  {
#ifdef _WIN32
    const std::string command = "& " + quoteForShell(executable);
#else
    const std::string command = quoteForShell(executable);
#endif
    std::cout << "Identified SD cards:\n";
#ifdef _WIN32
    std::cout << "Run PowerShell as administrator if card access is denied.\n";
#else
    std::cout << "sudo requests administrator access to the card.\n";
#endif
    for(const SdCard& card : cards)
    {
      std::cout << "\nPATH: " << card.device << "\n"
                << "Size: " << (card.size_bytes ? readableSize(*card.size_bytes) : "unavailable") << "\n";
#ifdef _WIN32
      std::cout << "  Info (read-only): " << command << " --info "
                << quoteForShell(card.device) << "\n";
#else
      std::cout << "  Info (read-only): sudo " << command << " --info "
                << quoteForShell(card.device) << "\n";
#endif
      if(!card.mounts_available)
        std::cout << "  Test: cannot identify the mounted card location.\n";
      else if(card.mounted_volumes.empty())
        std::cout << "  Test: mount the card first.\n";
      else
      {
#ifdef _WIN32
        std::cout << "  Test (temporary 64 MiB file): " << command
#else
        std::cout << "  Test (temporary 64 MiB file): sudo " << command
#endif
                  << " --test " << quoteForShell(card.device) << "\n";
        if(card.mounted_volumes.size() > 1)
          std::cout << "  Multiple locations found; the test uses the first.\n";
      }
    }
  }
  std::cout << "\nSome card readers do not identify their media as SD and may not appear.\n"
            << "Verify PATH and back up your data before formatting.\n";
  return 0;
}
