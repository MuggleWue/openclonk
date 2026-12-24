/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 1998-2000, Matthes Bender
 * Copyright (c) 2001-2009, RedWolf Design GmbH, http://www.clonk.de/
 * Copyright (c) 2009-2016, The OpenClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

/* Main program entry point */

#include "C4Include.h"
#include "game/C4Game.h"
#include "game/C4Application.h"

#include "C4Version.h"
#include "network/C4Network2.h"

#if defined(OC_PLATFORM_MOBILE)
#include <SDL3/SDL_main.h>
#endif

#include <unistd.h>
#include <fcntl.h>

#ifdef HAVE_SYS_TYPES_H
#include <sys/types.h>
#endif
#ifdef HAVE_SIGNAL_H
#include <signal.h>
#endif

#ifdef HAVE_BACKWARD
#include <backward-cpp/backward.hpp>

#elif defined(HAVE_SIGNAL_H)
#include <signal.h>

#ifdef HAVE_EXECINFO_H
#include <execinfo.h>
#elif defined(OC_PLATFORM_ANDROID)
#include <dlfcn.h>
#include <unwind.h>

struct AndroidBacktrace { int fd; int depth; };

static _Unwind_Reason_Code WriteAndroidFrame(_Unwind_Context *context, void *data)
{
	auto *trace = static_cast<AndroidBacktrace *>(data);
	const uintptr_t pc = _Unwind_GetIP(context);
	if (!pc) return _URC_NO_REASON;
	Dl_info info{};
	const bool found = dladdr(reinterpret_cast<void *>(pc), &info) && info.dli_fname;
	char line[512];
	// The offset in the library is what addr2line and ndk-stack need.
	const int length = snprintf(line, sizeof(line), "#%02d pc %016llx %s (%s)\n", trace->depth,
		static_cast<unsigned long long>(found ? pc - reinterpret_cast<uintptr_t>(info.dli_fbase) : pc),
		found ? info.dli_fname : "?", found && info.dli_sname ? info.dli_sname : "?");
	if (length > 0) (void) !write(trace->fd, line, std::min<size_t>(length, sizeof(line) - 1));
	return ++trace->depth < 64 ? _URC_NO_REASON : _URC_END_OF_STACK;
}
#endif

static void crash_handler(int signo, siginfo_t * si, void *)
{
	static unsigned signal_count = 0;
	++signal_count;
	switch (signo)
	{
	case SIGINT: case SIGTERM: case SIGHUP:
		// The first signal quits normally. Quitting is not safe within a
		// signal handler, so only request it. A second one exits at once.
		if (signal_count < 2) {
			C4AbstractApp::RequestQuit();
			break;
		}
		[[fallthrough]];
	default:
		auto write_best_effort = [](int fd, const char *buf, size_t len) {
			while (len > 0) {
				ssize_t n = write(fd, buf, len);
				if (n <= 0) break;
				buf += n;
				len -= static_cast<size_t>(n);
			}
		};
		int logfd = STDERR_FILENO;
		for (;;)
		{
			// Print out the signal
			write_best_effort(logfd, C4VERSION ": Caught signal ", sizeof (C4VERSION ": Caught signal ") - 1);
			switch (signo)
			{
			case SIGBUS:  write_best_effort(logfd, "SIGBUS", sizeof ("SIGBUS") - 1); break;
			case SIGILL:  write_best_effort(logfd, "SIGILL", sizeof ("SIGILL") - 1); break;
			case SIGSEGV: write_best_effort(logfd, "SIGSEGV", sizeof ("SIGSEGV") - 1); break;
			case SIGABRT: write_best_effort(logfd, "SIGABRT", sizeof ("SIGABRT") - 1); break;
			case SIGINT:  write_best_effort(logfd, "SIGINT", sizeof ("SIGINT") - 1); break;
			case SIGHUP:  write_best_effort(logfd, "SIGHUP", sizeof ("SIGHUP") - 1); break;
			case SIGFPE:  write_best_effort(logfd, "SIGFPE", sizeof ("SIGFPE") - 1); break;
			case SIGTERM: write_best_effort(logfd, "SIGTERM", sizeof ("SIGTERM") - 1); break;
			}
			char hex[sizeof(void *) * 2];
			intptr_t x = reinterpret_cast<intptr_t>(si->si_addr);
			switch (signo)
			{
			case SIGILL: case SIGFPE: case SIGSEGV: case SIGBUS: case SIGTRAP:
				write_best_effort(logfd, " (0x", sizeof (" (0x") - 1);
				for (int i = sizeof(void *) * 2 - 1; i >= 0; --i)
				{
					if ((x & 0xf) > 9)
						hex[i] = 'a' + (x & 0xf) - 10;
					else
						hex[i] = '0' + (x & 0xf);
					x >>= 4;
				}
				write_best_effort(logfd, hex, sizeof (hex));
				write_best_effort(logfd, ")", sizeof (")") - 1);
				break;
			}
			write_best_effort(logfd, "\n", sizeof ("\n") - 1);
			if (logfd == STDERR_FILENO) logfd = GetLogFD();
			else break;
			if (logfd < 0) break;
		}
#ifdef HAVE_EXECINFO_H
		// Get the backtrace
		void *stack[100];
		int count = backtrace(stack, 100);
		// Print it out
		backtrace_symbols_fd (stack, count, STDERR_FILENO);
		// Also to the log file
		if (logfd >= 0)
			backtrace_symbols_fd (stack, count, logfd);
#elif defined(OC_PLATFORM_ANDROID)
		if (logfd >= 0)
		{
			AndroidBacktrace trace{logfd, 0};
			_Unwind_Backtrace(&WriteAndroidFrame, &trace);
		}
#endif
		// Bye.
		_exit(C4XRV_Failure);
	}
}
#endif // HAVE_SIGNAL_H

static void restart(char * argv[])
{
	// Close all file descriptors except stdin, stdout, stderr
	int open_max = sysconf (_SC_OPEN_MAX);
	for (int fd = 4; fd < open_max; fd++)
		fcntl (fd, F_SETFD, FD_CLOEXEC);
	// Execute the new engine
	execlp(argv[0], argv[0], static_cast<char *>(nullptr));
}

static int RunEngine(int argc, char * argv[])
{
	if (!geteuid())
	{
		printf("Do not run %s as root!\n", argc ? argv[0] : "this program");
		return C4XRV_Failure;
	}
#ifdef HAVE_BACKWARD
	backward::SignalHandling sh;
#elif defined(HAVE_SIGNAL_H)
	struct sigaction sa;
	sa.sa_sigaction = crash_handler;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_SIGINFO;
	// Quit the program when asked
	sigaction(SIGINT, &sa, nullptr);
	sigaction(SIGTERM, &sa, nullptr);
	sigaction(SIGHUP, &sa, nullptr);
	// Set up debugging facilities
	sa.sa_flags |= SA_RESETHAND;
	sigaction(SIGBUS, &sa, nullptr);
	sigaction(SIGILL, &sa, nullptr);
	sigaction(SIGSEGV, &sa, nullptr);
	sigaction(SIGABRT, &sa, nullptr);
	sigaction(SIGFPE, &sa, nullptr);
#endif
#ifdef HAVE_SIGNAL_H
	// Sending on a TCP connection the peer has just closed raises SIGPIPE,
	// which would end the program. The failed send is handled instead.
	signal(SIGPIPE, SIG_IGN);
#endif

	// Init application
	auto pApp = std::make_unique<C4Application>();
	C4Application &Application = *pApp;
	if (!Application.Init(argc, argv))
	{
		Application.Clear();
		return C4XRV_Failure;
	}
	// Execute application
	Application.Run();
	// free app stuff
	Application.Clear();
	if (Application.restartAtEnd) restart(argv);
	// Return exit code
	if (!Application.Game.GameOver) return C4XRV_Aborted;
	return C4XRV_Completed;
}

int main (int argc, char * argv[])
{
	const int result = RunEngine(argc, argv);
#ifdef OC_PLATFORM_IOS
	// iOS apps never return from the event loop; SDL would leave a black screen.
	exit(result);
#endif
	return result;
}
