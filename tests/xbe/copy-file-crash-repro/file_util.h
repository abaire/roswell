#ifndef FILE_UTIL_H
#define FILE_UTIL_H

#include <stdbool.h>
#include <stdint.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include <windows.h>
#pragma clang diagnostic pop

bool ensure_cache_mounted(bool format);
bool test_write_variation(const char *file_path, uint32_t alloc_size_bytes, bool use_alloc_size, uint32_t write_size_bytes, uint32_t chunk_size);

#endif /* FILE_UTIL_H */
