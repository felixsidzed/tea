#include "platform.h"
#include "cstring.h"

#if TEA_WINDOWS
	#include <Windows.h>
#else
	#include <elf.h>
	#include <fcntl.h>
	#include <sys/mman.h>
	#include <sys/syscall.h>
	#include <linux/futex.h>
#endif

#if TEA_LINUX
	extern "C" const Elf64_Ehdr __ehdr_start;
#endif

namespace tea::plat {
	// tls shit
	#if TEA_LINUX
		// TODO: skid libc
		static long syscall(long n, long a = 0, long b = 0, long c = 0, long d = 0, long e = 0, long f = 0) {
			long r;
			register long r10 asm("r10") = d, r8 asm("r8") = e, r9 asm("r9") = f;
			asm volatile("syscall" : "=a"(r) : "a"(n), "D"(a), "S"(b), "d"(c), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
			return r;
		}

		static long futex(void* addr, int op, uint32_t val) {
			return syscall(SYS_futex, (long)addr, op, val);
		}

		struct _Thread {
			void (*fn)(void*);
			void* arg;
			void* base;
			size_t size;
			uint32_t tid;
		};

		static const Elf64_Phdr* tlsphdr(uintptr_t* bias) {
			const Elf64_Ehdr* h = &__ehdr_start;
			const Elf64_Phdr* p = (const Elf64_Phdr*)((const char*)h + h->e_phoff);
			const Elf64_Phdr* t = 0;
			bool l = false;
			*bias = 0;
			for (int i = 0; i < h->e_phnum; i++) {
				if (p[i].p_type == PT_LOAD && !l) { *bias = (uintptr_t)h - p[i].p_vaddr; l = true; }
				if (p[i].p_type == PT_TLS) t = p + i;
			}
			return t;
		}

		static size_t tlsneed() {
			uintptr_t b;
			const Elf64_Phdr* t = tlsphdr(&b);
			size_t m = t ? t->p_memsz : 0, a = t && t->p_align > 16 ? t->p_align : 16;
			return ((m + a - 1) & ~(a - 1)) + a + 16;
		}

		static char* tlsmake(char* mem) {
			uintptr_t b;
			const Elf64_Phdr* t = tlsphdr(&b);
			size_t m = t ? t->p_memsz : 0, a = t && t->p_align > 16 ? t->p_align : 16, sz = (m + a - 1) & ~(a - 1);
			char* tp = (char*)(((uintptr_t)mem + sz + a - 1) & ~(a - 1));
			if (t) memcpy(tp - sz, (void*)(t->p_vaddr + b), t->p_filesz);
			*(void**)tp = tp;
			return tp;
		}

		static long cloneth(void (*fn)(), void* stk, void* tid, void* tls) {
			long r;
			register long r10 asm("r10") = (long)tid, r8 asm("r8") = (long)tls, r9 asm("r9") = (long)fn;
			asm volatile("syscall\n\ttest %%rax, %%rax\n\tjnz 1f\n\txor %%ebp, %%ebp\n\tcall *%%r9\n\tmov $60, %%eax\n\txor %%edi, %%edi\n\tsyscall\n1:"
				: "=a"(r) : "a"((long)SYS_clone), "D"(0x3d0f00L), "S"(stk), "d"(tid), "r"(r10), "r"(r8), "r"(r9) : "rcx", "r11", "memory");
			return r;
		}

		static void thmain() {
			_Thread* t;
			asm("mov %%fs:8, %0" : "=r"(t));
			t->fn(t->arg);
		}
	#else
		static int u8to16(const char* s, wchar_t* o, int cap) {
			int n = 0;
			while (*s) {
				uint32_t c = (uint8_t)*s++;
				int k = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
				c &= 0x7f >> (k ? k + 1 : 0);
				while (k--) c = c << 6 | (*s++ & 0x3f);
				if (c >= 0x10000) {
					if (n + 2 >= cap) return -1;
					c -= 0x10000;
					o[n++] = (wchar_t)(0xd800 + (c >> 10));
					o[n++] = (wchar_t)(0xdc00 + (c & 0x3ff));
				} else {
					if (n + 1 >= cap) return -1;
					o[n++] = (wchar_t)c;
				}
			}
			o[n] = 0;
			return n;
		}

		static int u16to8(const wchar_t* w, int n, char* o) {
			int m = 0;
			for (int i = 0; i < n; i++) {
				uint32_t c = w[i];
				if (c >= 0xd800 && c < 0xdc00 && i + 1 < n) c = 0x10000 + ((c - 0xd800) << 10) + (w[++i] - 0xdc00);
				if (c < 0x80) o[m++] = (char)c;
				else if (c < 0x800) { o[m++] = (char)(0xc0 | (c >> 6)); o[m++] = (char)(0x80 | (c & 63)); }
				else if (c < 0x10000) { o[m++] = (char)(0xe0 | (c >> 12)); o[m++] = (char)(0x80 | ((c >> 6) & 63)); o[m++] = (char)(0x80 | (c & 63)); }
				else { o[m++] = (char)(0xf0 | (c >> 18)); o[m++] = (char)(0x80 | ((c >> 12) & 63)); o[m++] = (char)(0x80 | ((c >> 6) & 63)); o[m++] = (char)(0x80 | (c & 63)); }
			}
			return m;
		}

		struct _Thread {
			void (*fn)(void*);
			void* arg;
		};

		static DWORD WINAPI thmain(void* p) {
			_Thread t = *(_Thread)p;
			HeapFree(GetProcessHeap(), 0, p);
			t.fn(t.arg);
			return 0;
		}
	#endif

	void init(void* sp, int* argc, char*** argv) {
		#if TEA_WINDOWS
			wchar_t* w = GetCommandLineW();
			int n = 0;
			while (w[n]) n++;
			char** av = (char**)alloc((n / 2 + 2) * sizeof(char*) + n * 3 + 1);
			char* s = (char*)(av + n / 2 + 2);
			int len = u16to8(w, n, s), c = 0;
			char *p = s, *e = s + len;
			s[len] = 0;
			while (p < e) {
				while (p < e && *p == ' ') p++;
				if (p >= e) break;
				av[c++] = p;
				char* o = p;
				bool q = false;
				while (p < e && (q || *p != ' ')) {
					if (*p == '"') { q = !q; p++; }
					else *o++ = *p++;
				}
				*o = 0;
				if (p < e) p++;
			}
			av[c] = 0;
			*argc = c;
			*argv = av;
		#else
			syscall(SYS_arch_prctl, 0x1002, (long)tlsmake((char*)alloc(tlsneed())));
			*argc = (int)*(long*)sp;
			*argv = (char**)sp + 1;
		#endif
	}

	void exit(int code) {
		#if TEA_WINDOWS
			ExitProcess(code);
		#else
			while (true) syscall(SYS_exit_group, code);
		#endif
		__builtin_unreachable();
	}

	void panic(const char* msg) {
		file stderr = stdfile(2);
		fwrite(stderr, msg, strlen(msg));
		fwrite(stderr, "\n", 1);
		exit(134);
	}

	void* alloc(size_t n) {
		#if TEA_WINDOWS
			return VirtualAlloc(0, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
		#else
			void* ptr = (void*)syscall(SYS_mmap, 0, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
			return ptr == MAP_FAILED ? 0 : ptr;
		#endif
	}

	void free(void* ptr, size_t n) {
		if (!ptr) return;

		#if TEA_WINDOWS
			VirtualFree(ptr, 0, MEM_RELEASE);
		#else
			syscall(SYS_munmap, (long)ptr, n);
		#endif
	}

	size_t pagesize() {
		#if TEA_WINDOWS
			SYSTEM_INFO si;
			GetSystemInfo(&si);
			return si.dwPageSize;
		#else
			return 4096; // fuck you // TODO: aoi
		#endif
	}

	void mtxinit(mutex* mtx) {
		#if TEA_WINDOWS
			InitializeSRWLock((PSRWLOCK)mtx);
		#else
			*(uint32_t*)mtx = 0;
		#endif
	}

	void mtxlock(mutex* mtx) {
		#if TEA_WINDOWS
			AcquireSRWLockExclusive((PSRWLOCK)mtx);
		#else
			uint32_t expected = 0;
			uint32_t* state = (uint32_t*)mtx;
			if (__atomic_compare_exchange_n(state, &expected, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED))
				return;
			while (__atomic_exchange_n(state, 2, __ATOMIC_ACQUIRE) != 0)
				futex(state, FUTEX_WAIT_PRIVATE, 2);
		#endif
	}

	void mtxunlock(mutex* mtx) {
		#if TEA_WINDOWS
			ReleaseSRWLockExclusive((PSRWLOCK)mtx);
		#else
			uint32_t* state = (uint32_t*)mtx;
			if (__atomic_exchange_n(state, 0, __ATOMIC_RELEASE) == 2)
				futex(state, FUTEX_WAKE_PRIVATE, 1);
		#endif
	}

	void cvinit(cond* cv) {
		#if TEA_WINDOWS
			InitializeConditionVariable((PCONDITION_VARIABLE)cv);
		#else
			*(uint32_t*)cv = 0;
		#endif
	}

	void cvwait(cond* cv, mutex* mtx) {
		#if TEA_WINDOWS
			SleepConditionVariableSRW((PCONDITION_VARIABLE)cv, (PSRWLOCK)mtx, INFINITE, 0);
		#else
			uint32_t* seq = (uint32_t*)cv;
			uint32_t s = __atomic_load_n(seq, __ATOMIC_RELAXED);
			mtxunlock(mtx);
			futex(seq, FUTEX_WAIT_PRIVATE, s);
			mtxlock(mtx);
		#endif
	}

	void cvsignal(cond* cv) {
		#if TEA_WINDOWS
			WakeConditionVariable((PCONDITION_VARIABLE)cv);
		#else
			__atomic_add_fetch((uint32_t*)cv, 1, __ATOMIC_RELEASE);
			futex(cv, FUTEX_WAKE_PRIVATE, 1);
		#endif
	}

	void cvbroadcast(cond* cv) {
		#if TEA_WINDOWS
			WakeAllConditionVariable((PCONDITION_VARIABLE)cv);
		#else
			__atomic_add_fetch((uint32_t*)cv, 1, __ATOMIC_RELEASE);
			futex(cv, FUTEX_WAKE_PRIVATE, 0x7fffffff);
		#endif
	}

	file stdfile(int n) {
		#if TEA_WINDOWS
			HANDLE h = GetStdHandle((DWORD)(-10 - n));
			return h == INVALID_HANDLE_VALUE ? -1 : (file)h;
		#else
			return n;
		#endif
	}

	file fopen(const char* path, FileMode flags) {
		#if TEA_WINDOWS
			wchar_t w[1024];
			if (u8to16(path, w, 1024) < 0) return -1;

			DWORD acc = 0;
			if ((uint8_t)(flags & FileMode::Read)) acc |= GENERIC_READ;
			if ((uint8_t)(flags & (FileMode::Write | FileMode::Append))) acc |= GENERIC_WRITE;

			DWORD disp = flags & FileMode::Create
				? flags & FileMode::Trunc ? CREATE_ALWAYS : OPEN_ALWAYS
				: flags & FileMode::Trunc ? TRUNCATE_EXISTING : OPEN_EXISTING;

			HANDLE h = CreateFileW(w, acc, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, disp, FILE_ATTRIBUTE_NORMAL, 0);
			if (h == INVALID_HANDLE_VALUE) return -1;

			if ((uint8_t)(flags & FileMode::Append)) {
				LARGE_INTEGER pos;
				pos.QuadPart = 0;
				if (!SetFilePointerEx(h, pos, 0, FILE_END)) {
					CloseHandle(h);
					return -1;
				}
			}

			return (file)h;
		#else
			int openflags = 0;
			if ((uint8_t)(flags & FileMode::Read) && (uint8_t)(flags & (FileMode::Write | FileMode::Append)))
				openflags = O_RDWR;
			else if ((uint8_t)(flags & (FileMode::Write | FileMode::Append)))
				openflags = O_WRONLY;
			else
				openflags = O_RDONLY;

			if ((uint8_t)(flags & FileMode::Create)) openflags |= O_CREAT;
			if ((uint8_t)(flags & FileMode::Trunc)) openflags |= O_TRUNC;
			if ((uint8_t)(flags & FileMode::Append)) openflags |= O_APPEND;

			long r = syscall(SYS_open, (long)path, openflags, 0644);
			return r < 0 ? -1 : r;
		#endif
	}

	void fclose(file f) {
		#if TEA_WINDOWS
			CloseHandle((HANDLE)f);
		#else
			syscall(SYS_close, f);
		#endif
	}

	intptr_t fread(file f, void* buf, size_t n) {
		#if TEA_WINDOWS
			DWORD r;
			return ReadFile((HANDLE)f, buf, (DWORD)n, &r, 0) ? (intptr_t)r : -1;
		#else
			long r = syscall(SYS_read, f, (long)buf, (long)n);
			return r < 0 ? -1 : r;
		#endif
	}

	intptr_t fwrite(file f, const void* buf, size_t n) {
		#if TEA_WINDOWS
			DWORD r;
			return WriteFile((HANDLE)f, buf, (DWORD)n, &r, 0) ? (intptr_t)r : -1;
		#else
			long r = syscall(SYS_write, f, (long)buf, (long)n);
			return r < 0 ? -1 : r;
		#endif
	}

	int64_t fseek(file f, int64_t off, FileSeekMode whence) {
		#if TEA_WINDOWS
			LARGE_INTEGER i, o;
			i.QuadPart = off;
			return SetFilePointerEx((HANDLE)f, i, &o, (DWORD)whence) ? o.QuadPart : -1;
		#else
			long r = syscall(SYS_lseek, f, off, (long)whence);
			return r < 0 ? -1 : r;
		#endif
	}

	int64_t fsize(file f) {
		#if TEA_WINDOWS
			LARGE_INTEGER s;
			return GetFileSizeEx((HANDLE)f, &s) ? s.QuadPart : -1;
		#else
			int64_t cur = fseek(f, 0, FileSeekMode::Current), end = fseek(f, 0, FileSeekMode::End);
			fseek(f, cur, FileSeekMode::Set);
			return end;
		#endif
	}

	uint64_t nanotime() {
		#if TEA_WINDOWS
			static uint64_t freq;
			LARGE_INTEGER c;
			if (!freq) { QueryPerformanceFrequency(&c); freq = c.QuadPart; }
			QueryPerformanceCounter(&c);
			return (c.QuadPart / freq) * 1000000000ull + (c.QuadPart % freq) * 1000000000ull / freq;
		#else
			long ts[2];
			syscall(SYS_clock_gettime, 1, (long)ts);
			return ts[0] * 1000000000ull + ts[1];
		#endif
	}

	void sleep(uint64_t ns) {
		#if TEA_WINDOWS
			Sleep((DWORD)((ns + 999999) / 1000000));
		#else
			long ts[2] = { (long)(ns / 1000000000ull), (long)(ns % 1000000000ull) };
			syscall(SYS_nanosleep, (long)ts);
		#endif
	}

	thread threadcreate(void (*fn)(void*), void* arg) {
		#if TEA_WINDOWS
			_Thread* p = (_Thread*)HeapAlloc(GetProcessHeap(), 0, sizeof(_Thread));
			if (!p) return 0;
			p->fn = fn;
			p->arg = arg;
			HANDLE h = CreateThread(0, 0, thmain, p, 0, 0);
			if (!h) HeapFree(GetProcessHeap(), 0, p);
			return h;
		#else
			constexpr size_t stacksize = 0x100000;
			size_t total = stacksize + sizeof(_Thread) + tlsneed();
			char* base = (char*)alloc(total);
			if (!base) return 0;
			_Thread* t = (_Thread*)(base + stacksize);
			t->fn = fn;
			t->arg = arg;
			t->base = base;
			t->size = total;
			char* tp = tlsmake((char*)(t + 1));
			((void**)tp)[1] = t;
			if (cloneth(thmain, base + stacksize, &t->tid, tp) < 0) { free(base, total); return 0; }
			return t;
		#endif
	}

	void threadjoin(thread h) {
		#if TEA_WINDOWS
			WaitForSingleObject((HANDLE)h, INFINITE);
			CloseHandle((HANDLE)h);
		#else
			_Thread* t = (_Thread*)h;
			uint32_t v;
			while ((v = __atomic_load_n(&t->tid, __ATOMIC_ACQUIRE))) futex(&t->tid, FUTEX_WAIT, v);
			void* b = t->base;
			size_t s = t->size;
			free(b, s);
		#endif
	}

	void threadyield() {
		#if TEA_WINDOWS
			SwitchToThread();
		#else
			syscall(SYS_sched_yield);
		#endif
	}

	uint64_t threadid() {
		#if TEA_WINDOWS
			return GetCurrentThreadId();
		#else
			return (uint64_t)syscall(SYS_gettid);
		#endif
	}

	int cpucount() {
		#if TEA_WINDOWS
			SYSTEM_INFO si;
			GetSystemInfo(&si);
			return (int)si.dwNumberOfProcessors;
		#else
			uint64_t m[16];
			long r = syscall(SYS_sched_getaffinity, 0, sizeof m, (long)m);
			int c = 0;
			for (long i = 0; i < r / 8; i++) c += __builtin_popcountll(m[i]);
			return c ? c : 1;
		#endif
	}
}

#if TEA_WINDOWS
	extern "C" {
		int _fltused = 0;
		unsigned _tls_index = 0;
		__attribute__((section(".tls"), used)) char _tls_start = 0;
		__attribute__((section(".tls$ZZZ"), used)) char _tls_end = 0;
		__attribute__((section(".rdata$T"), used)) const IMAGE_TLS_DIRECTORY64 _tls_used = { (ULONGLONG)&_tls_start, (ULONGLONG)&_tls_end, (ULONGLONG)&_tls_index, 0, 0, 0 };
	}

	asm(R"(
.globl __chkstk
__chkstk:
	push %rcx
	push %rax
	cmp $0x1000, %rax
	lea 24(%rsp), %rcx
	jb 2f
1:
	sub $0x1000, %rcx
	test %rcx, (%rcx)
	sub $0x1000, %rax
	cmp $0x1000, %rax
	ja 1b
2:
	sub %rax, %rcx
	test %rcx, (%rcx)
	pop %rax
	pop %rcx
	ret
)");
#endif
