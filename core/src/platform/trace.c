/* trace.c - see trace.h. */
#include "trace.h"

#include "../util/util.h"

#include <linux/input.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#define TRACE_MAX_BYTES (16L * 1024 * 1024)

static FILE *g_f;
static int   g_fd = -1;
static char  g_app[32];
static char  g_path[512];
static long  g_bytes;
static int   g_pid;

bool trace_on(void) { return g_f != NULL; }

static void log_to_trace(const char *level, const char *msg) { trace_line("log", "%s %s", level, msg); }

static void open_file(void)
{
	g_f = fopen(g_path, "ae"); /* not inherited by programs we start (logread) */
	if (!g_f) return;
	g_fd = fileno(g_f);
	fseek(g_f, 0, SEEK_END);
	g_bytes = ftell(g_f);
}

bool trace_open(const char *path, const char *app)
{
	if (g_f || !path || !*path || !strcmp(path, "off")) return false;
	snprintf(g_path, sizeof g_path, "%s", path);
	snprintf(g_app, sizeof g_app, "%s", app ? app : "?");
	g_pid     = (int) getpid();
	char *dir = xstrdup(path), *slash = strrchr(dir, '/');
	if (slash && slash != dir) {
		*slash = 0;
		dir_ensure(dir);
	}
	free(dir);
	open_file();
	if (!g_f) return false;
	log_set_hook(log_to_trace);
	return true;
}

void trace_close(void)
{
	if (!g_f) return;
	log_set_hook(NULL);
	fclose(g_f);
	g_f  = NULL;
	g_fd = -1;
}

static void rotate(void)
{
	char   old[600];
	size_t n = strlen(g_path);
	if (str_ends_with(g_path, ".log")) n -= 4;
	snprintf(old, sizeof old, "%.*s.1.log", (int) n, g_path);
	fclose(g_f);
	g_f  = NULL;
	g_fd = -1;
	rename(g_path, old); /* another program may have rotated already: fine either way */
	open_file();
}

static int stamp(char *buf, size_t n)
{
	struct timeval tv;
	gettimeofday(&tv, NULL);
	struct tm tm;
	time_t    t = tv.tv_sec;
	localtime_r(&t, &tm);
	struct timespec bt;
	clock_gettime(CLOCK_BOOTTIME, &bt);
	return snprintf(buf, n, "%04d-%02d-%02d %02d:%02d:%02d.%03d b=%ld.%03ld %s[%d] ", tm.tm_year + 1900, tm.tm_mon + 1,
	                tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec, (int) (tv.tv_usec / 1000), (long) bt.tv_sec,
	                bt.tv_nsec / 1000000, g_app, g_pid);
}

void trace_line(const char *kind, const char *fmt, ...)
{
	if (!g_f) return;
	char line[1200];
	int  n = stamp(line, sizeof line);
	n += snprintf(line + n, sizeof line - (size_t) n, "%s ", kind);
	va_list ap;
	va_start(ap, fmt);
	if (n < (int) sizeof line) n += vsnprintf(line + n, sizeof line - (size_t) n, fmt, ap);
	va_end(ap);
	if (n > (int) sizeof line - 2) n = (int) sizeof line - 2;
	line[n++] = '\n';
	/* one write(2) per line, O_APPEND: lines of several programs never mix,
	 * and a crash loses nothing */
	if (write(g_fd, line, (size_t) n) == n) g_bytes += n;
	if (g_bytes > TRACE_MAX_BYTES) rotate();
}

/* ---- input events ---- */

static const char *abs_name(int code)
{
	switch (code) {
	case ABS_X: return "X";
	case ABS_Y: return "Y";
	case ABS_PRESSURE: return "P";
	case ABS_DISTANCE: return "DIST";
	case ABS_TILT_X: return "TILTX";
	case ABS_TILT_Y: return "TILTY";
	case ABS_MT_SLOT: return "SLOT";
	case ABS_MT_TRACKING_ID: return "ID";
	case ABS_MT_POSITION_X: return "MX";
	case ABS_MT_POSITION_Y: return "MY";
	case ABS_MT_PRESSURE: return "MP";
	case ABS_MT_TOOL_TYPE: return "TOOL";
	case ABS_MT_TOUCH_MAJOR: return "MAJ";
	case ABS_MT_TOUCH_MINOR: return "MIN";
	case ABS_MT_WIDTH_MAJOR: return "WMAJ";
	case ABS_MT_ORIENTATION: return "ORI";
	default: return NULL;
	}
}

static const char *key_name(int code)
{
	switch (code) {
	case BTN_TOUCH: return "TOUCH";
	case BTN_TOOL_PEN: return "PEN";
	case BTN_TOOL_RUBBER: return "RUBBER";
	case BTN_TOOL_FINGER: return "FINGER";
	case BTN_STYLUS: return "STYLUS";
	case BTN_STYLUS2: return "STYLUS2";
	case KEY_POWER: return "POWER";
	case 59: return "COVER";
	case 193: case KEY_PAGEUP: return "PAGEUP";
	case 194: case KEY_PAGEDOWN: return "PAGEDOWN";
	default: return NULL;
	}
}

int trace_input_token(char *out, size_t n, int type, int code, int value)
{
	const char *nm = NULL;
	int         w;
	if (type == EV_ABS && (nm = abs_name(code))) w = snprintf(out, n, " %s=%d", nm, value);
	else if (type == EV_KEY && (nm = key_name(code))) w = snprintf(out, n, " %s=%d", nm, value);
	else if (type == EV_KEY) w = snprintf(out, n, " key%d=%d", code, value);
	else if (type == EV_ABS) w = snprintf(out, n, " abs%d=%d", code, value);
	else if (type == EV_MSC) w = snprintf(out, n, " msc%d=%d", code, value);
	else if (type == EV_SYN) w = snprintf(out, n, " syn%d", code);
	else w = snprintf(out, n, " t%d:%d=%d", type, code, value);
	if (w < 0 || n == 0) return 0;
	return w < (int) n ? w : (int) n - 1;
}

/* ---- signal-safe pieces ---- */

typedef struct {
	char   b[1024];
	size_t n;
} Buf;

static void put(Buf *b, const char *s)
{
	while (*s && b->n < sizeof b->b - 2) b->b[b->n++] = *s++;
	b->b[b->n] = 0;
}
static void put_hex(Buf *b, uintptr_t v)
{
	char tmp[2 + 2 * sizeof v + 1];
	int  i = (int) sizeof tmp - 1;
	tmp[i] = 0;
	do {
		tmp[--i] = "0123456789abcdef"[v & 15];
		v >>= 4;
	} while (v && i > 2);
	tmp[--i] = 'x';
	tmp[--i] = '0';
	put(b, tmp + i);
}
static void put_dec(Buf *b, long v)
{
	char          tmp[24];
	int           i   = (int) sizeof tmp - 1;
	bool          neg = v < 0;
	unsigned long u   = neg ? 0UL - (unsigned long) v : (unsigned long) v;
	tmp[i]            = 0;
	do {
		tmp[--i] = (char) ('0' + u % 10);
		u /= 10;
	} while (u && i > 1);
	if (neg) tmp[--i] = '-';
	put(b, tmp + i);
}

void trace_signal_safe(const char *kind, const char *s)
{
	if (g_fd < 0) return;
	Buf             b = { .n = 0 };
	struct timespec bt;
	clock_gettime(CLOCK_BOOTTIME, &bt); /* async-signal-safe */
	put(&b, "(signal) b=");
	put_dec(&b, (long) bt.tv_sec);
	put(&b, ".");
	char ms[4] = { (char) ('0' + bt.tv_nsec / 100000000), (char) ('0' + bt.tv_nsec / 10000000 % 10),
	               (char) ('0' + bt.tv_nsec / 1000000 % 10), 0 };
	put(&b, ms);
	put(&b, " ");
	put(&b, g_app);
	put(&b, "[");
	put_dec(&b, g_pid);
	put(&b, "] ");
	put(&b, kind);
	put(&b, " ");
	put(&b, s);
	b.b[b.n++] = '\n';
	if (write(g_fd, b.b, b.n) < 0) { /* nothing to do in a signal handler */ }
}

/* ---- crash handler ---- */

static void (*g_crash_cleanup)(void);

/* Bounds of the program's code, from the linker (static, non-PIE binaries:
 * the addresses map straight to `addr2line -e <unstripped binary>`). */
extern char __executable_start[] __attribute__((weak));
extern char etext[] __attribute__((weak));

static const char *sig_name(int sig)
{
	switch (sig) {
	case SIGSEGV: return "SIGSEGV";
	case SIGBUS: return "SIGBUS";
	case SIGILL: return "SIGILL";
	case SIGFPE: return "SIGFPE";
	case SIGABRT: return "SIGABRT";
	default: return "signal";
	}
}

static void on_crash(int sig, siginfo_t *si, void *ctx)
{
	Buf b = { .n = 0 };
	put(&b, sig_name(sig));
	put(&b, " addr=");
	put_hex(&b, (uintptr_t) si->si_addr);
	uintptr_t sp = 0;
#if defined(__arm__)
	ucontext_t *uc = ctx;
	put(&b, " pc=");
	put_hex(&b, uc->uc_mcontext.arm_pc);
	put(&b, " lr=");
	put_hex(&b, uc->uc_mcontext.arm_lr);
	sp = uc->uc_mcontext.arm_sp;
#elif defined(__x86_64__)
	ucontext_t *uc = ctx;
	put(&b, " pc=");
	put_hex(&b, (uintptr_t) uc->uc_mcontext.gregs[REG_RIP]);
	sp = (uintptr_t) uc->uc_mcontext.gregs[REG_RSP];
#elif defined(__aarch64__)
	ucontext_t *uc = ctx;
	put(&b, " pc=");
	put_hex(&b, uc->uc_mcontext.pc);
	put(&b, " lr=");
	put_hex(&b, uc->uc_mcontext.regs[30]);
	sp = uc->uc_mcontext.sp;
#else
	(void) ctx;
#endif
	/* code addresses found on the stack: a rough backtrace */
	if (sp && __executable_start && etext) {
		put(&b, " stack:");
		const uintptr_t *p     = (const uintptr_t *) sp;
		int              found = 0;
		for (int i = 0; i < 512 && found < 16; i++) {
			uintptr_t v = p[i];
			if (v >= (uintptr_t) __executable_start && v < (uintptr_t) etext) {
				put(&b, " ");
				put_hex(&b, v);
				found++;
			}
		}
	}
	trace_signal_safe("crash", b.b);
	static const char pre[] = "crash: ";
	if (write(2, pre, sizeof pre - 1) < 0 || write(2, b.b, b.n) < 0 || write(2, "\n", 1) < 0) { /* ignore */ }
	if (g_crash_cleanup) g_crash_cleanup(); /* release the input devices */
	signal(sig, SIG_DFL);
	raise(sig);
}

void trace_install_crash_handler(void (*cleanup)(void))
{
	g_crash_cleanup = cleanup;
	static char alt[32768];
	stack_t     ss = { .ss_sp = alt, .ss_size = sizeof alt };
	sigaltstack(&ss, NULL); /* a stack overflow still gets reported */
	struct sigaction sa = { 0 };
	sa.sa_sigaction     = on_crash;
	sa.sa_flags         = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
	int sigs[]          = { SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT };
	for (size_t i = 0; i < sizeof sigs / sizeof sigs[0]; i++) sigaction(sigs[i], &sa, NULL);
}
