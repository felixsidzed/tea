#include "context.h"

namespace tea {
	thread_local Context ctx;

	void Context::defaultInit() {
		ctx.alloc = dfltHeapAlloc();
		ctx.tempalloc = dfltTempAlloc();
	}

	void Context::finish() {
		ctx.tempalloc.teardown(ctx.tempalloc.ud);
	}
}
