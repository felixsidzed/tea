#include "cstring.h"

#include <emmintrin.h>

namespace tea {
	void* memset(void* dest, uint8_t src, size_t size) {
		uint8_t* d = (uint8_t*)dest;
		__m128i v16 = _mm_set1_epi8(src);

		while (size && ((uintptr_t)d & 15)) {
			*d++ = src;
			size--;
		}

		__m128i* wp = (__m128i*)d;
		while (size >= 16) {
			_mm_storeu_si128(wp++, v16);
			size -= 16;
		}

		d = (uint8_t*)wp;
		while (size--)
			*d++ = src;

		return d;
	}

	void* memcpy(void* dest, const void* src, size_t n) {
		char* d = (char*)dest;
		const char* s = (const char*)src;

		while (n && ((uintptr_t)dest & 15)) {
			*d++ = *s++;
			n--;
		}

		__m128i* dd = (__m128i*)d; // ayo didy folky tung
		const __m128i* ss = (const __m128i*)s;
		while (n >= 16) {
			_mm_storeu_si128(dd++, _mm_loadu_si128(ss++));
			n -= 16;
		}

		d = (char*)dd;
		s = (const char*)ss;
		while (n--)
			*d++ = *s++;

		return d;
	}

	int memcmp(const uint8_t* p1, const uint8_t* p2, size_t n) {
		while (n && ((uintptr_t)p1 & 15)) {
			if (*p1 != *p2)
				return *p1 - *p2;
			p1++, p2++, n--;
		}

		const __m128i* v1 = (const __m128i*)p1;
		const __m128i* v2 = (const __m128i*)p2;
		while (n >= 16) {
			__m128i a = _mm_loadu_si128(v1++);
			__m128i b = _mm_loadu_si128(v2++);
			__m128i cmp = _mm_cmpeq_epi8(a, b);
			if (_mm_movemask_epi8(cmp) != 0xFFFF) {
				const uint8_t* c1 = (const uint8_t*)(v1 - 1);
				const uint8_t* c2 = (const uint8_t*)(v2 - 1);
				for (int i = 0; i < 16; i++) {
					if (c1[i] != c2[i])
						return c1[i] - c2[i];
				}
			}
			n -= 16;
		}

		p1 = (const uint8_t*)v1;
		p2 = (const uint8_t*)v2;
		while (n--) {
			if (*p1 != *p2) return *p1 - *p2;
			p1++, p2++;
		}

		return 0;
	}

	int strcmp(const char* cs, const char* ct) {
		uint8_t c1, c2;

		while (true) {
			c1 = *cs++, c2 = c2 = *ct++;
			if (c1 != c2)
				return c1 < c2 ? -1 : 1;
			else if (!c1)
				break;
		}
		return 0;
	}

	size_t strlen(const char* s) {
		size_t l = 0;
		while (*s++ && ++l);
		return l;
	}
}
