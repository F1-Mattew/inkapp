/*
 * traced.c - inkapp-traced: watches the whole Kobo while inkapp programs run,
 * and for a while after, and writes what it sees to the system trace
 * (trace.h). The apps trace their own side (input they grabbed, what they
 * drew); this program traces everything else:
 *
 *   in       touches and buttons that nobody grabbed: Nickel gets these
 *            (between two programs, after the last one quit)
 *   file     files Nickel opens and closes (a book opening), and changes to
 *            its database and settings files (size and time only: their
 *            content is never read)
 *   screen   framebuffer changes, wherever they come from (Nickel drawing
 *            behind or after an app)
 *   proc     processes starting and ending (with their command line)
 *   nickel   Nickel's CPU use when it is busy, its state
 *   kernel   kernel messages (/dev/kmsg)
 *   syslog   the system log (logread -f): Nickel and the other Kobo
 *            programs write there
 *   power    suspend and resume, battery and charger
 *   sys      front light, Wi-Fi
 *   storage  who has files open on the shared storage, at the start and when
 *            the cable comes: one that keeps it open while Nickel shares it
 *            over USB makes the computer read old contents
 *
 * Started in the background by the launch scripts (inkapp.sh, mathlab.sh,
 * chess.sh). Only one runs at a time (a lock file). It stays while a process
 * whose command line contains one of the --while strings exists, then
 * --tail seconds more, to see what Nickel does once the apps are gone.
 *
 *   inkapp-traced [--trace FILE] [--while TEXT]... [--tail S] [--for S]
 */
#include "../trace.h"
#include "../../util/util.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAX_IN 12
#define MAX_PROCS 768
#define MAX_FILES 256
#define MAX_SYS 48
#define MAX_WHILE 8

static volatile sig_atomic_t g_stop;
static void                  on_signal(int sig) { g_stop = sig; }

static long long ms_of(clockid_t id)
{
	struct timespec ts;
	clock_gettime(id, &ts);
	return (long long) ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

/* Reads a small text file, trailing newline removed. */
static bool read_small(const char *path, char *buf, size_t n)
{
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return false;
	ssize_t got = read(fd, buf, n - 1);
	close(fd);
	if (got < 0) return false;
	buf[got] = 0;
	while (got > 0 && (buf[got - 1] == '\n' || buf[got - 1] == ' ')) buf[--got] = 0;
	return true;
}

/* ---- input nobody grabbed ---- */

typedef struct {
	int  fd;
	char name[64];
	char frame[480];
	int  frame_n;
} In;
static In  g_in[MAX_IN];
static int g_nin;

static void open_inputs(void)
{
	for (int i = 0; i < 32 && g_nin < MAX_IN; i++) {
		char path[48], name[64] = "?";
		snprintf(path, sizeof path, "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) continue;
		ioctl(fd, EVIOCGNAME(sizeof name), name);
		/* the accelerometer reports all the time: its only use would be
		 * the screen orientation, which the apps do not follow */
		if (strstr(name, "accel")) {
			trace_line("input", "event%d \"%s\": not traced (accelerometer)", i, name);
			close(fd);
			continue;
		}
		In *in = &g_in[g_nin++];
		memset(in, 0, sizeof *in);
		in->fd = fd;
		snprintf(in->name, sizeof in->name, "%s", name);
		trace_line("input", "event%d \"%s\": watched as d%d (only what nobody grabbed arrives here)", i, name,
		           g_nin - 1);
	}
}

typedef struct {
	unsigned long sec, usec;
	uint16_t      type, code;
	int32_t       value;
} RawEvent;

static void read_input(int k)
{
	In      *in = &g_in[k];
	RawEvent buf[64];
	ssize_t  got;
	while ((got = read(in->fd, buf, sizeof buf)) > 0) {
		for (size_t i = 0; i < (size_t) got / sizeof(RawEvent); i++) {
			const RawEvent *ev = &buf[i];
			if (ev->type == EV_SYN && ev->code == SYN_REPORT) {
				if (in->frame_n) trace_line("in", "d%d%s (not grabbed: Nickel gets it)", k, in->frame);
				in->frame_n = 0;
				continue;
			}
			if (in->frame_n < (int) sizeof in->frame - 24)
				in->frame_n += trace_input_token(in->frame + in->frame_n, sizeof in->frame - (size_t) in->frame_n,
				                                 ev->type, ev->code, ev->value);
		}
	}
	if (got < 0 && errno == ENODEV) {
		trace_line("input", "d%d \"%s\" is gone", k, in->name);
		close(in->fd);
		in->fd = -1;
	}
}

/* ---- kernel messages ---- */

static int g_kmsg = -1;

static void read_kmsg(void)
{
	char rec[1024];
	for (;;) {
		ssize_t n = read(g_kmsg, rec, sizeof rec - 1);
		if (n < 0) {
			if (errno == EPIPE) continue; /* overwritten while we read: next record */
			return;
		}
		if (n == 0) return;
		rec[n] = 0;
		/* "prio,seq,usec,flags;text\n" followed by " KEY=value" lines */
		char *nl = strchr(rec, '\n');
		if (nl) *nl = 0;
		char *semi = strchr(rec, ';');
		if (!semi) continue;
		*semi = 0;
		unsigned long long usec = 0;
		int                prio = 0;
		sscanf(rec, "%d,%*u,%llu", &prio, &usec);
		trace_line("kernel", "[%llu.%03llu] %s", usec / 1000000, usec / 1000 % 1000, semi + 1);
	}
}

/* ---- framebuffer ---- */

static const uint8_t *g_fb;
static size_t         g_fb_len;
static struct fb_var_screeninfo g_var;
static struct fb_fix_screeninfo g_fix;
static uint8_t       *g_fb_prev;
static int            g_fb_cols, g_fb_rows;
enum { FB_SX = 16, FB_SY = 16 };

static void open_fb(void)
{
	int fd = open("/dev/fb0", O_RDONLY | O_CLOEXEC);
	if (fd < 0) return;
	if (ioctl(fd, FBIOGET_VSCREENINFO, &g_var) == 0 && ioctl(fd, FBIOGET_FSCREENINFO, &g_fix) == 0 &&
	    (g_var.bits_per_pixel == 32 || g_var.bits_per_pixel == 16 || g_var.bits_per_pixel == 8)) {
		void *p = mmap(NULL, g_fix.smem_len, PROT_READ, MAP_SHARED, fd, 0);
		if (p != MAP_FAILED) {
			g_fb     = p;
			g_fb_len = g_fix.smem_len;
		}
	}
	close(fd);
	if (!g_fb) {
		trace_line("screen", "framebuffer not readable: screen changes are not traced");
		return;
	}
	g_fb_cols = (int) (g_var.xres + FB_SX - 1) / FB_SX;
	g_fb_rows = (int) (g_var.yres + FB_SY - 1) / FB_SY;
	g_fb_prev = calloc((size_t) g_fb_cols * (size_t) g_fb_rows, 1);
	trace_line("screen", "framebuffer %ux%u %u bpp, rotate %u: changes traced on a %dx%d grid", g_var.xres, g_var.yres,
	           g_var.bits_per_pixel, g_var.rotate, g_fb_cols, g_fb_rows);
}

static int fb_value(int x, int y)
{
	size_t off = (size_t) (y + (int) g_var.yoffset) * g_fix.line_length + (size_t) x * (g_var.bits_per_pixel / 8);
	if (off + 4 > g_fb_len) return 0;
	if (g_var.bits_per_pixel == 32) return g_fb[off + 1]; /* green */
	if (g_var.bits_per_pixel == 16) return g_fb[off + 1] & 0xf8;
	return g_fb[off];
}

static void watch_fb(bool first)
{
	if (!g_fb) return;
	int changed = 0, minx = INT32_MAX, miny = INT32_MAX, maxx = -1, maxy = -1, dark = 0;
	for (int r = 0; r < g_fb_rows; r++)
		for (int c = 0; c < g_fb_cols; c++) {
			int      v = fb_value(c * FB_SX, r * FB_SY);
			uint8_t *p = &g_fb_prev[r * g_fb_cols + c];
			dark += v < 128;
			if (!first && abs(v - *p) > 24) {
				changed++;
				minx = MB_MIN(minx, c);
				maxx = MB_MAX(maxx, c);
				miny = MB_MIN(miny, r);
				maxy = MB_MAX(maxy, r);
			}
			*p = (uint8_t) v;
		}
	int total = g_fb_cols * g_fb_rows;
	if (changed)
		trace_line("screen", "changed %d.%d%% in %d,%d %dx%d (dark now %d%%)", changed * 100 / total,
		           changed * 1000 / total % 10, minx * FB_SX, miny * FB_SY, (maxx - minx + 1) * FB_SX,
		           (maxy - miny + 1) * FB_SY, dark * 100 / total);
}

/* ---- processes ---- */

typedef struct {
	int       pid;
	long long start; /* clock ticks after boot: tells a reused pid apart */
	char      comm[20];
	bool      seen;
	bool      watched; /* matches --while */
} Proc;
static Proc g_procs[MAX_PROCS];
static int  g_nprocs;
static int  g_nickel = -1;
static const char *g_while[MAX_WHILE];
static int  g_nwhile;

static bool proc_stat(int pid, char *comm, size_t n, int *ppid, char *state, long long *start, long long *cpu)
{
	char path[64], buf[1024];
	snprintf(path, sizeof path, "/proc/%d/stat", pid);
	if (!read_small(path, buf, sizeof buf)) return false;
	char *l = strchr(buf, '('), *r = strrchr(buf, ')');
	if (!l || !r) return false;
	snprintf(comm, n, "%.*s", (int) (r - l - 1), l + 1);
	/* after ")": state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt utime stime cutime cstime
	 * priority nice threads itrealvalue starttime */
	unsigned long long ut = 0, st = 0, sta = 0;
	int                pp = 0;
	char               s  = '?';
	if (sscanf(r + 2, "%c %d %*d %*d %*d %*d %*u %*u %*u %*u %*u %llu %llu %*d %*d %*d %*d %*d %*d %llu", &s, &pp, &ut,
	           &st, &sta) < 5)
		return false;
	if (ppid) *ppid = pp;
	if (state) *state = s;
	if (start) *start = (long long) sta;
	if (cpu) *cpu = (long long) (ut + st);
	return true;
}

static void proc_cmdline(int pid, char *out, size_t n)
{
	char path[64];
	snprintf(path, sizeof path, "/proc/%d/cmdline", pid);
	out[0] = 0;
	int fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0) return;
	ssize_t got = read(fd, out, n - 1);
	close(fd);
	if (got <= 0) {
		out[0] = 0;
		return;
	}
	out[got] = 0;
	for (ssize_t i = 0; i < got; i++)
		if (out[i] == 0 || out[i] == '\n') out[i] = ' ';
	while (got > 0 && out[got - 1] == ' ') out[--got] = 0;
}

static Proc *proc_find(int pid)
{
	for (int i = 0; i < g_nprocs; i++)
		if (g_procs[i].pid == pid) return &g_procs[i];
	return NULL;
}

/* Returns true while a --while process runs. */
static bool scan_procs(bool first)
{
	for (int i = 0; i < g_nprocs; i++) g_procs[i].seen = false;
	bool watched = false;
	int  self    = (int) getpid();
	DIR *d       = opendir("/proc");
	if (!d) return true;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (!isdigit((unsigned char) e->d_name[0])) continue;
		int       pid = atoi(e->d_name), ppid = 0;
		char      comm[20], state;
		long long start;
		if (pid == self || !proc_stat(pid, comm, sizeof comm, &ppid, &state, &start, NULL)) continue;
		Proc *p = proc_find(pid);
		if (p && p->start != start) {
			trace_line("proc", "end %d %s", p->pid, p->comm);
			p->pid = -1;
			p      = NULL;
		}
		if (!p) {
			char cmd[300];
			proc_cmdline(pid, cmd, sizeof cmd);
			if (!cmd[0]) continue; /* kernel thread */
			if (g_nprocs >= MAX_PROCS) {
				/* reuse a dead entry */
				for (int i = 0; i < g_nprocs && !p; i++)
					if (g_procs[i].pid < 0) p = &g_procs[i];
				if (!p) continue;
			} else {
				p = &g_procs[g_nprocs++];
			}
			memset(p, 0, sizeof *p);
			p->pid   = pid;
			p->start = start;
			snprintf(p->comm, sizeof p->comm, "%s", comm);
			for (int w = 0; w < g_nwhile; w++) p->watched |= strstr(cmd, g_while[w]) != NULL;
			trace_line("proc", "%s %d (parent %d) %s", first ? "running" : "start", pid, ppid, cmd);
			if (!strcmp(comm, "nickel")) {
				if (g_nickel != pid) trace_line("nickel", "Nickel is pid %d", pid);
				g_nickel = pid;
			}
		} else if (strcmp(p->comm, comm)) { /* same process, new program (exec) */
			char cmd[300];
			proc_cmdline(pid, cmd, sizeof cmd);
			snprintf(p->comm, sizeof p->comm, "%s", comm);
			p->watched = false;
			for (int w = 0; w < g_nwhile; w++) p->watched |= strstr(cmd, g_while[w]) != NULL;
			trace_line("proc", "exec %d %s", pid, cmd);
		}
		p->seen = true;
		watched |= p->watched;
	}
	closedir(d);
	for (int i = 0; i < g_nprocs; i++) {
		Proc *p = &g_procs[i];
		if (p->pid < 0 || p->seen) continue;
		trace_line("proc", "end %d %s", p->pid, p->comm);
		if (p->pid == g_nickel) {
			trace_line("nickel", "Nickel (pid %d) is gone", p->pid);
			g_nickel = -1;
		}
		p->pid = -1;
	}
	/* compact */
	int k = 0;
	for (int i = 0; i < g_nprocs; i++)
		if (g_procs[i].pid >= 0) g_procs[k++] = g_procs[i];
	g_nprocs = k;
	return watched;
}

/* ---- Nickel: open files, CPU ---- */

static char *g_files[MAX_FILES];
static int   g_nfiles;

static bool interesting_file(const char *t)
{
	/* sockets, pipes, anon inodes and the shared libraries Nickel maps are noise */
	return t[0] == '/' && strncmp(t, "/proc/", 6) && strncmp(t, "/sys/", 5) && !strstr(t, ".so");
}

static bool g_usb; /* a cable was plugged in: storage about to be shared */

/* Programs using the storage. After it was shared once, a file left open since
 * before that has a path without the mount point in front. */
static void trace_storage_users(const char *onboard)
{
	struct stat root;
	DIR        *procs = stat(onboard, &root) == 0 ? opendir("/proc") : NULL;
	if (!procs) return;
	struct dirent *p;
	while ((p = readdir(procs))) {
		int pid = atoi(p->d_name);
		if (pid <= 0 || pid == getpid()) continue;
		char dir[64], first[512] = "";
		int  uses = 0, left = 0;
		snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
		DIR           *fds = opendir(dir);
		struct dirent *e;
		static const char *const own[] = { "cwd", "exe" };
		for (int i = 0; i < 2 || (fds && (e = readdir(fds))); i++) {
			char        link[400], target[512];
			struct stat st;
			if (i < 2) snprintf(link, sizeof link, "/proc/%d/%s", pid, own[i]);
			else snprintf(link, sizeof link, "%s/%s", dir, e->d_name);
			ssize_t n = stat(link, &st) == 0 && st.st_dev == root.st_dev ? readlink(link, target, sizeof target - 1) : 0;
			if (n <= 0) continue;
			target[n]   = 0;
			bool behind = !str_starts_with(target, onboard);
			if (!uses++ || (behind && !left)) snprintf(first, sizeof first, "%s", target);
			left += behind;
		}
		if (fds) closedir(fds);
		char comm[64] = "?";
		if (uses && proc_stat(pid, comm, sizeof comm, NULL, NULL, NULL, NULL))
			trace_line("storage", "%s[%d] uses it %d time(s), %d from before it was last shared: %s", comm, pid, uses, left, first);
	}
	closedir(procs);
}

static void watch_nickel_files(bool first)
{
	if (g_nickel < 0) return;
	char dir[64];
	snprintf(dir, sizeof dir, "/proc/%d/fd", g_nickel);
	DIR *d = opendir(dir);
	if (!d) return;
	char *now[MAX_FILES];
	int   nnow = 0;
	struct dirent *e;
	while ((e = readdir(d)) && nnow < MAX_FILES) {
		if (e->d_name[0] == '.') continue;
		char link[400], target[512];
		snprintf(link, sizeof link, "%s/%s", dir, e->d_name);
		ssize_t n = readlink(link, target, sizeof target - 1);
		if (n <= 0) continue;
		target[n] = 0;
		if (!interesting_file(target)) continue;
		bool dup = false;
		for (int i = 0; i < nnow && !dup; i++) dup = !strcmp(now[i], target);
		if (!dup) now[nnow++] = xstrdup(target);
	}
	closedir(d);
	for (int i = 0; i < nnow; i++) {
		bool known = false;
		for (int j = 0; j < g_nfiles && !known; j++) known = !strcmp(g_files[j], now[i]);
		if (!known) trace_line("file", "nickel %s %s", first ? "has open" : "opened", now[i]);
	}
	for (int j = 0; j < g_nfiles; j++) {
		bool still = false;
		for (int i = 0; i < nnow && !still; i++) still = !strcmp(g_files[j], now[i]);
		if (!still) {
			trace_line("file", "nickel closed %s", g_files[j]);
			/* Nickel closes its library only to share the storage over USB
			 * (seen on 22 Dec 2026, 4 s after the cable): we must be gone */
			if (strstr(g_files[j], "/KoboReader.sqlite") && !strchr(strrchr(g_files[j], '/'), '-')) g_usb = true;
		}
		free(g_files[j]);
	}
	memcpy(g_files, now, sizeof(char *) * (size_t) nnow);
	g_nfiles = nnow;
}

static void watch_nickel_cpu(void)
{
	static long long last_cpu = -1, last_ms;
	static char      last_state;
	if (g_nickel < 0) {
		last_cpu = -1;
		return;
	}
	char      comm[20], state;
	long long cpu, now = ms_of(CLOCK_MONOTONIC);
	if (!proc_stat(g_nickel, comm, sizeof comm, NULL, &state, NULL, &cpu)) return;
	if (state != last_state && (state == 'T' || state == 'D' || state == 'Z' || last_state == 'T'))
		trace_line("nickel", "state %c", state);
	last_state = state;
	if (last_cpu >= 0 && now > last_ms) {
		long hz  = sysconf(_SC_CLK_TCK);
		int  pct = (int) ((cpu - last_cpu) * 1000 * 100 / (hz > 0 ? hz : 100) / (now - last_ms));
		if (pct >= 15) trace_line("nickel", "busy: %d%% CPU", pct);
	}
	last_cpu = cpu;
	last_ms  = now;
}

/* ---- sysfs values and files ---- */

typedef struct {
	char path[400];
	char label[48];
	char value[64];
} SysVal;
static SysVal g_sys[MAX_SYS];
static int    g_nsys;

static void add_sys(const char *path, const char *label)
{
	if (g_nsys >= MAX_SYS || access(path, R_OK) != 0) return;
	SysVal *v = &g_sys[g_nsys++];
	snprintf(v->path, sizeof v->path, "%s", path);
	snprintf(v->label, sizeof v->label, "%s", label);
	read_small(path, v->value, sizeof v->value);
	trace_line("sys", "%s = %s", v->label, v->value);
}

static void add_sys_dir(const char *dir, const char *const *names, const char *kind)
{
	DIR *d = opendir(dir);
	if (!d) return;
	struct dirent *e;
	while ((e = readdir(d))) {
		if (e->d_name[0] == '.') continue;
		for (int i = 0; names[i]; i++) {
			char path[400], label[48];
			snprintf(path, sizeof path, "%s/%s/%s", dir, e->d_name, names[i]);
			snprintf(label, sizeof label, "%s %.20s %s", kind, e->d_name, names[i]);
			add_sys(path, label);
		}
	}
	closedir(d);
}

/* A cable plugged in: Nickel will want to share /mnt/onboard over USB, and
 * our open trace file would hold it. Stop. */
static void watch_sys(void)
{
	for (int i = 0; i < g_nsys; i++) {
		char v[64];
		if (!read_small(g_sys[i].path, v, sizeof v) || !strcmp(v, g_sys[i].value)) continue;
		bool power = !strncmp(g_sys[i].label, "power", 5);
		trace_line(power ? "power" : "sys", "%s: %s -> %s", g_sys[i].label, g_sys[i].value, v);
		/* "online" goes from 0 to 1 or 2 (seen: 2 for the computer's USB
		 * port); any change to a non-zero value counts, so that plugging the
		 * computer in while on a charger counts too */
		if (power && strstr(g_sys[i].label, " online") && strcmp(v, "0")) g_usb = true;
		snprintf(g_sys[i].value, sizeof g_sys[i].value, "%s", v);
	}
}

typedef struct {
	char      path[200];
	long long size, mtime;
	bool      exists;
} Watched;
static Watched g_watch[8];
static int     g_nwatch;

static void add_watch(const char *path)
{
	if (g_nwatch >= 8) return;
	Watched *w = &g_watch[g_nwatch++];
	snprintf(w->path, sizeof w->path, "%s", path);
	struct stat st;
	w->exists = stat(path, &st) == 0;
	w->size   = w->exists ? (long long) st.st_size : 0;
	w->mtime  = w->exists ? (long long) st.st_mtime : 0;
}

static void watch_files(void)
{
	for (int i = 0; i < g_nwatch; i++) {
		Watched    *w = &g_watch[i];
		struct stat st;
		bool        ex = stat(w->path, &st) == 0;
		if (ex == w->exists && (!ex || ((long long) st.st_size == w->size && (long long) st.st_mtime == w->mtime)))
			continue;
		const char *name = strrchr(w->path, '/') ? strrchr(w->path, '/') + 1 : w->path;
		if (!ex) trace_line("file", "%s deleted", name);
		else if (!w->exists) trace_line("file", "%s created (%lld bytes)", name, (long long) st.st_size);
		else trace_line("file", "%s written: %lld -> %lld bytes", name, w->size, (long long) st.st_size);
		w->exists = ex;
		w->size   = ex ? (long long) st.st_size : 0;
		w->mtime  = ex ? (long long) st.st_mtime : 0;
	}
}

/* ---- system log ---- */

static int       g_syslog = -1;
static pid_t     g_syslog_pid;
static char      g_syslog_buf[4096];
static size_t    g_syslog_n;
static bool      g_syslog_live; /* past the dump of older lines logread -f starts with */
static int       g_syslog_skipped;
static long long g_syslog_last;

static void open_syslog(void)
{
	int p[2];
	if (pipe(p) != 0) return;
	pid_t pid = fork();
	if (pid < 0) {
		close(p[0]);
		close(p[1]);
		return;
	}
	if (pid == 0) {
		prctl(PR_SET_PDEATHSIG, SIGTERM);
		dup2(p[1], 1);
		int null = open("/dev/null", O_WRONLY);
		if (null >= 0) dup2(null, 2);
		close(p[0]);
		execlp("logread", "logread", "-f", (char *) NULL);
		_exit(127);
	}
	close(p[1]);
	fcntl(p[0], F_SETFL, O_NONBLOCK);
	fcntl(p[0], F_SETFD, FD_CLOEXEC);
	g_syslog      = p[0];
	g_syslog_pid  = pid;
	g_syslog_last = ms_of(CLOCK_MONOTONIC);
}

static void read_syslog(void)
{
	for (;;) {
		ssize_t got = read(g_syslog, g_syslog_buf + g_syslog_n, sizeof g_syslog_buf - 1 - g_syslog_n);
		if (got == 0) { /* logread ended */
			close(g_syslog);
			g_syslog = -1;
			trace_line("syslog", "logread ended (or is missing): the system log is no longer traced");
			return;
		}
		if (got < 0) return;
		g_syslog_last = ms_of(CLOCK_MONOTONIC);
		g_syslog_n += (size_t) got;
		g_syslog_buf[g_syslog_n] = 0;
		char *line = g_syslog_buf, *nl;
		while ((nl = strchr(line, '\n'))) {
			*nl = 0;
			if (!g_syslog_live) g_syslog_skipped++;
			else if (*line) trace_line("syslog", "%s", line);
			line = nl + 1;
		}
		size_t rest = g_syslog_n - (size_t) (line - g_syslog_buf);
		if (rest == sizeof g_syslog_buf - 1) { /* a line longer than the buffer */
			if (g_syslog_live) trace_line("syslog", "%s", g_syslog_buf);
			rest = 0;
		}
		memmove(g_syslog_buf, line, rest);
		g_syslog_n = rest;
	}
}

/* logread -f first prints the whole buffer: those lines are older than us.
 * Once it has been quiet for 300 ms, what comes is new. */
static void syslog_tick(long long now)
{
	if (g_syslog < 0 || g_syslog_live || now - g_syslog_last < 300) return;
	g_syslog_live = true;
	trace_line("syslog", "following the system log (%d older line(s) not copied)", g_syslog_skipped);
}

/* ---- main ---- */

static void log_context(void)
{
	char buf[256];
	if (read_small("/proc/loadavg", buf, sizeof buf)) trace_line("sys", "load %s", buf);
	FILE *f = fopen("/proc/meminfo", "r");
	if (f) {
		char line[128];
		long total = 0, avail = 0;
		while (fgets(line, sizeof line, f)) {
			sscanf(line, "MemTotal: %ld", &total);
			sscanf(line, "MemAvailable: %ld", &avail);
		}
		fclose(f);
		trace_line("sys", "memory %ld MB, %ld MB available", total / 1024, avail / 1024);
	}
	const char *logs[] = { "/var/log/messages", "/sbin/logread", "/usr/bin/logread", "/bin/logread", "/dev/log", NULL };
	char        have[256] = "";
	for (int i = 0; logs[i]; i++)
		if (access(logs[i], F_OK) == 0) snprintf(have + strlen(have), sizeof have - strlen(have), " %s", logs[i]);
	trace_line("sys", "system log:%s", have[0] ? have : " none found (Nickel's own logging is not available)");
}

int main(int argc, char **argv)
{
	const char *trace = getenv("INKAPP_TRACE"), *onboard = "/mnt/onboard", *lock = "/tmp/inkapp-traced.lock";
	int         tail = 60, run_for = 0;
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--trace") && i + 1 < argc) trace = argv[++i];
		else if (!strcmp(argv[i], "--while") && i + 1 < argc && g_nwhile < MAX_WHILE) g_while[g_nwhile++] = argv[++i];
		else if (!strcmp(argv[i], "--tail") && i + 1 < argc) tail = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--for") && i + 1 < argc) run_for = atoi(argv[++i]);
		else if (!strcmp(argv[i], "--onboard") && i + 1 < argc) onboard = argv[++i];
		else if (!strcmp(argv[i], "--lock") && i + 1 < argc) lock = argv[++i];
		else {
			fprintf(stderr, "usage: inkapp-traced [--trace FILE] [--while TEXT]... [--tail S] [--for S]\n");
			return 2;
		}
	}
	if (!trace) trace = "/mnt/onboard/.adds/inkapp-trace/trace.log";
	if (!strcmp(trace, "off")) return 0;
	if (!g_nwhile) {
		g_while[g_nwhile++] = "/.adds/inkapp/";
		g_while[g_nwhile++] = "/.adds/mathlab/";
		g_while[g_nwhile++] = "/.adds/mathbook/"; /* the old Math Workbook, kept as an archive */
	}
	int lfd = open(lock, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (lfd < 0 || flock(lfd, LOCK_EX | LOCK_NB) != 0) return 0; /* another one is watching */
	log_set_name("traced");
	if (!trace_open(trace, "traced")) return 1;
	trace_install_crash_handler(NULL);
	struct sigaction sa = { 0 };
	sa.sa_handler       = on_signal;
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
	signal(SIGPIPE, SIG_IGN);

	trace_line("traced", "start: watching while a process matches one of the lines below, then %d s", tail);
	for (int i = 0; i < g_nwhile; i++) trace_line("traced", "  %s", g_while[i]);
	log_context();
	open_inputs();
	g_kmsg = open("/dev/kmsg", O_RDONLY | O_NONBLOCK | O_CLOEXEC);
	if (g_kmsg >= 0) lseek(g_kmsg, 0, SEEK_END); /* only what happens from now on */
	else trace_line("kernel", "/dev/kmsg not readable: kernel messages are not traced");
	open_fb();
	watch_fb(true);
	static const char *const pw[] = { "status", "capacity", "online", NULL };
	static const char *const bl[] = { "brightness", "color", NULL };
	static const char *const nt[] = { "operstate", NULL };
	const char *sysfs = getenv("INKAPP_SYSFS"); /* tests only: a stand-in for /sys */
	char        sd[3][200];
	snprintf(sd[0], sizeof sd[0], "%s/class/power_supply", sysfs ? sysfs : "/sys");
	snprintf(sd[1], sizeof sd[1], "%s/class/backlight", sysfs ? sysfs : "/sys");
	snprintf(sd[2], sizeof sd[2], "%s/class/net", sysfs ? sysfs : "/sys");
	add_sys_dir(sd[0], pw, "power");
	add_sys_dir(sd[1], bl, "light");
	add_sys_dir(sd[2], nt, "net");
	const char *files[] = { ".kobo/KoboReader.sqlite", ".kobo/KoboReader.sqlite-wal", ".kobo/KoboReader.sqlite-journal",
		                    ".kobo/BookReader.sqlite", ".kobo/Kobo/Kobo eReader.conf", NULL };
	for (int i = 0; files[i]; i++) {
		char p[200];
		snprintf(p, sizeof p, "%s/%s", onboard, files[i]);
		add_watch(p);
	}
	scan_procs(true);
	watch_nickel_files(true);
	trace_storage_users(onboard);
	if (chdir("/") != 0) { /* keep nothing busy on /mnt/onboard but the trace file */ }

	open_syslog();
	/* the tail counts real time, sleep included (CLOCK_MONOTONIC stops while suspended) */
	long long start = ms_of(CLOCK_MONOTONIC), last_watched = ms_of(CLOCK_BOOTTIME), next_fast = 0, next_slow = 0;
	long long sleep_off = ms_of(CLOCK_BOOTTIME) - start;
	while (!g_stop) {
		struct pollfd pfd[MAX_IN + 2];
		int           map[MAX_IN + 2], n = 0;
		for (int i = 0; i < g_nin; i++)
			if (g_in[i].fd >= 0) {
				pfd[n] = (struct pollfd) { .fd = g_in[i].fd, .events = POLLIN };
				map[n++] = i;
			}
		if (g_kmsg >= 0) {
			pfd[n] = (struct pollfd) { .fd = g_kmsg, .events = POLLIN };
			map[n++] = -1;
		}
		if (g_syslog >= 0) {
			pfd[n] = (struct pollfd) { .fd = g_syslog, .events = POLLIN };
			map[n++] = -2;
		}
		int got = poll(pfd, (nfds_t) n, 250);
		for (int i = 0; got > 0 && i < n; i++) {
			if (!(pfd[i].revents & (POLLIN | POLLERR | POLLHUP))) continue;
			if (map[i] == -1) read_kmsg();
			else if (map[i] == -2) read_syslog();
			else read_input(map[i]);
		}
		long long now = ms_of(CLOCK_MONOTONIC);
		long long off = ms_of(CLOCK_BOOTTIME) - now;
		if (off - sleep_off > 1500) trace_line("power", "the device was suspended for %lld.%lld s", (off - sleep_off) / 1000, (off - sleep_off) / 100 % 10);
		sleep_off = off;
		syslog_tick(now);
		if (now >= next_fast) { /* twice a second */
			next_fast = now + 500;
			watch_fb(false);
			watch_nickel_files(false);
			if (g_usb) {
				trace_line("traced", "Nickel is sharing the storage over USB: stopping");
				break;
			}
		}
		if (now >= next_slow) { /* once a second */
			next_slow = now + 1000;
			long long boot = ms_of(CLOCK_BOOTTIME);
			if (scan_procs(false)) last_watched = boot;
			watch_nickel_cpu();
			watch_sys();
			watch_files();
			if (g_usb) {
				trace_line("traced", "a cable was plugged in: stopping, so that the storage can be shared over USB");
				break;
			}
			if (boot - last_watched > (long long) tail * 1000) {
				trace_line("traced", "no inkapp program for %d s: stopping", tail);
				break;
			}
		}
		if (run_for && now - start >= (long long) run_for * 1000) break;
	}
	if (g_syslog_pid > 0) kill(g_syslog_pid, SIGTERM);
	if (g_stop) trace_line("traced", "signal %d: stopping", (int) g_stop);
	if (g_usb) trace_storage_users(onboard);
	trace_line("traced", "stop");
	disk_forget_cache(); /* if an app crashed, nobody else did it */
	return 0;
}
