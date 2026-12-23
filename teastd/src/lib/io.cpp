#include "lib/io.h"

#include "cstring.h"
#include "platform.h"

namespace tea {
	void io::print(const char* s) { plat::fwrite(plat::stdfile(1), s, strlen(s)); }
	void io::printch(const char ch) { plat::fwrite(plat::stdfile(1), &ch, 1); }

	bool io::File::valid() { return handle != -1; };
	uint64_t io::File::size() { return plat::fsize(handle); }
	int64_t io::File::seek(int offset, int whence) { return plat::fseek(handle, offset, (plat::FileSeekMode)whence); }
	uint64_t io::File::write(const char* data, uint64_t n) { return plat::fwrite((intptr_t)handle, data, n); }
	uint64_t io::File::read(char* buf, uint64_t n) { return plat::fread((intptr_t)handle, buf, n); }
	void io::File::close() { return plat::fclose((intptr_t)handle); }

	io::File io::openf(const char* path, int mode) { return { plat::fopen(path, (plat::FileMode)mode) }; }
}
