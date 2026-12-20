#pragma once

#include <utility>

#include "allocator.h"

namespace tea {
	struct Context {
		void* ud;

		Allocator alloc;
		Allocator tempalloc;

		void defaultInit();
		void finish();
	};

	extern thread_local Context ctx;

	template<typename T, typename... Args>
	T* make(Args&&... args) {
		void* ptr = ctx.alloc.frealloc(ctx.alloc.ud, nullptr, sizeof(T), alignof(T));
		return ptr ? new (ptr) T(std::forward<Args>(args)...) : nullptr;
	}

	template<typename T> void destroy(T* ptr) {
		if (!ptr) return;
		ptr->~T();
		ctx.alloc.frealloc(ctx.alloc.ud, ptr, 0, 0);
	}
}
