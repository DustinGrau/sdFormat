// SPDX-License-Identifier: MIT

#include "types.h"
#include "blockdev.h"
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#include <winioctl.h>

int BlockDev::open(const char* const path, const bool rw, const u64 expectedMediaId, const bool unmount) noexcept
{
  if(expectedMediaId != 0 || unmount) return ERROR_INVALID_PARAMETER;
  std::string full_path = path;
  const bool device_namespace = full_path.rfind("\\\\.\\", 0) == 0 ||
                                full_path.rfind("\\\\?\\", 0) == 0;
  const bool absolute_file_path = full_path.size() >= 3 &&
                                  ((full_path[0] >= 'A' && full_path[0] <= 'Z') ||
                                   (full_path[0] >= 'a' && full_path[0] <= 'z')) &&
                                  full_path[1] == ':' &&
                                  (full_path[2] == '\\' || full_path[2] == '/');
  if(!device_namespace && !(absolute_file_path && !rw))
    full_path = "\\\\.\\" + full_path;

  m_handle = CreateFileA(full_path.c_str(), rw ? (GENERIC_READ | GENERIC_WRITE) : GENERIC_READ,
                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if(m_handle == INVALID_HANDLE_VALUE)
    return static_cast<int>(GetLastError());

  DISK_GEOMETRY_EX geometry{};
  DWORD returned = 0;
  if(!DeviceIoControl(m_handle, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX,
                      nullptr, 0, &geometry, sizeof(geometry), &returned, nullptr))
  {
    LARGE_INTEGER file_size{};
    if(rw)
    {
      const int res = static_cast<int>(GetLastError());
      CloseHandle(m_handle);
      m_handle = INVALID_HANDLE_VALUE;
      return res;
    }
    if(!GetFileSizeEx(m_handle, &file_size))
    {
      const int res = static_cast<int>(GetLastError());
      CloseHandle(m_handle);
      m_handle = INVALID_HANDLE_VALUE;
      return res;
    }
    if(file_size.QuadPart < 0)
    {
      CloseHandle(m_handle);
      m_handle = INVALID_HANDLE_VALUE;
      return ERROR_INVALID_DATA;
    }
    m_sectors = static_cast<u64>(file_size.QuadPart / m_sectorSize);
    m_deviceSectorSize = m_sectorSize;
    return 0;
  }

  if(geometry.Geometry.BytesPerSector == 0)
  {
    CloseHandle(m_handle);
    m_handle = INVALID_HANDLE_VALUE;
    return ERROR_INVALID_DATA;
  }
  m_sectors = static_cast<u64>(geometry.DiskSize.QuadPart / m_sectorSize);
  m_deviceSectorSize = geometry.Geometry.BytesPerSector;
  return 0;
}

int BlockDev::read(void* buf, u64 sector, u64 count) const noexcept
{
  LARGE_INTEGER offset{};
  offset.QuadPart = static_cast<LONGLONG>(sector * m_sectorSize);
  if(!SetFilePointerEx(m_handle, offset, nullptr, FILE_BEGIN))
    return static_cast<int>(GetLastError());

  DWORD bytes = 0;
  const DWORD size = static_cast<DWORD>(count * m_sectorSize);
  if(!ReadFile(m_handle, buf, size, &bytes, nullptr))
    return static_cast<int>(GetLastError());
  return bytes == size ? 0 : ERROR_READ_FAULT;
}

int BlockDev::write(const void* buf, u64 sector, u64 count) noexcept
{
  m_dirty = true;
  LARGE_INTEGER offset{};
  offset.QuadPart = static_cast<LONGLONG>(sector * m_sectorSize);
  if(!SetFilePointerEx(m_handle, offset, nullptr, FILE_BEGIN))
    return static_cast<int>(GetLastError());

  DWORD bytes = 0;
  const DWORD size = static_cast<DWORD>(count * m_sectorSize);
  if(!WriteFile(m_handle, buf, size, &bytes, nullptr))
    return static_cast<int>(GetLastError());
  return bytes == size ? 0 : ERROR_WRITE_FAULT;
}

int BlockDev::close() noexcept
{
  int result = 0;
  if(m_handle != INVALID_HANDLE_VALUE)
  {
    if(m_dirty && !FlushFileBuffers(m_handle))
    {
      result = static_cast<int>(GetLastError());
      std::fprintf(stderr, "Failed to flush path (Windows error %d).\n", result);
    }
    if(!CloseHandle(m_handle))
    {
      const int error = static_cast<int>(GetLastError());
      std::fprintf(stderr, "Failed to close path (Windows error %d).\n", error);
      if(result == 0) result = error;
    }
    m_handle = INVALID_HANDLE_VALUE;
  }
  m_dirty = false;
  m_sectors = 0;
  m_deviceSectorSize = m_sectorSize;
  return result;
}
#endif
