// SPDX-License-Identifier: MIT

#include "types.h"
#include "blockdev.h"

#if defined(_WIN32)
#include <windows.h>
#include <winioctl.h>

int BlockDev::open(const char* const path, const bool) noexcept
{
  std::string full_path = path;
  if(full_path.rfind("\\\\.\\", 0) != 0)
    full_path = "\\\\.\\" + full_path;

  m_handle = CreateFileA(full_path.c_str(), GENERIC_READ | GENERIC_WRITE,
                         FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if(m_handle == INVALID_HANDLE_VALUE)
    return static_cast<int>(GetLastError());

  DISK_GEOMETRY_EX geometry{};
  DWORD returned = 0;
  if(!DeviceIoControl(m_handle, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX,
                      nullptr, 0, &geometry, sizeof(geometry), &returned, nullptr))
  {
    const int res = static_cast<int>(GetLastError());
    CloseHandle(m_handle);
    m_handle = INVALID_HANDLE_VALUE;
    return res;
  }

  m_sectors = static_cast<u64>(geometry.DiskSize.QuadPart / m_sectorSize);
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

int BlockDev::eraseAll(bool) const noexcept
{
  DWORD returned = 0;
  if(!DeviceIoControl(m_handle, FSCTL_DISMOUNT_VOLUME,
                      nullptr, 0, nullptr, 0, &returned, nullptr))
    return static_cast<int>(GetLastError());
  return 0;
}

void BlockDev::close() noexcept
{
  if(m_handle != INVALID_HANDLE_VALUE)
  {
    if(m_dirty)
      FlushFileBuffers(m_handle);
    CloseHandle(m_handle);
    m_handle = INVALID_HANDLE_VALUE;
  }
  m_dirty = false;
  m_sectors = 0;
}
#endif
