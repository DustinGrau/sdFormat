#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "device_info.h"
#include "json.h"

#ifdef __APPLE__
#include <cerrno>
#include <sys/mount.h>
#include <sys/stat.h>
#endif

static void write_u16(std::vector<unsigned char>& image, std::size_t offset,
                      unsigned value)
{
  image[offset] = static_cast<unsigned char>(value);
  image[offset + 1] = static_cast<unsigned char>(value >> 8);
}

static void write_u32(std::vector<unsigned char>& image, std::size_t offset,
                      unsigned value)
{
  for(unsigned byte = 0; byte < 4; ++byte)
    image[offset + byte] = static_cast<unsigned char>(value >> (byte * 8));
}

int main()
{
  constexpr std::size_t image_size = 1024 * 1024;
  std::vector<unsigned char> image(image_size, 0);

  const std::size_t partition_entry = 446 + 16;
  image[partition_entry + 4] = 0x06;
  write_u32(image, partition_entry + 8, 1);
  write_u32(image, partition_entry + 12, 128);
  image[510] = 0x55;
  image[511] = 0xAA;

  const std::size_t boot_sector = 512;
  write_u16(image, boot_sector + 11, 512);
  image[boot_sector + 13] = 8;
  write_u16(image, boot_sector + 14, 1);
  image[boot_sector + 16] = 2;
  std::memcpy(image.data() + boot_sector + 54, "FAT16   ", 8);
  image[boot_sector + 510] = 0x55;
  image[boot_sector + 511] = 0xAA;

  const auto nonce = std::chrono::high_resolution_clock::now().time_since_epoch().count();
  const auto path = std::filesystem::temp_directory_path() /
                    ("sdformat-info-" + std::to_string(nonce) + ".img");
  {
    std::ofstream file(path, std::ios::binary);
    if(!file || !file.write(reinterpret_cast<const char*>(image.data()), image.size()))
      return 1;
  }

#ifdef __APPLE__
  std::string target;
  if(resolveMacInfoTarget(path.string().c_str(), target) != 0 || target != path.string())
  {
    std::cerr << "A regular image file was not preserved as the inspection target.\n";
    return 1;
  }

  const auto dir = path.parent_path();
  struct statfs volume_info{};
  if(::statfs(dir.c_str(), &volume_info) != 0)
  {
    std::perror("Could not inspect test directory mount");
    return 1;
  }
  const int resolve_result = resolveMacInfoTarget(dir.string().c_str(), target);
  std::string expected_target = volume_info.f_mntfromname;
  if(expected_target.rfind("/dev/disk", 0) == 0)
  {
    struct stat device_info{};
    if(::stat(expected_target.c_str(), &device_info) != 0)
    {
      std::perror("Could not inspect test directory device");
      return 1;
    }
    if(S_ISBLK(device_info.st_mode))
      expected_target.insert(5, "r");
  }
  if((std::strncmp(volume_info.f_mntfromname, "/dev/", 5) == 0 &&
      (resolve_result != 0 || target != expected_target)) ||
     (std::strncmp(volume_info.f_mntfromname, "/dev/", 5) != 0 && resolve_result != ENOTSUP))
  {
    std::cerr << "Mounted directory did not resolve to its device source.\n";
    return 1;
  }
  if(std::strncmp(volume_info.f_mntfromname, "/dev/", 5) == 0 &&
     (resolveMacInfoTarget(volume_info.f_mntfromname, target) != 0 ||
      target != expected_target ||
      resolveMacInfoTarget(expected_target.c_str(), target) != 0 ||
      target != expected_target))
  {
    std::cerr << "Device paths did not resolve to the expected inspection target.\n";
    return 1;
  }
#endif

  std::ostringstream report;
  std::streambuf* previous_output = std::cout.rdbuf(report.rdbuf());
  const int result = printDeviceInfo(path.string().c_str());
  const std::string text = report.str();
  report.str("");
  report.clear();
  JsonStatus json;
  const int json_result = printDeviceInfo(path.string().c_str(), &json);
  const std::string json_output = report.str();
  std::cout.rdbuf(previous_output);

  bool unchanged = false;
  {
    std::ifstream file(path, std::ios::binary);
    std::vector<unsigned char> after(image_size);
    unchanged = file && static_cast<bool>(
        file.read(reinterpret_cast<char*>(after.data()), after.size())) && after == image;
  }
  std::error_code remove_error;
  std::filesystem::remove(path, remove_error);

  if(result != 0 || !unchanged ||
     text.find("PATH: " + path.string()) == std::string::npos ||
     text.find("Partition table: MBR") == std::string::npos ||
     text.find("MBR FAT16") == std::string::npos ||
     text.find("filesystem FAT16") == std::string::npos ||
     text.find("cluster 4096 bytes") == std::string::npos ||
     json_result != 0 ||
     json_output.find("\"command\":\"info\",\"ok\":true") == std::string::npos ||
     json_output.find("\"partition_table\":\"MBR\"") == std::string::npos ||
     json_output.find("\"number\":2,\"type\":\"FAT16\",\"start_lba\":1,\"sector_count\":128") == std::string::npos ||
     json_output.find("\"filesystem\":\"FAT16\"") == std::string::npos ||
     json_output.find("\"cluster_size_bytes\":4096") == std::string::npos ||
     json_output.find("Partition table:") != std::string::npos)
  {
    std::cerr << "Device information output or read-only behavior was unexpected:\n"
              << text;
    return 1;
  }
  return remove_error ? 1 : 0;
}
