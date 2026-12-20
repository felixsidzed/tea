#include "lib/memory.h"

#include "cstring.h"
#include "context.h"

namespace tea {
	void* memory::halloc(uint64_t n) {
		return ctx.alloc.frealloc(ctx.alloc.ud, nullptr, n, alignof(max_align_t));
	}

	void memory::hfree(void* ptr) {
		ctx.alloc.frealloc(ctx.alloc.ud, ptr, 0, alignof(max_align_t));
	}

	void* memory::hrealloc(void* ptr, uint64_t nsize) {
		return ctx.alloc.frealloc(ctx.alloc.ud, ptr, nsize, alignof(max_align_t));
	}

	void* memory::talloc(uint64_t n) {
		return ctx.tempalloc.frealloc(ctx.tempalloc.ud, nullptr, n, alignof(max_align_t));
	}

	void memory::tteardown() {
		return ctx.tempalloc.teardown(ctx.tempalloc.ud);
	}

	void memory::set(void* dest, unsigned char src, uint64_t n) {
		memset(dest, src, n);
	}

	void memory::copy(void* dest, const void* src, uint64_t n) {
		memcpy(dest, src, n);
	}

	int memory::compare(const void* p1, const void* p2, uint64_t n) {
		return memcmp((const uint8_t*)p1, (const uint8_t*)p2, n);
	}
}
