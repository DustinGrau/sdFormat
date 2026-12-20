// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <limits>
#include <string>
#include <sstream>
#include <utility>
#include <vector>

#include "blockdev.h"
#include "device_info.h"
#include "json.h"

#ifdef __APPLE__
#include <cerrno>
#include <sys/mount.h>
#include <sys/stat.h>
#endif

namespace {

constexpr std::uint64_t io_sector_bytes = 512;
constexpr std::size_t mbr_partition_offset = 446;
constexpr std::size_t mbr_partition_size = 16;

struct Partition
{
  std::size_t number;
  std::uint64_t first_lba;
  std::uint64_t sector_count;
  std::string description;
  std::string type;
};

struct Filesystem
{
  std::string description;
  std::string name;
  std::optional<std::uint64_t> sector_size;
  std::optional<std::uint64_t> cluster_size;
};

const char* filesystem_status(const Filesystem& filesystem)
{
  if(filesystem.name.empty())
    return filesystem.description == "unreadable" ? "unreadable" : "unrecognized";
  if(filesystem.name == "exFAT" && !filesystem.sector_size)
    return "invalid_metadata";
  return "recognized";
}

std::uint16_t read_u16(const std::uint8_t* data)
{
  return static_cast<std::uint16_t>(data[0]) |
         static_cast<std::uint16_t>(data[1] << 8);
}

std::uint32_t read_u32(const std::uint8_t* data)
{
  return static_cast<std::uint32_t>(data[0]) |
         (static_cast<std::uint32_t>(data[1]) << 8) |
         (static_cast<std::uint32_t>(data[2]) << 16) |
         (static_cast<std::uint32_t>(data[3]) << 24);
}

std::uint64_t read_u64(const std::uint8_t* data)
{
  return static_cast<std::uint64_t>(read_u32(data)) |
         (static_cast<std::uint64_t>(read_u32(data + 4)) << 32);
}

bool read_bytes(const BlockDev& device, std::uint64_t byte_offset,
                std::size_t length, std::vector<std::uint8_t>& output)
{
  const std::uint64_t logical_sector_size = device.getDeviceSectorSize();
  if(logical_sector_size < io_sector_bytes ||
     logical_sector_size % io_sector_bytes != 0)
    return false;

  const std::uint64_t aligned_offset =
      byte_offset - byte_offset % logical_sector_size;
  const std::uint64_t first_sector = aligned_offset / io_sector_bytes;
  const std::size_t leading_bytes =
      static_cast<std::size_t>(byte_offset - aligned_offset);
  if(first_sector >= device.getSectors() ||
     length > (std::numeric_limits<std::size_t>::max)() - leading_bytes ||
     leading_bytes + length >
         (std::numeric_limits<std::uint64_t>::max)() - (logical_sector_size - 1))
    return false;

  const std::uint64_t read_bytes =
      ((leading_bytes + length + logical_sector_size - 1) /
       logical_sector_size) * logical_sector_size;
  const std::uint64_t count = read_bytes / io_sector_bytes;
  if(count > device.getSectors() - first_sector ||
     count > (std::numeric_limits<std::size_t>::max)() / io_sector_bytes)
    return false;

  std::vector<std::uint8_t> sectors(static_cast<std::size_t>(count * io_sector_bytes));
  if(device.read(sectors.data(), first_sector, count) != 0)
    return false;
  output.assign(sectors.begin() + leading_bytes, sectors.begin() + leading_bytes + length);
  return true;
}

const char* mbr_type_name(std::uint8_t type)
{
  switch(type)
  {
    case 0x01: return "FAT12";
    case 0x04:
    case 0x06:
    case 0x0E: return "FAT16";
    case 0x0B:
    case 0x0C: return "FAT32";
    case 0x07: return "NTFS/exFAT or other basic data";
    case 0xEE: return "GPT protective";
    default: return "unknown";
  }
}

Filesystem inspect_filesystem(const BlockDev& device, std::uint64_t first_lba)
{
  const std::uint64_t logical_sector_size = device.getDeviceSectorSize();
  if(logical_sector_size == 0 ||
     first_lba > (std::numeric_limits<std::uint64_t>::max)() / logical_sector_size)
    return {"unreadable", "", {}, {}};

  std::vector<std::uint8_t> boot;
  if(!read_bytes(device, first_lba * logical_sector_size, 2048, boot))
    return {"unreadable", "", {}, {}};

  const auto* data = boot.data();
  const bool boot_signature = boot.size() >= 512 &&
                              data[510] == 0x55 && data[511] == 0xAA;
  if(boot_signature && std::memcmp(data + 3, "EXFAT   ", 8) == 0)
  {
    const unsigned sector_shift = data[108];
    const unsigned cluster_shift = sector_shift + data[109];
    if(sector_shift < 32 && cluster_shift < 63)
    {
      const std::uint64_t cluster_bytes = 1ull << cluster_shift;
      return {"exFAT (cluster size " + std::to_string(cluster_bytes) + " bytes)",
              "exFAT", 1ull << sector_shift, cluster_bytes};
    }
    return {"exFAT (invalid sector/cluster shifts)", "exFAT", {}, {}};
  }
  if(boot_signature && std::memcmp(data + 3, "NTFS    ", 8) == 0)
    return {"NTFS", "NTFS", {}, {}};

  if(boot_signature && boot.size() >= 90)
  {
    const std::uint16_t bytes_per_sector = read_u16(data + 11);
    const std::uint8_t sectors_per_cluster = data[13];
    const char* fat_name = nullptr;
    if(std::memcmp(data + 82, "FAT32   ", 8) == 0)
      fat_name = "FAT32";
    else if(std::memcmp(data + 54, "FAT12   ", 8) == 0)
      fat_name = "FAT12";
    else if(std::memcmp(data + 54, "FAT16   ", 8) == 0)
      fat_name = "FAT16";
    if(fat_name != nullptr)
    {
      const std::uint64_t cluster_bytes =
          static_cast<std::uint64_t>(bytes_per_sector) * sectors_per_cluster;
      return {std::string(fat_name) + " (filesystem sector " +
              std::to_string(bytes_per_sector) + " bytes, cluster " +
              std::to_string(cluster_bytes) + " bytes)",
              fat_name, bytes_per_sector, cluster_bytes};
    }
  }

  if(boot.size() >= 1082 && read_u16(data + 1080) == 0xEF53)
    return {"ext-family (ext2/3/4)", "ext-family", {}, {}};
  return {"unrecognized", "", {}, {}};
}

void print_partition(const BlockDev& device, std::size_t number,
                     const Partition& partition)
{
  const std::uint64_t device_sectors =
      device.getSectors() * io_sector_bytes / device.getDeviceSectorSize();
  std::cout << "  Partition " << number << ": " << partition.description
            << ", start LBA " << partition.first_lba
            << ", sectors " << partition.sector_count;
  if(partition.first_lba <= device_sectors &&
     partition.sector_count <= device_sectors - partition.first_lba)
    std::cout << ", filesystem " << inspect_filesystem(device, partition.first_lba).description;
  else
    std::cout << ", outside reported device capacity";
  std::cout << '\n';
}

bool read_gpt(const BlockDev& device, std::vector<Partition>& partitions)
{
  const std::uint64_t logical_sector_size = device.getDeviceSectorSize();
  std::vector<std::uint8_t> header;
  if(!read_bytes(device, logical_sector_size, 512, header) ||
     std::memcmp(header.data(), "EFI PART", 8) != 0)
    return false;

  const std::uint32_t entry_count = read_u32(header.data() + 80);
  const std::uint32_t entry_size = read_u32(header.data() + 84);
  const std::uint64_t entries_lba = read_u64(header.data() + 72);
  const std::uint32_t header_size = read_u32(header.data() + 12);
  if(header_size < 92 || header_size > header.size() ||
     entry_count > 4096 || entry_size < 128 || entry_size > 4096 ||
     entries_lba > (std::numeric_limits<std::uint64_t>::max)() / logical_sector_size)
    return false;

  std::vector<Partition> gpt_partitions;
  for(std::uint32_t index = 0; index < entry_count; ++index)
  {
    const std::uint64_t entry_offset = static_cast<std::uint64_t>(index) * entry_size;
    if(entries_lba * logical_sector_size >
       (std::numeric_limits<std::uint64_t>::max)() - entry_offset)
      return false;

    std::vector<std::uint8_t> entry;
    if(!read_bytes(device, entries_lba * logical_sector_size + entry_offset,
                   entry_size, entry))
      return false;
    const bool empty = std::all_of(entry.begin(), entry.begin() + 16,
                                   [](std::uint8_t value) { return value == 0; });
    if(empty)
      continue;

    std::ostringstream type;
    type << std::hex << std::setfill('0');
    type << std::setw(8) << read_u32(entry.data()) << '-'
         << std::setw(4) << read_u16(entry.data() + 4) << '-'
         << std::setw(4) << read_u16(entry.data() + 6) << '-';
    for(std::size_t byte = 8; byte < 16; ++byte)
    {
      if(byte == 10)
        type << '-';
      type << std::setw(2) << static_cast<unsigned>(entry[byte]);
    }

    std::string type_name = "GPT type GUID " + type.str();
    const std::uint32_t type_data1 = read_u32(entry.data());
    const std::uint16_t type_data2 = read_u16(entry.data() + 4);
    const std::uint16_t type_data3 = read_u16(entry.data() + 6);
    if(type_data1 == 0xEBD0A0A2 && type_data2 == 0xB9E5 && type_data3 == 0x4433)
      type_name = "GPT Microsoft Basic Data (" + type.str() + ")";
    else if(type_data1 == 0xC12A7328 && type_data2 == 0xF81F && type_data3 == 0x11D2)
      type_name = "GPT EFI System (" + type.str() + ")";

    const std::uint64_t first_lba = read_u64(entry.data() + 32);
    const std::uint64_t last_lba = read_u64(entry.data() + 40);
    if(last_lba < first_lba || last_lba - first_lba == (std::numeric_limits<std::uint64_t>::max)())
      return false;
    gpt_partitions.push_back({static_cast<std::size_t>(index) + 1, first_lba, last_lba - first_lba + 1,
                              type_name, std::move(type_name)});
  }
  partitions.insert(partitions.end(), gpt_partitions.begin(), gpt_partitions.end());
  return true;
}

} // namespace

#ifdef __APPLE__
int resolveMacInfoTarget(const char* path, std::string& target)
{
  struct stat path_info{};
  if(::stat(path, &path_info) == -1)
  {
    const int error = errno;
    std::perror("Unable to inspect the requested path");
    return error;
  }
  target = path;
  if(S_ISDIR(path_info.st_mode))
  {
    struct statfs volume_info{};
    if(::statfs(path, &volume_info) == -1)
    {
      const int error = errno;
      std::perror("Unable to identify the mounted volume");
      return error;
    }
    if(std::strncmp(volume_info.f_mntfromname, "/dev/", 5) != 0)
    {
      std::fprintf(stderr, "Unable to inspect '%s': its mounted volume source '%s' is not a local device.\n",
                   path, volume_info.f_mntfromname);
      return ENOTSUP;
    }

    target = volume_info.f_mntfromname;
    if(::stat(target.c_str(), &path_info) == -1)
    {
      const int error = errno;
      std::fprintf(stderr, "Unable to inspect device '%s': %s\n",
                   target.c_str(), std::strerror(error));
      return error;
    }
  }

  if(S_ISBLK(path_info.st_mode) && target.rfind("/dev/disk", 0) == 0)
  {
    std::string raw_target = target;
    raw_target.insert(5, "r");
    struct stat raw_info{};
    if(::stat(raw_target.c_str(), &raw_info) == -1)
    {
      const int error = errno;
      std::fprintf(stderr, "Unable to inspect raw device '%s': %s\n",
                   raw_target.c_str(), std::strerror(error));
      return error;
    }
    if(!S_ISCHR(raw_info.st_mode) || raw_info.st_rdev != path_info.st_rdev)
    {
      std::fprintf(stderr, "Raw device '%s' does not match '%s'.\n",
                   raw_target.c_str(), target.c_str());
      return ENODEV;
    }
    target = raw_target;
  }
  return 0;
}
#endif

int printDeviceInfo(const char* path, JsonStatus* json)
{
  std::string target = path;
#ifdef __APPLE__
  const int resolve_result = resolveMacInfoTarget(path, target);
  if(resolve_result != 0)
  {
    jsonError(json, "target_resolution_failed", "Unable to identify the requested path; see standard error.");
    return resolve_result;
  }
#endif

  BlockDev device;
  const int open_result = device.open(target.c_str(), false);
  if(open_result != 0)
  {
    jsonError(json, "open_failed", "Unable to open the requested path read-only; see standard error.");
    std::fprintf(stderr, "Unable to open '%s' read-only (error %d).\n",
                 path, open_result);
#ifdef __APPLE__
    if(open_result == EACCES || open_result == EPERM)
      std::fputs("Access may require sudo.\n", stderr);
#endif
    return open_result;
  }
  if(device.getDeviceSectorSize() == 0)
  {
    jsonError(json, "invalid_sector_size", "The device reported an invalid logical sector size.");
    device.close();
    std::fputs("Device reported an invalid logical sector size.\n", stderr);
    return 1;
  }

  const std::uint64_t total_sectors = device.getSectors();
  const std::uint64_t total_bytes = total_sectors * io_sector_bytes;
  if(!json)
    std::cout << "PATH: " << path << "\n"
              << "Capacity: " << total_bytes << " bytes (" << total_sectors
              << " 512-byte sectors)\n"
              << "Logical sector size (reported, or assumed for image files): "
              << device.getDeviceSectorSize() << " bytes\n";

  std::vector<std::uint8_t> mbr;
  if(!read_bytes(device, 0, 512, mbr))
  {
    jsonError(json, "metadata_read_failed", "Unable to read the device's partition metadata.");
    device.close();
    std::fprintf(stderr, "Unable to read the device's partition metadata.\n");
    return 1;
  }

  const Filesystem whole_device_filesystem = inspect_filesystem(device, 0);
  const bool has_whole_device_filesystem =
      !whole_device_filesystem.name.empty();
  std::vector<Partition> partitions;
  bool protective_mbr = false;
  for(std::size_t index = 0; index < (has_whole_device_filesystem ? 0 : 4); ++index)
  {
    const std::uint8_t* entry = mbr.data() + mbr_partition_offset + index * mbr_partition_size;
    const std::uint8_t type = entry[4];
    const std::uint64_t first_lba = read_u32(entry + 8);
    const std::uint64_t count = read_u32(entry + 12);
    if(type == 0 || count == 0)
      continue;
    protective_mbr = protective_mbr || type == 0xEE;
    partitions.push_back({index + 1, first_lba, count,
                          std::string("MBR ") + mbr_type_name(type),
                          mbr_type_name(type)});
  }

  const bool has_mbr_signature = mbr[510] == 0x55 && mbr[511] == 0xAA;
  const bool has_gpt = protective_mbr && read_gpt(device, partitions);
  if(has_gpt)
  {
    if(!json) std::cout << "Partition table: GPT\n";
    partitions.erase(std::remove_if(partitions.begin(), partitions.end(),
                                    [](const Partition& partition) {
                                      return partition.description == "MBR GPT protective";
                                    }),
                     partitions.end());
  }
  else if(!json && has_whole_device_filesystem)
    std::cout << "Partition table: none detected (filesystem directly on device)\n";
  else if(!json && has_mbr_signature)
    std::cout << "Partition table: MBR"
              << (protective_mbr ? " (GPT header not recognized)" : "") << '\n';
  else if(!json)
    std::cout << "Partition table: no recognized MBR/GPT signature\n";

  if(json)
  {
    std::ostringstream out;
    if(protective_mbr && !has_gpt)
      json->warnings.push_back("GPT header not recognized.");
    out << "{\"schema_version\":1,\"command\":\"info\",\"ok\":true,\"device\":";
    jsonString(out, path);
    out << ",\"capacity_bytes\":" << total_bytes
        << ",\"sectors_512_bytes\":" << total_sectors
        << ",\"logical_sector_size_bytes\":" << device.getDeviceSectorSize()
        << ",\"partition_table\":";
    if(has_gpt) jsonString(out, "GPT");
    else if(!has_whole_device_filesystem && has_mbr_signature) jsonString(out, "MBR");
    else out << "null";
    out << ",\"whole_device_filesystem\":";
    if(has_whole_device_filesystem) jsonString(out, whole_device_filesystem.name);
    else out << "null";
    out << ",\"whole_device_filesystem_status\":";
    jsonString(out, filesystem_status(whole_device_filesystem));
    out << ",\"whole_device_filesystem_sector_size_bytes\":";
    if(whole_device_filesystem.sector_size) out << *whole_device_filesystem.sector_size;
    else out << "null";
    out << ",\"whole_device_cluster_size_bytes\":";
    if(whole_device_filesystem.cluster_size) out << *whole_device_filesystem.cluster_size;
    else out << "null";
    out << ",\"partitions\":[";
    const std::uint64_t device_sectors =
        device.getSectors() * io_sector_bytes / device.getDeviceSectorSize();
    for(std::size_t index = 0; index < partitions.size(); ++index)
    {
      const Partition& partition = partitions[index];
      if(index) out << ',';
      out << "{\"number\":" << partition.number << ",\"type\":";
      jsonString(out, partition.type);
      out << ",\"start_lba\":" << partition.first_lba
          << ",\"sector_count\":" << partition.sector_count;
      const bool in_bounds = partition.first_lba <= device_sectors &&
                             partition.sector_count <= device_sectors - partition.first_lba;
      const Filesystem filesystem = in_bounds ? inspect_filesystem(device, partition.first_lba) :
                                                Filesystem{"outside reported device capacity", "", {}, {}};
      out << ",\"filesystem\":";
      if(filesystem.name.empty()) out << "null";
      else jsonString(out, filesystem.name);
      out << ",\"filesystem_status\":";
      jsonString(out, in_bounds ? filesystem_status(filesystem) : "outside_device");
      out << ",\"filesystem_sector_size_bytes\":";
      if(filesystem.sector_size) out << *filesystem.sector_size;
      else out << "null";
      out << ",\"cluster_size_bytes\":";
      if(filesystem.cluster_size) out << *filesystem.cluster_size;
      else out << "null";
      out << '}';
    }
    out << ']';
    jsonWarnings(out, json->warnings);
    out << "}\n";
    std::cout << out.str();
  }
  else if(partitions.empty())
  {
    if(has_whole_device_filesystem)
      std::cout << "Whole-device filesystem: "
                << whole_device_filesystem.description
                << '\n';
    else
      std::cout << "Partitions: none recognized\n";
  }
  else
  {
    std::size_t number = 0;
    for(const Partition& partition : partitions)
    {
      if(has_gpt && partition.description == "MBR GPT protective")
        continue;
      print_partition(device, ++number, partition);
    }
  }

  device.close();
  return 0;
}
