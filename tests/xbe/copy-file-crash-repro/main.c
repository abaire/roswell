/*
 * Minimal Reproduction XBE for copy-file crash on Roswell
 * (derived from nxdk_pgraph_tests DMACorruptionAroundSurfaceTests & file_util.cpp)
 */

#include "file_util.h"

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

int main(void)
{
    com_init();

    XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
    int status = pb_init();
    if (status) {
        log_printf("[COPY-REPRO] pb_init error: %d\n", status);
        return 1;
    }
    pb_show_debug_screen();

    log_printf("\n=== COPY FILE REPRO: STARTING RUN ===\n");

    if (!ensure_cache_mounted(true)) {
        log_printf("TAP version 14\n1..1\nnot ok 1 - copy_file/mount_cache_failed\n");
        log_printf("== copy-file-crash-repro end FAIL ==\n");
        power_off();
        return 1;
    }

    const char *src_file = "D:\\dma_surface_tests\\opaque_white.raw";
    const char *dst_file = "Z:\\opaque_white.raw";

    log_printf("[COPY-REPRO] Starting InstallCacheFile('%s', '%s')...\n", src_file, dst_file);
    BOOL copy_ok = InstallCacheFile(src_file, dst_file, FALSE);
    if (!copy_ok) {
        log_printf("TAP version 14\n1..1\nnot ok 1 - copy_file/install_cache_file\n");
        log_printf("== copy-file-crash-repro end FAIL ==\n");
        power_off();
        return 1;
    }

    log_printf("TAP version 14\n1..1\nok 1 - copy_file/install_cache_file\n");
    log_printf("== copy-file-crash-repro end PASS ==\n");
    log_printf("[COPY-REPRO] Clean shutdown...\n");
    power_off();
    return 0;
}
