#pragma once

// Qt 6.5.3 maps QT_MAKE_*_ARRAY_ITERATOR to stdext::make_(un)checked_array_iterator,
// which MSVC 19.50+ (VS 2026 / toolset 14.50+) removed from <iterator>.
// Inline pass-through shims match Qt 6.7+ without patching local Qt headers.
#if defined(__cplusplus) && defined(_MSC_VER) && _MSC_VER >= 1950
#include <cstddef>

namespace stdext
{

template <typename T>
constexpr T make_unchecked_array_iterator(T ptr) noexcept
{
	return ptr;
}

template <typename T>
constexpr T make_checked_array_iterator(T ptr, std::size_t) noexcept
{
	return ptr;
}

} // namespace stdext
#endif
