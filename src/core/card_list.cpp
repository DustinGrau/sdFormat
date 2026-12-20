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

std::string quoteForShell(const std::string& value)
{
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

int printSdCards(const char* executable)
{
  std::vector<SdCard> cards;
  const int result = findSdCards(cards);
  if(result != 0)
    return result;

  if(cards.empty())
    std::cout << "No SD cards positively identified.\n";
  else
  {
#ifdef _WIN32
    const std::string command = "& " + quoteForShell(executable);
#else
    const std::string command = quoteForShell(executable);
#endif
    std::sort(cards.begin(), cards.end(), [](const SdCard& a, const SdCard& b) {
      return a.device < b.device;
    });
    std::cout << "Identified SD cards:\n";
#ifdef _WIN32
    std::cout << "Commands below are for PowerShell.\n";
#endif
    for(const SdCard& card : cards)
    {
      std::cout << "\nCard device (for --info or formatting): " << card.device << "\n"
                << "Size: " << (card.size_bytes ? readableSize(*card.size_bytes) : "unavailable") << "\n";
#ifdef _WIN32
      std::cout << "  Check the card's format (read-only; administrator access may be required):\n"
                << "    " << command << " --info " << quoteForShell(card.device) << "\n";
#else
      std::cout << "  Check the card's format (read-only; sudo grants access to the device):\n"
                << "    sudo " << command << " --info " << quoteForShell(card.device) << "\n";
#endif
      if(card.mounted_volumes.empty() && card.mounts_available)
        std::cout << "Mounted card folders (for --test): none found. "
                     "Make sure the card is mounted.\n";
      else
        for(const std::string& volume : card.mounted_volumes)
        {
          std::cout << "Mounted card folder (for --test): " << volume << "\n"
                    << "  Test speed (needs 256 MiB free; writes and verifies a temporary file,\n"
                    << "  then removes it when finished):\n"
                    << "    " << command << " --test " << quoteForShell(volume) << "\n";
        }
      if(!card.mounts_available)
        std::cout << "Mounted card folders (for --test): unavailable or incomplete\n";
    }
  }
  std::cout << "\nSome card readers do not identify their media as SD and may not appear.\n"
            << "Verify the device and back up your data before formatting.\n";
  return 0;
}
