// SPDX-License-Identifier: MIT

#define _DARWIN_C_SOURCE
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/disk.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <memory>
#include <string>
#include <vector>

#include "types.h"
#include "blockdev.h"
#include "card_list.h"
#include "mac_disk_guard.h"

int BlockDev::open(const char* const path, const bool rw, const u64 expectedMediaId, const bool unmount) noexcept
{
  if(!rw && (expectedMediaId != 0 || unmount)) return EINVAL;
  std::unique_ptr<MacDiskGuard> guard;
  if(rw)
  {
    try
    {
      const std::string name(path);
      if(name.rfind("/dev/disk", 0) != 0 || name.size() == 9 ||
         name.find_first_not_of("0123456789", 9) != std::string::npos)
      {
        std::fputs("Formatting requires a whole-card path from --list.\n", stderr);
        return EINVAL;
      }
      guard = std::make_unique<MacDiskGuard>();
      const int claim_result = guard->claim(path, expectedMediaId);
      if(claim_result != 0)
      {
        std::fprintf(stderr, "Unable to claim the selected card (error %d).\n", claim_result);
        return claim_result;
      }
      const auto verify = [&](bool require_unmounted) {
        std::vector<SdCard> cards;
        const int list_result = findSdCards(cards);
        if(list_result != 0) return list_result;
        for(const SdCard& card : cards)
          if(card.device == name)
          {
            if(!card.mounts_available || (require_unmounted && !card.mounted_volumes.empty()))
            {
              std::fputs("Card is mounted or its mount status is unavailable; formatting stopped.\n", stderr);
              return EBUSY;
            }
            if(guard->matchesCurrentMedia()) return 0;
            break;
          }
        std::fputs("The selected SD card is no longer available; formatting stopped.\n", stderr);
        return ENODEV;
      };
      int verify_result = verify(!unmount);
      if(verify_result != 0) return verify_result;
      if(unmount)
      {
        std::fputs("Unmounting the card...\n", stderr);
        const int unmount_result = guard->unmount();
        if(unmount_result != 0) return unmount_result;
        verify_result = verify(true);
        if(verify_result != 0) return verify_result;
      }
    }
    catch(const std::exception& error)
    {
      std::fprintf(stderr, "Unable to check the selected card: %s\n", error.what());
      return ENOMEM;
    }
  }
  const int fd = ::open(path, rw ? (O_RDWR | O_EXCL | O_NOFOLLOW) : O_RDONLY);
  if(fd == -1)
  {
    const int res = errno;
    std::perror("Failed to open path");
    if(rw && res == EBUSY)
      std::fputs("The card may be in use. Close files on it and run "
                 "'diskutil unmountDisk PATH' with the card PATH, then try again.\n", stderr);
    return res;
  }

  if(rw)
  {
    struct stat info{};
    if(fstat(fd, &info) == -1)
    {
      const int error = errno;
      std::perror("Unable to inspect the opened card");
      ::close(fd);
      return error;
    }
    if(!S_ISBLK(info.st_mode))
    {
      std::fputs("The selected path is not a block device.\n", stderr);
      ::close(fd);
      return EINVAL;
    }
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
  if(rw && (sector_size != m_sectorSize || !guard->matchesCurrentMedia()))
  {
    ::close(fd);
    std::fputs("Card changed or its sector size is unsupported; formatting stopped.\n", stderr);
    return EINVAL;
  }

  m_fd = fd;
  m_sectors = size * sector_size / m_sectorSize;
  m_deviceSectorSize = sector_size;
  m_guard = guard.release();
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
  delete m_guard;
  m_guard = nullptr;
  return result;
}
