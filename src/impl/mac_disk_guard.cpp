// SPDX-License-Identifier: MIT

#include "mac_disk_guard.h"

#include <IOKit/IOKitLib.h>
#include <cerrno>
#include <cstdio>
#include <cstring>

namespace {

bool mediaId(DADiskRef disk, std::uint64_t& id)
{
  io_service_t media = DADiskCopyIOMedia(disk);
  if(media == IO_OBJECT_NULL)
    return false;
  const kern_return_t result = IORegistryEntryGetRegistryEntryID(media, &id);
  IOObjectRelease(media);
  return result == KERN_SUCCESS;
}

void drain(void*) {}

} // namespace

MacDiskGuard::~MacDiskGuard()
{
  if(disk && is_claimed)
    DADiskUnclaim(disk);
  if(session && queue)
  {
    DASessionSetDispatchQueue(session, nullptr);
    dispatch_sync_f(queue, nullptr, drain);
  }
  if(disk) CFRelease(disk);
  if(session) CFRelease(session);
  if(completed) dispatch_release(completed);
  if(queue) dispatch_release(queue);
}

void MacDiskGuard::claimed(DADiskRef, DADissenterRef dissenter, void* context)
{
  auto* guard = static_cast<MacDiskGuard*>(context);
  guard->claim_status = dissenter ? DADissenterGetStatus(dissenter) : kDAReturnSuccess;
  dispatch_semaphore_signal(guard->completed);
}

DADissenterRef MacDiskGuard::releaseRequested(DADiskRef, void*)
{
  return DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("Card formatting in progress"));
}

DADissenterRef MacDiskGuard::mountRequested(DADiskRef candidate, void* context)
{
  const auto* guard = static_cast<MacDiskGuard*>(context);
  DADiskRef whole = DADiskCopyWholeDisk(candidate);
  if(!whole)
    return DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("Cannot identify disk during formatting"));
  std::uint64_t id = 0;
  const bool identified = mediaId(whole, id);
  CFRelease(whole);
  if(!identified || id == guard->media_id)
    return DADissenterCreate(kCFAllocatorDefault, kDAReturnBusy, CFSTR("Card formatting in progress"));
  return nullptr;
}

int MacDiskGuard::claim(const char* path, std::uint64_t expected_id)
{
  session = DASessionCreate(kCFAllocatorDefault);
  if(!session) return ENOMEM;
  disk = DADiskCreateFromBSDName(kCFAllocatorDefault, session, path);
  if(!disk) return ENODEV;
  CFDictionaryRef description = DADiskCopyDescription(disk);
  if(!description) return ENODEV;
  const bool allowed =
      CFDictionaryGetValue(description, kDADiskDescriptionMediaWholeKey) == kCFBooleanTrue &&
      CFDictionaryGetValue(description, kDADiskDescriptionMediaRemovableKey) == kCFBooleanTrue;
  CFRelease(description);
  if(!allowed || !mediaId(disk, media_id))
    return EINVAL;
  if(expected_id && media_id != expected_id)
  {
    std::fputs("The card has changed since it was selected.\n", stderr);
    return ENODEV;
  }
  queue = dispatch_queue_create("sdformat.disk-claim", DISPATCH_QUEUE_SERIAL);
  completed = dispatch_semaphore_create(0);
  if(!queue || !completed) return ENOMEM;
  DARegisterDiskMountApprovalCallback(session, nullptr, mountRequested, this);
  DASessionSetDispatchQueue(session, queue);
  DADiskClaim(disk, kDADiskClaimOptionDefault, releaseRequested, this, claimed, this);
  if(dispatch_semaphore_wait(completed, dispatch_time(DISPATCH_TIME_NOW, 15 * NSEC_PER_SEC)) != 0)
  {
    std::fputs("Timed out while claiming the card.\n", stderr);
    return ETIMEDOUT;
  }
  if(claim_status != kDAReturnSuccess)
  {
    std::fprintf(stderr, "Unable to claim the card (Disk Arbitration error 0x%x).\n",
                 static_cast<unsigned>(claim_status));
    return EBUSY;
  }
  is_claimed = true;
  return 0;
}

bool MacDiskGuard::matchesCurrentMedia() const
{
  const char* name = DADiskGetBSDName(disk);
  if(!name) return false;
  DADiskRef current = DADiskCreateFromBSDName(kCFAllocatorDefault, session, name);
  if(!current) return false;
  std::uint64_t current_id = 0;
  const bool matches = mediaId(current, current_id) && current_id == media_id;
  CFRelease(current);
  return matches;
}

int MacDiskGuard::unmount()
{
  claim_status = kDAReturnError;
  DADiskUnmount(disk, kDADiskUnmountOptionWhole, claimed, this);
  if(dispatch_semaphore_wait(completed, dispatch_time(DISPATCH_TIME_NOW, 60 * NSEC_PER_SEC)) != 0)
  {
    std::fputs("Timed out while unmounting the card.\n", stderr);
    return ETIMEDOUT;
  }
  if(claim_status != kDAReturnSuccess)
  {
    std::fprintf(stderr, "Unable to unmount the card (Disk Arbitration error 0x%x).\n",
                 static_cast<unsigned>(claim_status));
    return EBUSY;
  }
  return 0;
}
