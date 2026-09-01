#ifndef FILE_UTIL_H
#define FILE_UTIL_H

#include <stdbool.h>
#include <stdint.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include <windows.h>
#pragma clang diagnostic pop

bool ensure_cache_mounted(bool format);
bool repro_write_preallocated_file(const char *file_path, uint32_t size_bytes);

#endif /* FILE_UTIL_H */
