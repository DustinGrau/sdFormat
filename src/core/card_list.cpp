// SPDX-License-Identifier: MIT

#include <algorithm>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <vector>

#include "card_list.h"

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

} // namespace

int printSdCards()
{
  std::vector<SdCard> cards;
  const int result = findSdCards(cards);
  if(result != 0)
    return result;

  if(cards.empty())
    std::cout << "No SD cards positively identified.\n";
  else
  {
    std::sort(cards.begin(), cards.end(), [](const SdCard& a, const SdCard& b) {
      return a.device < b.device;
    });
    std::cout << "Identified SD cards:\n";
    for(const SdCard& card : cards)
    {
      std::cout << "\nWhole-card device: " << card.device << "\n"
                << "Size: " << (card.size_bytes ? readableSize(*card.size_bytes) : "unavailable") << "\n";
      if(card.mounted_volumes.empty() && card.mounts_available)
        std::cout << "Mounted volumes: none found\n";
      else
        for(const std::string& volume : card.mounted_volumes)
          std::cout << "Mounted volume: " << volume << "\n";
      if(!card.mounts_available)
        std::cout << "Mounted volumes: unavailable or incomplete\n";
    }
  }
  std::cout << "\nSome card readers do not identify their media as SD and may not appear.\n"
            << "Verify the device and back up your data before formatting.\n";
  return 0;
}
