#pragma once

#include "common.h"

namespace tea::plat {
	typedef void* mutex;
	typedef void* cond;
	typedef void* thread;
	typedef intptr_t file;

	void init(void* sp, int* argc, char*** argv);
	
	[[noreturn]] void exit(int code);
	[[noreturn]] void panic(const char* msg);

	// pages and shit
	// see allocator.see pee pee if u want like malloc or wtv
	void* alloc(size_t n);
	void free(void* ptr, size_t n);
	size_t pagesize();

	void mtxinit(mutex* mtx);
	void mtxlock(mutex* mtx);
	void mtxunlock(mutex* mtx);

	void cvinit(cond* cv);
	void cvwait(cond* cv, mutex* mtx);
	void cvsignal(cond* cv);
	void cvbroadcast(cond* cv);

	enum class FileMode : uint8_t {
		None = 0,
		Read = 1 << 0,
		Write = 1 << 1,
		Create = 1 << 2,
		Trunc = 1 << 3,
		Append = 1 << 4
	};

	constexpr FileMode operator|(FileMode a, FileMode b) { return (FileMode)((uint8_t)a | (uint8_t)b); }
	constexpr FileMode operator&(FileMode a, FileMode b) { return (FileMode)((uint8_t)a & (uint8_t)b); }

	enum class FileSeekMode : uint8_t {
		Set,
		Current,
		End
	};

	file stdfile(int n);
	file fopen(const char* path, FileMode flags);
	void fclose(file f);
	intptr_t fread(file f, void* buf, size_t n);
	intptr_t fwrite(file f, const void* buf, size_t n);
	int64_t fseek(file f, int64_t off, FileSeekMode whence);
	int64_t fsize(file f);

	uint64_t nanotime();
	void sleep(uint64_t ns);

	thread threadcreate(void (*fn)(void*), void* arg);
	void threadjoin(thread t);
	void threadyield();
	uint64_t threadid();
	int cpucount();
}
