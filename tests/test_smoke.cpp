#include "types.h"
#include "util.h"

static_assert(util::countLeadingZeros(u8{0}) == 8);
static_assert(util::countLeadingZeros(u8{1}) == 7);
static_assert(util::countLeadingZeros(u64{1} << 63) == 0);
static_assert(util::countTrailingZeros(u32{0}) == 32);
static_assert(util::countTrailingZeros(u16{8}) == 3);
static_assert(util::countTrailingZeros(u64{1} << 63) == 63);
static_assert(util::countLeadingZeros(false) == sizeof(bool) * CHAR_BIT);
static_assert(util::countLeadingZeros(true) == sizeof(bool) * CHAR_BIT - 1);
static_assert(util::countTrailingZeros(false) == sizeof(bool) * CHAR_BIT);
static_assert(util::countTrailingZeros(true) == 0);

int main()
{
  return sizeof(u64) == 8 ? 0 : 1;
}
