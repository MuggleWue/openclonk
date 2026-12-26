/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

// Encrypted requests (https) of the iPhone and iPad app. They use the encryption of the system, so that
// the app contains none of its own: Apple wants papers for that (see docs/ios/README.md).

#ifndef INC_C4SystemHTTP
#define INC_C4SystemHTTP

#include "platform/StdScheduler.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

class C4SystemHTTPRequest
{
public:
	struct Parameters
	{
		std::string URL;
		std::vector<std::pair<std::string, std::string>> Headers;
		StdCopyBuf Body; // sent with POST if not empty
		int Timeout; // (s) for the whole request
	};

	// What happened since the last call of Update
	struct News
	{
		std::string Data; // next part of the answer
		size_t DownloadedSize{0}, TotalSize{0}; // of the whole answer as transmitted; total size 0 if unknown
		bool Finished{false};
		// Once finished:
		std::string Error; // empty if successful
		std::string ServerIP; // empty if unknown
	};

	// Starts the request. The notification is triggered from another thread whenever there are news.
	C4SystemHTTPRequest(const Parameters &parameters, std::shared_ptr<CStdNotifyProc> notify);
	~C4SystemHTTPRequest(); // cancels the request if it is still running
	C4SystemHTTPRequest(const C4SystemHTTPRequest &) = delete;
	C4SystemHTTPRequest &operator=(const C4SystemHTTPRequest &) = delete;

	News Update();

	struct State; // shared with the thread of the system

private:
	std::shared_ptr<State> state;
};

#endif
