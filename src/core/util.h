#pragma once

// SPDX-License-Identifier: MIT
// Copyright (c) 2023 profi200

#include <climits>
#include <type_traits>


#define BIT(x)            (1u<<(x))
#define BITWIDTHOF(x)     (sizeof(x) * CHAR_BIT)
#define ARRAY_ENTRIES(x)  (sizeof(x) / sizeof(*(x)))


namespace util
{

// Only works for power of 2 alignment. If val is 0 the result is always 0.
template <typename T, typename T2,
	std::enable_if_t<std::is_unsigned_v<T> && std::is_unsigned_v<T2>, int> = 0>
constexpr static inline T alignUp(const T val, const T2 alignment) noexcept
{
	return ((val - 1) | static_cast<T>(alignment - 1)) + 1;
}

// Only works for power of 2 alignment. If val is 0 or <alignment the result is always 0.
template <typename T, typename T2,
	std::enable_if_t<std::is_unsigned_v<T> && std::is_unsigned_v<T2>, int> = 0>
constexpr static inline T alignDown(const T val, const T2 alignment) noexcept
{
	return val & ~static_cast<T>(alignment - 1);
}

// Round up to the next multiple. If val is 0 the result is always 0.
// val + multiple should not be bigger than maximum of T + 1.
template <typename T, typename T2,
	std::enable_if_t<std::is_unsigned_v<T> && std::is_unsigned_v<T2>, int> = 0>
constexpr static inline T roundUp(const T val, const T2 multiple) noexcept
{
	return ((val + (multiple - 1)) / multiple) * multiple;
}

namespace detail
{
// Count leading zeros - constexpr version using compiler builtins for compile-time
template <typename T, std::enable_if_t<std::is_unsigned_v<T>, int> = 0>
constexpr static inline unsigned countLeadingZerosImpl(const T val) noexcept
{
	if(val == 0) return BITWIDTHOF(T);
	
#ifdef _MSC_VER
	// MSVC: Can't use intrinsics in constexpr, so use bitwise fallback
	unsigned shift = BITWIDTHOF(T);
	T mask = T{1} << (BITWIDTHOF(T) - 1);
	while(shift > 0 && !(val & mask)) {
		mask >>= 1;
		--shift;
	}
	return BITWIDTHOF(T) - shift;
#else
	// GCC/Clang: Compiler builtins are constexpr-capable
	if constexpr(sizeof(T) == sizeof(unsigned long long))
		return static_cast<unsigned>(__builtin_clzll(val));
	else if constexpr(sizeof(T) == sizeof(unsigned long))
		return static_cast<unsigned>(__builtin_clzl(val));
	else
		return static_cast<unsigned>(__builtin_clz(val)) - (BITWIDTHOF(unsigned) - BITWIDTHOF(T));
#endif
}

// Count trailing zeros - constexpr version using compiler builtins for compile-time
template <typename T, std::enable_if_t<std::is_unsigned_v<T>, int> = 0>
constexpr static inline unsigned countTrailingZerosImpl(const T val) noexcept
{
	if(val == 0) return BITWIDTHOF(T);
	
#ifdef _MSC_VER
	// MSVC: Can't use intrinsics in constexpr, so use bitwise fallback
	unsigned shift = 0;
	T mask = 1;
	while(shift < BITWIDTHOF(T) && !(val & mask)) {
		mask <<= 1;
		++shift;
	}
	return shift;
#else
	// GCC/Clang: Compiler builtins are constexpr-capable
	if constexpr(sizeof(T) == sizeof(unsigned long long))
		return static_cast<unsigned>(__builtin_ctzll(val));
	else if constexpr(sizeof(T) == sizeof(unsigned long))
		return static_cast<unsigned>(__builtin_ctzl(val));
	else
		return static_cast<unsigned>(__builtin_ctz(val));
#endif
}
}

// Safe count leading zeros.
template <typename T, std::enable_if_t<std::is_unsigned_v<T>, int> = 0>
constexpr static inline unsigned countLeadingZeros(const T val) noexcept
{
	if constexpr(std::is_same_v<T, bool>)
		return val ? BITWIDTHOF(T) - 1 : BITWIDTHOF(T);
	else
		return detail::countLeadingZerosImpl(val);
}

// Safe count trailing zeros.
template <typename T, std::enable_if_t<std::is_unsigned_v<T>, int> = 0>
constexpr static inline unsigned countTrailingZeros(const T val) noexcept
{
	if constexpr(std::is_same_v<T, bool>)
		return val ? 0 : BITWIDTHOF(T);
	else
		return detail::countTrailingZerosImpl(val);
}

// Divide and round up to smallest integer not less than the result. dividend must be >0.
template <typename T, typename T2,
	std::enable_if_t<std::is_unsigned_v<T> && std::is_unsigned_v<T2>, int> = 0>
constexpr static inline T udivCeil(const T dividend, const T2 divider) noexcept
{
	//return (dividend + (divider - 1)) / divider; // dividend + (divider - 1) can overflow.
	return (dividend - 1) / divider + 1;
}

} // namespace util
