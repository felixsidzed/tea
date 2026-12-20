#pragma once

#include <cstdint>
#include <cstddef>

#if defined(_WIN32)
	#define TEA_WINDOWS 1
#elif defined(__linux__)
	#define TEA_LINUX 1
#else
	#error teastd is not yet available on your platform
#endif

#if !defined(__x86_64__) && !defined(_M_X64)
	#error teastd is not yet available on your platform
#endif

#ifdef _MSC_VER
	#define TEA_EXPORT(name) __pragma(comment(linker, "/EXPORT:" name))
#elif defined(__GNUC__) || defined(__clang__)
	#define TEA_EXPORT(name) __asm__(name)
#else
	#error teastd is not yet available on your platform
#endif