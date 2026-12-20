#pragma once

#include <cstddef>
#include <cstdint>

inline void* operator new(size_t, void* p) noexcept { return p; }
inline void operator delete(void*, void*) noexcept {}

namespace tea {
	struct Allocator {
		void* ud;
		void(*teardown)(void* ud);
		void*(*frealloc)(void* ud, void* oldptr, size_t size, size_t align);
	};

	Allocator dfltHeapAlloc();
	Allocator dfltTempAlloc(); // bump mirin

	class TempAllocScope {
	public:
		void* ud;
		void* chunk;
		size_t used;

		TempAllocScope(void* ud);
		~TempAllocScope();
	};
}
