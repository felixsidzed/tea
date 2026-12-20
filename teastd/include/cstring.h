#pragma once

#include <cstddef>
#include <cstdint>

#define isalpha(c) (((c) >= 'A' && (c) <= 'Z') || ((c) >= 'a' && (c) <= 'z'))
#define isdigit(c) ((c) >= '0' && (c) <= '9')
#define isalnum(c) (isalpha(c) || isdigit(c))

namespace tea {
	void* memset(void* dst, unsigned char val, size_t len);
	void* memcpy(void* dst, const void* src, size_t len);
	int memcmp(const uint8_t* p1, const uint8_t* p2, size_t n);

	size_t strlen(const char* s);
	bool streq(const char* s1, const char* s2);
}
