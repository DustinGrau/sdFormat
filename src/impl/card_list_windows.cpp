// SPDX-License-Identifier: MIT

#include <windows.h>
#include <initguid.h>
#include <setupapi.h>
#include <winioctl.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "card_list.h"

namespace {

bool querySdDisk(HANDLE disk, DWORD& number, std::optional<std::uint64_t>& size, bool& is_sd)
{
  STORAGE_PROPERTY_QUERY query{};
  query.PropertyId = StorageDeviceProperty;
  query.QueryType = PropertyStandardQuery;
  alignas(STORAGE_DEVICE_DESCRIPTOR) unsigned char buffer[4096]{};
  DWORD returned = 0;
  if(!DeviceIoControl(disk, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query),
                      buffer, sizeof(buffer), &returned, nullptr))
    return false;
  if(returned < sizeof(STORAGE_DEVICE_DESCRIPTOR))
  {
    SetLastError(ERROR_INVALID_DATA);
    return false;
  }
  const auto* descriptor = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buffer);
  is_sd = descriptor->BusType == BusTypeSd || descriptor->BusType == BusTypeUsb;
  if(!is_sd)
    return true;

  STORAGE_DEVICE_NUMBER device_number{};
  if(!DeviceIoControl(disk, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0,
                      &device_number, sizeof(device_number), &returned, nullptr))
    return false;
  number = device_number.DeviceNumber;
  DISK_GEOMETRY_EX geometry{};
  if(!DeviceIoControl(disk, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0,
                      &geometry, sizeof(geometry), &returned, nullptr))
    std::fprintf(stderr, "Warning: unable to determine the size of PhysicalDrive%lu (error %lu).\n",
                 number, GetLastError());
  else if(geometry.DiskSize.QuadPart <= 0)
    std::fprintf(stderr, "Warning: invalid size for PhysicalDrive%lu.\n", number);
  else
    size = static_cast<std::uint64_t>(geometry.DiskSize.QuadPart);
  return true;
}

} // namespace

int findSdCards(std::vector<SdCard>& cards)
{
  HDEVINFO devices = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_DISK, nullptr, nullptr,
                                           DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
  if(devices == INVALID_HANDLE_VALUE)
  {
    std::fprintf(stderr, "Unable to enumerate disks (error %lu).\n", GetLastError());
    return 1;
  }

  std::vector<std::pair<DWORD, std::size_t>> disk_numbers;
  bool failed = false;
  for(DWORD index = 0;; ++index)
  {
    SP_DEVICE_INTERFACE_DATA interface_data{};
    interface_data.cbSize = sizeof(interface_data);
    if(!SetupDiEnumDeviceInterfaces(devices, nullptr, &GUID_DEVINTERFACE_DISK,
                                     index, &interface_data))
    {
      if(GetLastError() != ERROR_NO_MORE_ITEMS)
      {
        std::fprintf(stderr, "Unable to enumerate disks (error %lu).\n", GetLastError());
        failed = true;
      }
      break;
    }

    DWORD needed = 0;
    SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, nullptr, 0, &needed, nullptr);
    if(GetLastError() != ERROR_INSUFFICIENT_BUFFER || needed == 0)
    {
      std::fprintf(stderr, "Warning: unable to obtain a disk path (error %lu).\n", GetLastError());
      continue;
    }
    std::vector<unsigned char> detail_buffer(needed);
    auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(detail_buffer.data());
    detail->cbSize = sizeof(*detail);
    if(!SetupDiGetDeviceInterfaceDetailW(devices, &interface_data, detail, needed, nullptr, nullptr))
    {
      std::fprintf(stderr, "Warning: unable to obtain a disk path (error %lu).\n", GetLastError());
      continue;
    }
    HANDLE disk = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if(disk == INVALID_HANDLE_VALUE)
    {
      std::fprintf(stderr, "Warning: unable to inspect a disk (error %lu).\n", GetLastError());
      continue;
    }
    DWORD number = 0;
    std::optional<std::uint64_t> size;
    bool is_sd = false;
    const bool queried = querySdDisk(disk, number, size, is_sd);
    const DWORD error = GetLastError();
    CloseHandle(disk);
    if(!queried)
    {
      std::fprintf(stderr, "Warning: unable to identify a disk (error %lu).\n", error);
      continue;
    }
    if(is_sd)
    {
      disk_numbers.emplace_back(number, cards.size());
      cards.push_back({"\\\\.\\PhysicalDrive" + std::to_string(number), size, {}});
    }
  }
  SetupDiDestroyDeviceInfoList(devices);
  if(failed || cards.empty())
    return failed ? 1 : 0;

  const DWORD drives = GetLogicalDrives();
  if(drives == 0)
  {
    std::fprintf(stderr, "Warning: unable to enumerate mounted drives (error %lu).\n", GetLastError());
    for(SdCard& card : cards)
      card.mounts_available = false;
    return 0;
  }
  bool mount_warning = false;
  std::vector<std::tuple<std::size_t, DWORD, std::string>> locations;
  for(unsigned index = 0; index < 26; ++index)
  {
    if((drives & (1UL << index)) == 0)
      continue;
    wchar_t root[] = L"A:\\";
    root[0] = static_cast<wchar_t>(L'A' + index);
    const UINT type = GetDriveTypeW(root);
    if(type != DRIVE_FIXED && type != DRIVE_REMOVABLE)
      continue;
    wchar_t volume[] = L"\\\\.\\A:";
    volume[4] = root[0];
    HANDLE handle = CreateFileW(volume, 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, 0, nullptr);
    if(handle == INVALID_HANDLE_VALUE)
    {
      mount_warning = true;
      continue;
    }
    STORAGE_DEVICE_NUMBER device_number{};
    DWORD returned = 0;
    const bool queried = DeviceIoControl(handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0,
                                         &device_number, sizeof(device_number), &returned,
                                         nullptr) != 0;
    CloseHandle(handle);
    if(!queried)
    {
      mount_warning = true;
      continue;
    }
    if(device_number.DeviceType != FILE_DEVICE_DISK)
      continue;
    for(const auto& disk : disk_numbers)
      if(disk.first == device_number.DeviceNumber)
      {
        const DWORD partition = device_number.PartitionNumber == static_cast<DWORD>(-1)
                                    ? 0 : device_number.PartitionNumber;
        locations.emplace_back(disk.second, partition,
                               std::string(1, static_cast<char>('A' + index)) + ":\\");
      }
  }
  std::sort(locations.begin(), locations.end());
  for(const auto& location : locations)
    cards[std::get<0>(location)].mounted_volumes.push_back(std::get<2>(location));
  if(mount_warning)
  {
    std::fputs("Warning: some mounted drives could not be identified.\n", stderr);
    for(SdCard& card : cards)
      card.mounts_available = false;
  }
  return 0;
}
