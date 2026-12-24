/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2008-2009, RedWolf Design GmbH, http://www.clonk.de/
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

// An inotify wrapper

#ifndef STD_FILE_MONITOR_H_INC
#define STD_FILE_MONITOR_H_INC

#include "network/C4InteractiveThread.h"
#include "platform/StdScheduler.h"

class C4FileMonitor: public StdSchedulerProc, public C4InteractiveThread::Callback
{

public:

	typedef void (*ChangeNotify)(const char *, const char *);

	C4FileMonitor(ChangeNotify pCallback);
	~C4FileMonitor() override;

	void StartMonitoring();
	void AddDirectory(const char *szDir);

	// StdSchedulerProc:
	bool Execute(int iTimeout = -1, pollfd * = nullptr) override;

	// Signal for calling Execute()
	void GetFDs(std::vector<struct pollfd> & FDs) override;

	// C4InteractiveThread::Callback:
	void OnThreadEvent(C4InteractiveEventType eEvent, void *pEventData) override;

private:

	bool fStarted;
	ChangeNotify pCallback;

#ifdef HAVE_SYS_INOTIFY_H
	int fd;
	CStdCSec watch_descriptors_lock; // used by the main thread and the thread of Execute
	std::map<int, std::string> watch_descriptors;
#endif
};

#endif // STD_FILE_MONITOR_H_INC
