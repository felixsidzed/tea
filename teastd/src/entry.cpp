#include "platform.h"
#include "context.h"

#if defined(__clang__) || defined(__GNUC__)
	#pragma GCC diagnostic ignored "-Wmain"
#endif

extern "C" int main(int argc, char** argv);

namespace tea {
	[[noreturn]] void start(void* sp) asm("tea_start");

	[[noreturn]] void start(void* sp) {
		int argc;
		char** argv;
		plat::init(sp, &argc, &argv);
		ctx.defaultInit();

		int ec = main(argc, argv);

		ctx.finish();
		plat::exit(ec);
	}
}

#if TEA_LINUX
	asm(R"(
.globl _start
_start:
	xor %ebp, %ebp
	mov %rsp, %rdi
	and $-16, %rsp
	call tea_start
)");
#else
	extern "C" {
		void mainCRTStartup() { tea::start(0); }
		void wmainCRTStartup() { tea::start(0); }
		void WinMainCRTStartup() { tea::start(0); }
		void wWinMainCRTStartup() { tea::start(0); }
	}
#endif
