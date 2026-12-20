#pragma once

#include "common.h"

namespace tea {
	namespace memory {
		void hfree(void* ptr) TEA_EXPORT("memory_hfree");
		void* halloc(uint64_t n) TEA_EXPORT("memory_halloc");
		void* hrealloc(void* ptr, uint64_t nsize) TEA_EXPORT("memory_hrealloc");

		void tteardown() TEA_EXPORT("memory_tteardown");
		void* talloc(uint64_t n) TEA_EXPORT("memory_talloc");

		void set(void* dest, unsigned char src, uint64_t n) TEA_EXPORT("memory_set");
		void copy(void* dest, const void* src, uint64_t n) TEA_EXPORT("memory_copy");
		int compare(const void* p1, const void* p2, uint64_t n) TEA_EXPORT("memory_compare");
	}
}
