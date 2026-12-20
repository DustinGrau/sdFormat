// SPDX-License-Identifier: MIT
#pragma once

#include <DiskArbitration/DiskArbitration.h>
#include <dispatch/dispatch.h>
#include <cstdint>

class MacDiskGuard
{
public:
  MacDiskGuard() = default;
  MacDiskGuard(const MacDiskGuard&) = delete;
  MacDiskGuard& operator=(const MacDiskGuard&) = delete;
  ~MacDiskGuard();

  int claim(const char* path, std::uint64_t expected_id);
  int unmount();
  bool matchesCurrentMedia() const;

private:
  static void claimed(DADiskRef, DADissenterRef, void*);
  static DADissenterRef releaseRequested(DADiskRef, void*);
  static DADissenterRef mountRequested(DADiskRef, void*);

  DASessionRef session = nullptr;
  DADiskRef disk = nullptr;
  dispatch_queue_t queue = nullptr;
  dispatch_semaphore_t completed = nullptr;
  DAReturn claim_status = kDAReturnError;
  std::uint64_t media_id = 0;
  bool is_claimed = false;
};
