/*
 * Minimal Reproduction XBE for FATX Directory ERROR_DISK_FULL Bug Across Restarts
 */

#include "fs_utils.h"

#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wmacro-redefined"
#include <windows.h>
#pragma clang diagnostic pop
#include <hal/video.h>
#include <hal/debug.h>
#include <pbkit/pbkit.h>

#define COM1     0x3F8
#define COM1_THR (COM1 + 0)
#define COM1_DLL (COM1 + 0)
#define COM1_IER (COM1 + 1)
#define COM1_DLH (COM1 + 1)
#define COM1_FCR (COM1 + 2)
#define COM1_LCR (COM1 + 3)
#define COM1_MCR (COM1 + 4)
#define COM1_LSR (COM1 + 5)
#define LSR_THRE 0x20
#define LCR_DLAB 0x80
#define LCR_8N1  0x03

static inline void outb(unsigned short port, unsigned char val)
{
    __asm__ __volatile__("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline unsigned char inb(unsigned short port)
{
    unsigned char ret;
    __asm__ __volatile__("inb %1, %0" : "=a"(ret) : "Nd"(port));
    return ret;
}

static void com_init(void)
{
    outb(COM1_IER, 0x00);
    outb(COM1_LCR, LCR_DLAB);
    outb(COM1_DLL, 0x01);
    outb(COM1_DLH, 0x00);
    outb(COM1_LCR, LCR_8N1);
    outb(COM1_FCR, 0xC7);
    outb(COM1_MCR, 0x0B);
}

static void com_putc(char c)
{
    while ((inb(COM1_LSR) & LSR_THRE) == 0) { }
    outb(COM1_THR, (unsigned char)c);
}

static void com_puts(const char *s)
{
    while (*s) {
        if (*s == '\n') com_putc('\r');
        com_putc(*s++);
    }
}

void log_printf(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);

    com_puts(buf);
    debugPrint("%s", buf);
    pb_show_debug_screen();
}

void power_off(void)
{
    LARGE_INTEGER d = { .QuadPart = -((LONGLONG)200 * 10000) };
    KeDelayExecutionThread(KernelMode, FALSE, &d);
    HalWriteSMBusValue(0x20, 0x02, FALSE, 0x80);
    for (;;) { __asm__ __volatile__("hlt"); }
}

/*
 * FATX Directory ERROR_DISK_FULL Reproduction Findings:
 *
 * 1. Nested Subdirectories Are Required:
 *    The FATX root directory (C:\) has a fixed location and size that is not
 *    dynamically allocated or extended. A top-level directory initially has
 *    FirstCluster = 0. Creating a nested subdirectory (e.g. C:\...\sub) forces
 *    the file system driver to dynamically allocate and link cluster chains for
 *    the parent directory table via vfatFindDirSpace.
 *
 * 2. A Cluster-Sized File (16 KB on C:) Is Required:
 *    Empty files (0 bytes) or partial sub-cluster writes do not commit cluster
 *    allocations to the FAT table. Writing a cluster-sized file (16,384 bytes)
 *    inside the subdirectory commits directory entries and cluster links to disk.
 *
 * 3. Reboot / Remount Lifecycle:
 *    The XBE does NOT need to crash or abort. A normal clean power-off and restart
 *    reproduces the bug on Iteration 3 because on-disk FirstCluster = 0 desynchronizes
 *    from the allocated FAT clusters once reloaded from disk.
 */
int main(void)
{
    com_init();
    mount_c();

    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    int status = pb_init();
    if (status) {
        log_printf("[FATX-REPRO] pb_init error: %d\n", status);
        return 1;
    }
    pb_show_debug_screen();

    log_printf("\n=== FATX REPRO: STARTING RUN ===\n");

    const char root_dir[]  = "C:\\fatx_erroneous_disk_full_repro";
    const char sub_dir[]   = "C:\\fatx_erroneous_disk_full_repro\\sub";
    const char test_file[] = "C:\\fatx_erroneous_disk_full_repro\\sub\\test.bin";

    if (!ensure_directory_exists(root_dir) ||
        !ensure_directory_exists(sub_dir)) {
        return 1;
    }

    write_sample_file(test_file, 16384);
    log_printf("[FATX-REPRO] Clean shutdown...\n");
    power_off();
    return 0;
}
