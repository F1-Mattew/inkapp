/* job.c - one background job in a child process (see platform.h). */
#include "platform.h"

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

static pid_t g_pid = -1;
static int   g_fd  = -1;
static bool  g_replay, g_replay_running;

void job_set_replay(bool on) { g_replay = on; }

bool platform_job_running(void) { return g_replay ? g_replay_running : g_pid > 0; }

int job_fd(void) { return g_fd; }

void platform_job_cancel(void)
{
	g_replay_running = false;
	if (g_pid > 0) {
		kill(g_pid, SIGKILL);
		waitpid(g_pid, NULL, 0);
	}
	if (g_fd >= 0) close(g_fd);
	g_pid = -1;
	g_fd  = -1;
}

bool platform_job_start(int (*fn)(void *arg), void *arg)
{
	platform_job_cancel();
	if (g_replay) {
		g_replay_running = true;
		return true;
	}
	int p[2];
	if (pipe(p) != 0) {
		LOG_ERR("job: pipe failed (%s)", strerror(errno));
		return false;
	}
	pid_t pid = fork();
	if (pid < 0) {
		LOG_ERR("job: fork failed (%s)", strerror(errno));
		close(p[0]);
		close(p[1]);
		return false;
	}
	if (pid == 0) {
#ifdef __linux__
		prctl(PR_SET_PDEATHSIG, SIGKILL); /* never outlive the app (it holds the input devices) */
#endif
		signal(SIGTERM, SIG_DFL);
		signal(SIGINT, SIG_DFL);
		signal(SIGHUP, SIG_DFL);
		signal(SIGALRM, SIG_IGN); /* the app's watchdog alarm is not ours */
		close(p[0]);
		int r = fn(arg);
		_exit(write(p[1], &r, sizeof r) == (ssize_t) sizeof r ? 0 : 1);
	}
	close(p[1]);
	g_pid = pid;
	g_fd  = p[0];
	return true;
}

bool job_collect(Event *ev)
{
	if (g_fd < 0) return false;
	int     r   = 0;
	ssize_t got = read(g_fd, &r, sizeof r);
	if (got < 0 && (errno == EAGAIN || errno == EINTR)) return false;
	if (got != (ssize_t) sizeof r) LOG_WARN("job: ended without a result");
	platform_job_cancel(); /* reaps the child */
	*ev = (Event) { .type = EV_JOB, .x = got == (ssize_t) sizeof r ? r : 0, .time = time_ms() };
	return true;
}
