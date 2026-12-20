// SPDX-License-Identifier: MIT
// Copyright (c) 2023 profi200

#define _FILE_OFFSET_BITS 64
#include <cstdio>
#include <cstring>
#include <errno.h>
#include <fcntl.h>     // open()...
#include <linux/fs.h>  // BLKGETSIZE64...
#include <sys/ioctl.h> // ioctl()...
#include <sys/stat.h>  // S_IRUSR, S_IWUSR...
#include <unistd.h>    // write(), close()...
#include <limits.h>
#include "types.h"
#include "blockdev.h"


//#define REDIRECT_FOR_DEBUG (1)



static int checkDevice(const char *const path)
{
	int res = EINVAL; // By default assume the given path is not a suitable device.
	for(const char *p = path; *p != '\0'; ++p)
	{
		const char c = *p;
		if(!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
		     (c >= '0' && c <= '9') || c == '/' || c == '_' ||
		     c == '-' || c == '.'))
			return EINVAL;
	}

	char cmd[PATH_MAX + 96] = "/usr/bin/lsblk -dnr -oTYPE,HOTPLUG,PHY-SEC -- ";
	const size_t prefixSize = strlen(cmd);
	if(strlen(path) >= sizeof(cmd) - prefixSize)
		return EINVAL;
	strcpy(cmd + prefixSize, path);
	FILE *const p = ::popen(cmd, "r");
	if(p == nullptr)
	{
		res = errno;
		perror("Failed to call lsblk");
		return res;
	}

	char line[16];
	line[sizeof(line) - 1] = '\0';
	if(fgets(line, sizeof(line), p) == nullptr)
	{
		::pclose(p);
		return res;
	}

	if(strcmp(line, "disk 1 512\n") == 0 || strcmp(line, "loop 0 512\n") == 0)
		res = 0;

	const int pres = ::pclose(p);
	if(pres == -1)     res = errno;  // pclose() error.
	else if(pres != 0) res = EINVAL; // lsblk error.

	return res;
}

int BlockDev::open(const char *const path, const bool rw, const u64 expectedMediaId, const bool unmount) noexcept
{
	if(expectedMediaId != 0 || unmount) return EINVAL;
	int res = 0;
	int fd = -1;
	do
	{
		if(rw)
		{
			res = checkDevice(path);
			errno = res; // For perror() at the end.
			if(res == EINVAL)
			{
				fputs("Error: Not a suitable block device.\n", stderr);
				break;
			}
			else if(res != 0)
				break;
		}

		// Note: There is no reliable way of locking block device files so we don't and hope nothing explodes.
		//       flock() only works between processes using it.
		// Under Linux opening a mounted block device with O_EXCL will fail with EBUSY.
		fd = ::open(path, rw ? (O_RDWR | O_EXCL) : O_RDONLY);
		if(fd == -1)
		{
			res = errno;
			if(res == EBUSY)
			{
				fputs("Error: Device is mounted.\n", stderr);
			}
			break;
		}

		struct stat fileStat{};
		if(fstat(fd, &fileStat) == -1)
		{
			res = errno;
			break;
		}

		u64 diskSize;
		int logicalSectorSize = m_sectorSize;
		if(S_ISREG(fileStat.st_mode) && !rw)
			diskSize = static_cast<u64>(fileStat.st_size);
		else if(S_ISBLK(fileStat.st_mode))
		{
			if(ioctl(fd, BLKGETSIZE64, &diskSize) == -1 ||
			   ioctl(fd, BLKSSZGET, &logicalSectorSize) == -1)
			{
				res = errno;
				break;
			}
		}
		else
		{
			res = EINVAL;
			break;
		}
		if(logicalSectorSize <= 0)
		{
			res = EINVAL;
			break;
		}

#ifdef REDIRECT_FOR_DEBUG
		while(::close(fd) == -1 && errno == EINTR);

		// Create file with -rw-rw-rw- permissions.
		fd = ::open("./sdFormatLinux_dump.bin", O_RDWR | O_CREAT, S_IRUSR | S_IWUSR | S_IRGRP | S_IWGRP | S_IROTH | S_IWOTH);
		if(fd == -1)
		{
			res = errno;
			break;
		}
#endif

		m_fd = fd;
		m_sectors = diskSize / m_sectorSize;
		m_deviceSectorSize = static_cast<u32>(logicalSectorSize);
	} while(0);

	if(res != 0)
	{
		perror("Failed to open path");
		if(fd != -1) ::close(fd);
	}
	return res;
}

int BlockDev::read(void *buf, const u64 sector, const u64 count) const noexcept
{
	int res = 0;
	const int fd = m_fd;
	off_t offset = sector * m_sectorSize;
	u64 totSize = count * m_sectorSize;
	u8 *_buf = reinterpret_cast<u8*>(buf);
	while(totSize > 0)
	{
		// Limit of 1 GiB chunks.
		const size_t blkSize = (totSize > 0x40000000 ? 0x40000000 : totSize);
		const ssize_t _read = ::pread(fd, _buf, blkSize, offset);
		if(_read <= 0)
		{
			res = _read == 0 ? EIO : errno;
			break;
		}

		_buf += _read;
		offset += _read;
		totSize -= _read;
	}

	if(res != 0) perror("Failed to read from block device");
	return res;
}

int BlockDev::write(const void *buf, const u64 sector, const u64 count) noexcept
{
#ifdef REDIRECT_FOR_DEBUG
	// Limit to 1 GiB in case we screw up in debug mode.
	if(sector > ~count || sector + count > 0x40000000) return EINVAL;
#endif

	// Mark as dirty since we are about to write data.
	m_dirty = true;

	int res = 0;
	const int fd = m_fd;
	off_t offset = sector * m_sectorSize;
	u64 totSize = count * m_sectorSize;
	const u8 *_buf = reinterpret_cast<const u8*>(buf);
	while(totSize > 0)
	{
		// Limit of 1 GiB chunks.
		const size_t blkSize = (totSize > 0x40000000 ? 0x40000000 : totSize);
		const ssize_t written = ::pwrite(fd, _buf, blkSize, offset);
		if(written == -1)
		{
			res = errno;
			break;
		}

		_buf += written;
		offset += written;
		totSize -= written;
	}

	if(res != 0) perror("Failed to write to block device");
	return res;
}

int BlockDev::close(void) noexcept
{
	const int fd = m_fd;
	if(fd == -1) return 0;
	int res = 0;
	if(m_dirty)
	{
		if(fsync(fd) == -1)
		{
			res = errno;
			perror("Failed to flush path");
		}
		if(ioctl(fd, BLKRRPART) == -1)
			perror("Warning: Failed to refresh partitions");
	}

	if(::close(fd) == -1)
	{
		const int closeRes = errno;
		perror("Failed to close path");
		if(res == 0) res = closeRes;
	}

	m_dirty = false;
	m_fd = -1;
	m_sectors = 0;
	m_deviceSectorSize = m_sectorSize;
	return res;
}
