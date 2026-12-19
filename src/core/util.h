#pragma once

// SPDX-License-Identifier: MIT
// Copyright (c) 2023 profi200

#include <bit>
#include <climits>
#include <concepts>


#define BIT(x)            (1u<<(x))
#define BITWIDTHOF(x)     (sizeof(x) * CHAR_BIT)
#define ARRAY_ENTRIES(x)  (sizeof(x) / sizeof(*(x)))



namespace util
{

// Only works for power of 2 alignment. If val is 0 the result is always 0.
template <std::unsigned_integral T, std::unsigned_integral T2>
constexpr static inline T alignUp(const T val, const T2 alignment) noexcept
{
	return ((val - 1) | static_cast<T>(alignment - 1)) + 1;
}

// Only works for power of 2 alignment. If val is 0 or <alignment the result is always 0.
template <std::unsigned_integral T, std::unsigned_integral T2>
constexpr static inline T alignDown(const T val, const T2 alignment) noexcept
{
	return val & ~static_cast<T>(alignment - 1);
}

// Round up to the next multiple. If val is 0 the result is always 0.
// val + multiple should not be bigger than maximum of T + 1.
template <std::unsigned_integral T, std::unsigned_integral T2>
constexpr static inline T roundUp(const T val, const T2 multiple) noexcept
{
	return ((val + (multiple - 1)) / multiple) * multiple;
}

// Safe count leading zeros.
template <std::unsigned_integral T>
constexpr static inline unsigned countLeadingZeros(const T val) noexcept
{
	if constexpr(std::same_as<T, bool>)
		return val ? BITWIDTHOF(T) - 1 : BITWIDTHOF(T);
	else
		return static_cast<unsigned>(std::countl_zero(val));
}

// Safe count trailing zeros.
template <std::unsigned_integral T>
constexpr static inline unsigned countTrailingZeros(const T val) noexcept
{
	if constexpr(std::same_as<T, bool>)
		return val ? 0 : BITWIDTHOF(T);
	else
		return static_cast<unsigned>(std::countr_zero(val));
}

// Divide and round up to smallest integer not less than the result. dividend must be >0.
template <std::unsigned_integral T, std::unsigned_integral T2>
constexpr static inline T udivCeil(const T dividend, const T2 divider) noexcept
{
	//return (dividend + (divider - 1)) / divider; // dividend + (divider - 1) can overflow.
	return (dividend - 1) / divider + 1;
}

} // namespace util
