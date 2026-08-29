#include "fs_utils.h"

#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include <windows.h>
#pragma clang diagnostic pop

extern void log_printf(const char *fmt, ...);
extern void power_off(void);

void mount_c(void)
{
    ANSI_STRING link = { .Buffer = "\\??\\C:", .Length = 6, .MaximumLength = 7 };
    ANSI_STRING target = { .Buffer = "\\Device\\Harddisk0\\Partition2", .Length = 28, .MaximumLength = 29 };
    IoCreateSymbolicLink(&link, &target);
}

bool ensure_directory_exists(const char *dir_path)
{
    log_printf("[FATX-REPRO] CreateDirectory('%s')...\n", dir_path);
    if (!CreateDirectoryA(dir_path, NULL)) {
        DWORD err = GetLastError();
        log_printf("[FATX-REPRO] CreateDirectory failed: GetLastError = %lu\n", err);
        if (err != ERROR_ALREADY_EXISTS) {
            log_printf("TAP version 14\n1..1\nnot ok 1 - fatx/repro_crash_disk_full\n");
            log_printf("  message: CreateDirectory('%s') failed with error %lu (ERROR_DISK_FULL = 112)\n", dir_path, err);
            log_printf("== fatx-repro end FAIL ==\n");
            power_off();
            return false;
        }
    } else {
        log_printf("[FATX-REPRO] CreateDirectory succeeded\n");
    }
    return true;
}

bool write_sample_file(const char *file_path, uint32_t size_bytes)
{
    HANDLE h = CreateFileA(file_path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        log_printf("[FATX-REPRO] Failed to create file '%s'\n", file_path);
        return false;
    }

    char dummy[16384];
    memset(dummy, 0xAA, sizeof(dummy));
    DWORD written = 0;
    DWORD to_write = size_bytes > sizeof(dummy) ? sizeof(dummy) : size_bytes;
    WriteFile(h, dummy, to_write, &written, NULL);
    CloseHandle(h);

    log_printf("[FATX-REPRO] Created file: '%s' (%lu bytes)\n", file_path, written);
    return true;
}
