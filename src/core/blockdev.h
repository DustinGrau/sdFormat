#pragma once

// SPDX-License-Identifier: MIT
// Copyright (c) 2023 profi200

#include "types.h"

#if defined(_WIN32)
#include <string>
#include <windows.h>
#elif defined(__APPLE__)
class MacDiskGuard;
#endif



class BlockDev
{
	static constexpr u32 m_sectorSize = 512;
	bool m_dirty;
	u32 m_deviceSectorSize;
#if defined(_WIN32)
	HANDLE m_handle = INVALID_HANDLE_VALUE;
	std::string pDrvPath;
#else
	int m_fd;
#if defined(__APPLE__)
	MacDiskGuard* m_guard = nullptr;
#endif
#endif
	u64 m_sectors;


	BlockDev(const BlockDev&) noexcept = delete; // Copy
	BlockDev(BlockDev&&) noexcept = delete;      // Move

	BlockDev& operator =(const BlockDev&) noexcept = delete; // Copy
	BlockDev& operator =(BlockDev&&) noexcept = delete;      // Move


public:
	BlockDev(void) noexcept : m_dirty(false), m_deviceSectorSize(m_sectorSize),
#if defined(_WIN32)
		m_sectors(0) {}
#else
		m_fd(-1), m_sectors(0) {}
#endif
	~BlockDev(void) noexcept
	{
#if defined(_WIN32)
		if(m_handle != INVALID_HANDLE_VALUE) close();
#else
		if(m_fd != -1) close();
#endif
	}

	/**
	 * @brief      Opens the block device.
	 *
	 * @param[in]  path  The path.
	 * @param[in]  rw    When true open device in read + write mode.
	 * @param[in]  expectedMediaId  macOS I/O Registry identity, or 0 if not specified.
	 * @param[in]  unmount  On macOS, unmount the claimed card before opening it.
	 *
	 * @return     Returns 0 on success or errno.
	 */
	int open(const char *const path, const bool rw = false, u64 expectedMediaId = 0,
	         bool unmount = false) noexcept;

	/**
	 * @brief      Returns the sector size in bytes.
	 *
	 * @return     The sector size.
	 */
	static constexpr u32 getSectorSize(void) {return m_sectorSize;}

	/**
	 * @brief      Returns the number of sectors.
	 *
	 * @return     The number of sectors.
	 */
	u64 getSectors(void) const noexcept {return m_sectors;}

	/**
	 * @brief      Returns the device's reported logical sector size.
	 */
	u32 getDeviceSectorSize(void) const noexcept {return m_deviceSectorSize;}

	/**
	 * @brief      Reads sectors from the block device.
	 *
	 * @param      buf     The output buffer.
	 * @param[in]  sector  The start sector.
	 * @param[in]  count   The number of sectors to read.
	 *
	 * @return     Returns 0 on success or errno.
	 */
	int read(void *buf, const u64 sector, const u64 count) const noexcept;

	/**
	 * @brief      Writes sectors to the block device.
	 *
	 * @param[in]  buf     The input buffer.
	 * @param[in]  sector  The start sector.
	 * @param[in]  count   The number of sectors to write.
	 *
	 * @return     Returns 0 on success or errno.
	 */
	int write(const void *buf, const u64 sector, const u64 count) noexcept;

	/**
	 * @brief      Flushes and closes the block device.
	 *
	 * @return     Returns 0 on success or an operating-system error code.
	 */
	int close(void) noexcept;
};
