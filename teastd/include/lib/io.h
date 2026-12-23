#pragma once

#include "common.h"

namespace tea {
	namespace io {
		struct File {
			int64_t handle;

			bool valid() TEA_EXPORT("io_File_valid");

			uint64_t size() TEA_EXPORT("io_File_size");
			// TODO: seek mode bullshitery fuck you i want enums
			int64_t seek(int offset, int whence) TEA_EXPORT("io_File_seek");

			uint64_t read(char* buf, uint64_t n) TEA_EXPORT("io_File_read");
			uint64_t write(const char* data, uint64_t n) TEA_EXPORT("io_File_write");

			void close() TEA_EXPORT("io_File_close");
		};

		void print(const char* s) TEA_EXPORT("io_print");
		void printch(const char ch) TEA_EXPORT("io_printch");

		// TODO: file mode bullshitery fuck you i want enums
		File openf(const char* path, int mode) TEA_EXPORT("io_openf");
	}
}
