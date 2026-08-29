#include "file_util.h"

#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include <windows.h>
#pragma clang diagnostic pop
#include <xboxkrnl/xboxkrnl.h>
#include <nxdk/format.h>
#include <nxdk/mount.h>

extern void log_printf(const char *fmt, ...);

#define CHUNK_SIZE (64 * 1024)

bool ensure_cache_mounted(bool format)
{
    if (nxIsDriveMounted('Z')) {
        log_printf("[COPY-REPRO] Drive Z: is already mounted\n");
        return true;
    }

    const char *partition5 = "\\Device\\Harddisk0\\Partition5";
    if (format) {
        log_printf("[COPY-REPRO] Formatting %s...\n", partition5);
        if (!nxFormatVolume(partition5, 0)) {
            log_printf("[COPY-REPRO] nxFormatVolume failed: GetLastError = %lu\n", GetLastError());
            return false;
        }
        log_printf("[COPY-REPRO] nxFormatVolume succeeded\n");
    }

    log_printf("[COPY-REPRO] Mounting %s as Z:...\n", partition5);
    if (!nxMountDrive('Z', partition5)) {
        log_printf("[COPY-REPRO] nxMountDrive('Z') failed: GetLastError = %lu\n", GetLastError());
        return false;
    }
    log_printf("[COPY-REPRO] Mounted Z: successfully\n");
    return true;
}

bool test_write_variation(const char *file_path, uint32_t alloc_size_bytes, bool use_alloc_size, uint32_t write_size_bytes, uint32_t chunk_size)
{
    NTSTATUS status;
    HANDLE targetHandle = INVALID_HANDLE_VALUE;
    ANSI_STRING targetPath;
    OBJECT_ATTRIBUTES objectAttributes;
    IO_STATUS_BLOCK ioStatusBlock;
    LARGE_INTEGER allocSize;
    PLARGE_INTEGER pAllocSize = NULL;

    if (use_alloc_size) {
        allocSize.QuadPart = alloc_size_bytes;
        pAllocSize = &allocSize;
    }

    RtlInitAnsiString(&targetPath, file_path);
    InitializeObjectAttributes(&objectAttributes, &targetPath, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), NULL);

    log_printf("[COPY-REPRO] Creating '%s' (use_alloc=%d, alloc=%lu, write=%lu, chunk=%lu)...\n",
               file_path, use_alloc_size, (unsigned long)alloc_size_bytes,
               (unsigned long)write_size_bytes, (unsigned long)chunk_size);

    status = NtCreateFile(
        &targetHandle, FILE_GENERIC_WRITE, &objectAttributes, &ioStatusBlock,
        pAllocSize, FILE_ATTRIBUTE_NORMAL, 0, FILE_SUPERSEDE,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_SEQUENTIAL_ONLY);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtCreateFile failed: status = 0x%08lX\n", (unsigned long)status);
        SetLastError(RtlNtStatusToDosError(status));
        return false;
    }
    log_printf("[COPY-REPRO] File created, handle = %p\n", targetHandle);

    static uint8_t buffer[131072];
    for (size_t i = 0; i < sizeof(buffer); i++) {
        buffer[i] = (uint8_t)(i & 0xFF);
    }

    uint32_t remaining = write_size_bytes;
    while (remaining > 0) {
        DWORD to_write = (remaining > chunk_size) ? chunk_size : remaining;
        DWORD bytes_written = 0;

        log_printf("[COPY-REPRO] Calling WriteFile for %lu bytes (remaining=%lu)...\n",
                   (unsigned long)to_write, (unsigned long)remaining);
        if (!WriteFile(targetHandle, buffer, to_write, &bytes_written, NULL)) {
            log_printf("[COPY-REPRO] WriteFile failed: GetLastError = %lu\n", GetLastError());
            NtClose(targetHandle);
            return false;
        }

        log_printf("[COPY-REPRO] WriteFile wrote %lu bytes\n", (unsigned long)bytes_written);
        if (bytes_written == 0) {
            log_printf("[COPY-REPRO] WriteFile wrote 0 bytes, stopping\n");
            break;
        }
        remaining -= bytes_written;
    }

    status = NtClose(targetHandle);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtClose failed: status = 0x%08lX\n", (unsigned long)status);
        SetLastError(RtlNtStatusToDosError(status));
        return false;
    }

    log_printf("[COPY-REPRO] Successfully closed '%s'\n", file_path);
    return true;
}
