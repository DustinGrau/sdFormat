// SPDX-License-Identifier: MIT

#define _DARWIN_C_SOURCE
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "types.h"
#include "blockdev.h"

int BlockDev::open(const char* const path, const bool rw) noexcept
{
  const int fd = ::open(path, rw ? (O_RDWR | O_EXCL) : O_RDONLY);
  if(fd == -1)
  {
    const int res = errno;
    std::perror("Failed to open path");
    if(rw && res == EBUSY)
      std::fputs("The card may be in use. Close files on it and run "
                 "'diskutil unmountDisk PATH' with the card PATH, then try again.\n", stderr);
    return res;
  }

  uint64_t size = 0;
  if(ioctl(fd, DKIOCGETBLOCKCOUNT, &size) == -1)
  {
    struct stat file_stat{};
    if(rw || fstat(fd, &file_stat) == -1 || !S_ISREG(file_stat.st_mode))
    {
      const int res = errno;
      ::close(fd);
      return res;
    }
    m_fd = fd;
    m_sectors = static_cast<u64>(file_stat.st_size) / m_sectorSize;
    m_deviceSectorSize = m_sectorSize;
    return 0;
  }

  uint32_t sector_size = m_sectorSize;
  if(ioctl(fd, DKIOCGETBLOCKSIZE, &sector_size) == -1)
  {
    const int res = errno;
    ::close(fd);
    return res;
  }
  if(sector_size == 0)
  {
    ::close(fd);
    return EINVAL;
  }

  m_fd = fd;
  m_sectors = size * sector_size / m_sectorSize;
  m_deviceSectorSize = sector_size;
  return 0;
}

int BlockDev::read(void* buf, u64 sector, u64 count) const noexcept
{
  u64 remaining = count * m_sectorSize;
  u8* output = reinterpret_cast<u8*>(buf);
  off_t offset = static_cast<off_t>(sector * m_sectorSize);
  while(remaining > 0)
  {
    const ssize_t n = ::pread(m_fd, output, remaining, offset);
    if(n <= 0)
      return n == 0 ? EIO : errno;
    output += n;
    offset += n;
    remaining -= static_cast<u64>(n);
  }
  return 0;
}

int BlockDev::write(const void* buf, u64 sector, u64 count) noexcept
{
  m_dirty = true;
  u64 remaining = count * m_sectorSize;
  const u8* input = reinterpret_cast<const u8*>(buf);
  off_t offset = static_cast<off_t>(sector * m_sectorSize);
  while(remaining > 0)
  {
    const ssize_t n = ::pwrite(m_fd, input, remaining, offset);
    if(n <= 0)
      return n == 0 ? EIO : errno;
    input += n;
    offset += n;
    remaining -= static_cast<u64>(n);
  }
  return 0;
}

int BlockDev::close() noexcept
{
  if(m_fd == -1)
    return 0;
  int result = 0;
  if(m_dirty && fsync(m_fd) == -1)
  {
    result = errno;
    std::perror("Failed to flush path");
  }
  if(::close(m_fd) == -1)
  {
    const int error = errno;
    std::perror("Failed to close path");
    if(result == 0) result = error;
  }
  m_dirty = false;
  m_fd = -1;
  m_sectors = 0;
  m_deviceSectorSize = m_sectorSize;
  return result;
}
