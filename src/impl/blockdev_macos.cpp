// SPDX-License-Identifier: MIT

#define _DARWIN_C_SOURCE
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/disk.h>
#include <unistd.h>

#include "types.h"
#include "blockdev.h"

int BlockDev::open(const char* const path, const bool rw) noexcept
{
  const int fd = ::open(path, (rw ? O_RDWR : O_RDONLY) | O_EXCL);
  if(fd == -1)
  {
    std::perror("Failed to open block device");
    return errno;
  }

  uint64_t size = 0;
  if(ioctl(fd, DKIOCGETBLOCKCOUNT, &size) == -1)
  {
    const int res = errno;
    ::close(fd);
    return res;
  }

  m_fd = fd;
  m_sectors = size;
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

int BlockDev::eraseAll(bool) const noexcept
{
  return ioctl(m_fd, DKIOCSYNCHRONIZECACHE) == -1 ? errno : 0;
}

void BlockDev::close() noexcept
{
  if(m_fd == -1)
    return;
  if(m_dirty)
    fsync(m_fd);
  while(::close(m_fd) == -1 && errno == EINTR)
  {}
  m_dirty = false;
  m_fd = -1;
  m_sectors = 0;
}
