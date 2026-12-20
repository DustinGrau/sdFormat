// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cctype>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "card_list_linux.h"

namespace {

bool cardName(const std::string& name)
{
  return name.size() > 6 && name.compare(0, 6, "mmcblk") == 0 &&
      std::all_of(name.begin() + 6, name.end(), [](unsigned char c) {
        return std::isdigit(c) != 0;
      });
}

std::string unescapeMountField(const std::string& field)
{
  std::string result;
  for(std::size_t i = 0; i < field.size(); ++i)
  {
    if(field[i] == '\\' && i + 3 < field.size() &&
       field[i + 1] >= '0' && field[i + 1] <= '7' &&
       field[i + 2] >= '0' && field[i + 2] <= '7' &&
       field[i + 3] >= '0' && field[i + 3] <= '7')
    {
      result += static_cast<char>((field[i + 1] - '0') * 64 +
                                  (field[i + 2] - '0') * 8 + field[i + 3] - '0');
      i += 3;
    }
    else
      result += field[i];
  }
  return result;
}

bool isCardVolume(const std::string& source, const std::string& device)
{
  if(source == device)
    return true;
  const std::string prefix = device + "p";
  return source.size() > prefix.size() && source.compare(0, prefix.size(), prefix) == 0 &&
      std::all_of(source.begin() + prefix.size(), source.end(), [](unsigned char c) {
        return std::isdigit(c) != 0;
      });
}

} // namespace

int findSdCardsLinux(const std::filesystem::path& block_devices,
                     const std::filesystem::path& mount_table,
                     std::vector<SdCard>& cards)
{
  std::error_code error;
  std::filesystem::directory_iterator entries(block_devices, error);
  if(error)
  {
    std::cerr << "Unable to enumerate block devices: " << error.message() << "\n";
    return 1;
  }
  for(const auto& entry : entries)
  {
    const std::string name = entry.path().filename().string();
    if(!cardName(name))
      continue;

    std::ifstream type_file(entry.path() / "device/type");
    std::string type;
    if(!(type_file >> type))
    {
      std::cerr << "Warning: unable to identify device /dev/" << name << ".\n";
      continue;
    }
    if(type != "SD")
      continue;

    std::ifstream size_file(entry.path() / "size");
    std::uint64_t sectors = 0;
    if(!(size_file >> sectors) || sectors > (std::numeric_limits<std::uint64_t>::max)() / 512)
    {
      std::cerr << "Warning: unable to determine the size of /dev/" << name << ".\n";
      cards.push_back({"/dev/" + name, std::nullopt, {}});
    }
    else
      cards.push_back({"/dev/" + name, sectors * 512, {}});
  }

  std::ifstream mounts(mount_table);
  if(!mounts)
  {
    std::cerr << "Warning: unable to read mounted volumes.\n";
    for(SdCard& card : cards)
      card.mounts_available = false;
    return 0;
  }
  std::string line;
  std::vector<std::vector<std::pair<std::uint64_t, std::string>>> locations(cards.size());
  while(std::getline(mounts, line))
  {
    std::istringstream fields(line);
    std::string source;
    std::string mount;
    if(!(fields >> source >> mount))
    {
      std::cerr << "Warning: unable to parse mounted volumes.\n";
      for(SdCard& card : cards)
        card.mounts_available = false;
      return 0;
    }
    source = unescapeMountField(source);
    mount = unescapeMountField(mount);
    for(std::size_t index = 0; index < cards.size(); ++index)
    {
      SdCard& card = cards[index];
      if(!isCardVolume(source, card.device))
        continue;
      std::uint64_t partition = 0;
      if(source != card.device)
      {
        const char* first = source.data() + card.device.size() + 1;
        const char* last = source.data() + source.size();
        const auto parsed = std::from_chars(first, last, partition);
        if(parsed.ec != std::errc{} || parsed.ptr != last)
        {
          std::cerr << "Warning: unable to identify the order of mounted locations for "
                    << card.device << ".\n";
          card.mounts_available = false;
          continue;
        }
      }
      locations[index].emplace_back(partition, mount);
    }
  }
  if(mounts.bad())
  {
    std::cerr << "Warning: unable to read mounted volumes.\n";
    for(SdCard& card : cards)
      card.mounts_available = false;
  }
  for(std::size_t index = 0; index < cards.size(); ++index)
  {
    std::sort(locations[index].begin(), locations[index].end());
    for(const auto& location : locations[index])
      cards[index].mounted_volumes.push_back(location.second);
  }
  return 0;
}

int findSdCards(std::vector<SdCard>& cards)
{
  return findSdCardsLinux("/sys/class/block", "/proc/self/mounts", cards);
}
