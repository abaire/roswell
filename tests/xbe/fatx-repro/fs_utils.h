#ifndef FS_UTILS_H
#define FS_UTILS_H

#include <stdbool.h>
#include <stdint.h>

void mount_c(void);
bool ensure_directory_exists(const char *dir_path);
bool write_sample_file(const char *file_path, uint32_t size_bytes);

#endif /* FS_UTILS_H */
