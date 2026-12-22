/*
 * trace.h - the system trace: one timeline of everything that happens on the
 * device, shared by every inkapp program and by the launcher script.
 *
 * Each line: local date and time to the millisecond, seconds since boot
 * (suspend included), the program and its pid, a kind, then the details:
 *
 *   2026-12-22 18:30:49.123 b=8123.456 chess[4021] in dev1 SLOT=0 TRACKING_ID=57 X=812 Y=300 BTN_TOUCH=1
 *
 * Kinds: log (the app's own log lines), in (raw input, one line per input
 * frame), ev (what the app received), present (screen refreshes), guard
 * (someone else drew on the screen), file (files other programs opened or
 * wrote: Nickel opening a book, writing its database), kernel (kernel
 * messages), proc (processes started and ended), nickel (Nickel's CPU use),
 * power, light, net, input (grabs and releases), crash, app (start, exit).
 *
 * The file is appended to by every program (one write per line, so a crash
 * loses nothing) and rotated at 16 MB (trace.log -> trace.1.log). It holds touch and
 * stylus coordinates (handwriting can be rebuilt from it) and the names of the
 * books Nickel opens. It never leaves the device. INKAPP_TRACE=off turns it
 * off; INKAPP_TRACE=FILE writes elsewhere.
 */
#ifndef MB_PLATFORM_TRACE_H
#define MB_PLATFORM_TRACE_H

#include <stdbool.h>
#include <stddef.h>

/* Opens (appends to) path; app names the program in every line. */
bool trace_open(const char *path, const char *app);
void trace_close(void);
bool trace_on(void);
void trace_line(const char *kind, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
/* One raw input event as " NAME=value" (names for the touch, stylus and
 * button codes, numbers for the rest), into out. Returns the length. */
int trace_input_token(char *out, size_t n, int type, int code, int value);
/* For signal handlers: writes s as one line with write(2) only. */
void trace_signal_safe(const char *kind, const char *s);
/* On SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT: write the signal, the fault
 * address, pc, lr and code addresses found on the stack to the trace and to
 * stderr, call cleanup (signal-safe calls only), then die as before. */
void trace_install_crash_handler(void (*cleanup)(void));

#endif
