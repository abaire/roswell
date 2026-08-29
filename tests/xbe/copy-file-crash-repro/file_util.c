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

static NTSTATUS DeleteHandle(HANDLE handle)
{
    IO_STATUS_BLOCK ioStatusBlock;
    FILE_DISPOSITION_INFORMATION dispositionInformation;
    dispositionInformation.DeleteFile = TRUE;

    return NtSetInformationFile(handle, &ioStatusBlock, &dispositionInformation,
                                sizeof(dispositionInformation),
                                FileDispositionInformation);
}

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

BOOL InstallCacheFile(LPCSTR lpExistingFileName, LPCSTR lpNewFileName, BOOL bFailIfExists)
{
    NTSTATUS status;
    HANDLE sourceHandle;
    HANDLE targetHandle = INVALID_HANDLE_VALUE;
    ANSI_STRING targetPath;
    OBJECT_ATTRIBUTES objectAttributes;
    IO_STATUS_BLOCK ioStatusBlock;
    FILE_NETWORK_OPEN_INFORMATION networkOpenInformation;
    LPVOID readBuffer = NULL;
    SIZE_T readBufferRegionSize = 64 * 1024;
    DWORD bytesRead;

    log_printf("[COPY-REPRO] Opening source file '%s'...\n", lpExistingFileName);
    sourceHandle = CreateFileA(lpExistingFileName, GENERIC_READ, FILE_SHARE_READ, NULL,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (sourceHandle == INVALID_HANDLE_VALUE) {
        log_printf("[COPY-REPRO] CreateFileA('%s') failed: GetLastError = %lu\n", lpExistingFileName, GetLastError());
        return FALSE;
    }
    log_printf("[COPY-REPRO] Opened source file handle = %p\n", sourceHandle);

    status = NtQueryInformationFile(sourceHandle, &ioStatusBlock, &networkOpenInformation,
                                    sizeof(networkOpenInformation), FileNetworkOpenInformation);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtQueryInformationFile failed: status = 0x%08lX\n", (unsigned long)status);
        NtClose(sourceHandle);
        SetLastError(RtlNtStatusToDosError(status));
        return FALSE;
    }
    log_printf("[COPY-REPRO] Source file AllocationSize = %lld, FileAttributes = 0x%08lX\n",
               networkOpenInformation.AllocationSize.QuadPart,
               (unsigned long)networkOpenInformation.FileAttributes);

    RtlInitAnsiString(&targetPath, lpNewFileName);
    InitializeObjectAttributes(&objectAttributes, &targetPath, OBJ_CASE_INSENSITIVE, ObDosDevicesDirectory(), NULL);

    log_printf("[COPY-REPRO] Calling NtCreateFile for target '%s' (AllocationSize=%lld, Disposition=%lu)...\n",
               lpNewFileName,
               networkOpenInformation.AllocationSize.QuadPart,
               (unsigned long)(bFailIfExists ? FILE_CREATE : FILE_SUPERSEDE));

    status = NtCreateFile(
        &targetHandle, FILE_GENERIC_WRITE, &objectAttributes, &ioStatusBlock,
        &networkOpenInformation.AllocationSize,
        networkOpenInformation.FileAttributes & ~FILE_ATTRIBUTE_READONLY, 0,
        bFailIfExists ? FILE_CREATE : FILE_SUPERSEDE,
        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE | FILE_SEQUENTIAL_ONLY);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtCreateFile failed: status = 0x%08lX\n", (unsigned long)status);
        NtClose(sourceHandle);
        SetLastError(RtlNtStatusToDosError(status));
        return FALSE;
    }
    log_printf("[COPY-REPRO] Target file created, handle = %p\n", targetHandle);

    readBuffer = VirtualAlloc(NULL, readBufferRegionSize, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!readBuffer) {
        log_printf("[COPY-REPRO] VirtualAlloc failed\n");
        NtClose(sourceHandle);
        NtClose(targetHandle);
        return FALSE;
    }
    log_printf("[COPY-REPRO] VirtualAlloc allocated buffer at %p (%lu bytes)\n", readBuffer, (unsigned long)readBufferRegionSize);

    while (TRUE) {
        const BYTE *bufferPos = (const BYTE *)readBuffer;
        if (!ReadFile(sourceHandle, readBuffer, readBufferRegionSize, &bytesRead, NULL)) {
            log_printf("[COPY-REPRO] ReadFile failed: GetLastError = %lu\n", GetLastError());
            VirtualFree(readBuffer, 0, MEM_RELEASE);
            DeleteHandle(targetHandle);
            NtClose(sourceHandle);
            NtClose(targetHandle);
            return FALSE;
        }

        log_printf("[COPY-REPRO] ReadFile read %lu bytes\n", (unsigned long)bytesRead);
        if (!bytesRead) {
            break;
        }

        while (bytesRead > 0) {
            DWORD bytesWritten = 0;
            log_printf("[COPY-REPRO] Calling WriteFile for %lu bytes...\n", (unsigned long)bytesRead);
            if (!WriteFile(targetHandle, bufferPos, bytesRead, &bytesWritten, NULL)) {
                log_printf("[COPY-REPRO] WriteFile failed: GetLastError = %lu\n", GetLastError());
                VirtualFree(readBuffer, 0, MEM_RELEASE);
                DeleteHandle(targetHandle);
                NtClose(sourceHandle);
                NtClose(targetHandle);
                return FALSE;
            }
            log_printf("[COPY-REPRO] WriteFile wrote %lu bytes\n", (unsigned long)bytesWritten);
            bytesRead -= bytesWritten;
            bufferPos += bytesWritten;
        }
    }

    BOOL freeResult = VirtualFree(readBuffer, 0, MEM_RELEASE);
    if (!freeResult) {
        log_printf("[COPY-REPRO] VirtualFree failed\n");
    }

    status = NtClose(sourceHandle);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtClose(sourceHandle) failed: status = 0x%08lX\n", (unsigned long)status);
        SetLastError(RtlNtStatusToDosError(status));
        NtClose(targetHandle);
        return FALSE;
    }

    status = NtClose(targetHandle);
    if (!NT_SUCCESS(status)) {
        log_printf("[COPY-REPRO] NtClose(targetHandle) failed: status = 0x%08lX\n", (unsigned long)status);
        SetLastError(RtlNtStatusToDosError(status));
        return FALSE;
    }

    log_printf("[COPY-REPRO] Successfully copied '%s' to '%s'\n", lpExistingFileName, lpNewFileName);
    return TRUE;
}
