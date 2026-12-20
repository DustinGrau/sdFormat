#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "card_list_linux.h"

int main()
{
  const auto nonce = std::chrono::high_resolution_clock::now().time_since_epoch().count();
  const auto root = std::filesystem::temp_directory_path() /
                    ("sdformat-cards-" + std::to_string(nonce));
  const auto block = root / "block";
  const auto mounts = root / "mounts";
  std::error_code error;
  if(!std::filesystem::create_directory(root, error))
  {
    std::cerr << "Unable to create card listing fixture: " << error.message() << "\n";
    return 1;
  }
  for(const char* name : {"mmcblk0", "mmcblk1", "sda"})
  {
    std::filesystem::create_directories(block / name / "device", error);
    if(error)
    {
      std::cerr << "Unable to create card listing fixture: " << error.message() << "\n";
      return 1;
    }
  }
  const auto write = [](const std::filesystem::path& path, const char* text) {
    std::ofstream file(path);
    return file && static_cast<bool>(file << text);
  };
  const bool written =
      write(block / "mmcblk0/device/type", "SD\n") &&
      write(block / "mmcblk0/size", "2048\n") &&
      write(block / "mmcblk1/device/type", "MMC\n") &&
      write(block / "sda/device/type", "SD\n") &&
      write(mounts, "/dev/mmcblk0p10 /mnt/Ten vfat rw 0 0\n"
                    "/dev/mmcblk0p2 /mnt/Two vfat rw 0 0\n"
                    "/dev/mmcblk0p1 /mnt/My\\040Card vfat rw 0 0\n"
                    "/dev/mmcblk1p1 /mnt/internal ext4 rw 0 0\n"
                    "/dev/mmcblk0p1x /mnt/not-a-partition vfat rw 0 0\n");
  std::vector<SdCard> cards;
  const bool listed = written && findSdCardsLinux(block, mounts, cards) == 0 &&
      cards.size() == 1 && cards[0].device == "/dev/mmcblk0" &&
      cards[0].size_bytes == 2048 * 512 &&
      cards[0].mounted_volumes == std::vector<std::string>{"/mnt/My Card", "/mnt/Two", "/mnt/Ten"};

  std::filesystem::remove(block / "mmcblk0/size", error);
  cards.clear();
  const bool reported_error = !error && findSdCardsLinux(block, mounts, cards) == 0 &&
      cards.size() == 1 && !cards[0].size_bytes;
  std::filesystem::remove_all(root, error);
  if(!listed || !reported_error || error)
  {
    std::cerr << "SD detection, mount matching, or error reporting failed.\n";
    return 1;
  }
  return 0;
}
