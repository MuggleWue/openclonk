/*
 * OpenClonk, http://www.openclonk.org
 *
 * Copyright (c) 2017, The OpenClonk Team and contributors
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
#include "C4Include.h"
#include "config/C4Config.h"
#include "network/C4HTTP.h"
#include "network/C4InteractiveThread.h"
#include "C4Version.h"

#include <regex>

// Enable to have curl print out all HTTP requests and responses to the console.
//#define C4HTTP_DEBUG

#ifdef __ANDROID__
// curl does not know where Android keeps its certificates. The names of the
// files are made for old OpenSSL versions, so the folder itself cannot be used:
// pass their content.
static const std::string &GetSystemCertificates()
{
	static const std::string certificates = []
	{
		std::string result;
		// (Android 14 and later: updated with the system modules)
		for (const char *folder : { "/apex/com.android.conscrypt/cacerts", "/system/etc/security/cacerts" })
		{
			for (DirectoryIterator file(folder); *file; ++file)
			{
				StdBuf data;
				if (data.LoadFromFile(*file) && data.getSize())
				{
					result.append(static_cast<const char *>(data.getData()), data.getSize());
					result += '\n';
				}
			}
			if (!result.empty()) break;
		}
		if (result.empty()) LogF("HTTP: no system certificates found");
		return result;
	}();
	return certificates;
}
#endif

#ifdef OC_PLATFORM_IOS
// Wakes the scheduler for a client, which then does the work itself
class C4SystemHTTPNotify : public CStdNotifyProc
{
public:
	bool Execute(int, pollfd *) override { CheckAndReset(); return true; }
};
#endif

// *** C4HTTPClient

C4HTTPClient::C4HTTPClient()
{
}

C4HTTPClient::~C4HTTPClient()
{
	Cancel(nullptr);
	if (MultiHandle)
		curl_multi_cleanup(MultiHandle);
}

bool C4HTTPClient::Init()
{
	MultiHandle = curl_multi_init();
	if (!MultiHandle) return false;
	curl_multi_setopt(MultiHandle, CURLMOPT_SOCKETFUNCTION, &C4HTTPClient::SSocketCallback);
	curl_multi_setopt(MultiHandle, CURLMOPT_SOCKETDATA, this);
#ifdef OC_PLATFORM_IOS
	SystemNotify = std::make_shared<C4SystemHTTPNotify>();
#endif
	return true;
}

#ifdef OC_PLATFORM_IOS
void C4HTTPClient::StartSystemRequest(const StdBuf &Data)
{
	C4SystemHTTPRequest::Parameters parameters;
	parameters.URL = URL;
	parameters.Timeout = C4HTTPQueryTimeout;
	parameters.Headers = {
		{ "User-Agent", C4ENGINENAME "/" C4VERSION },
		{ "Accept-Charset", "utf-8" },
		{ "Accept-Language", C4Config::Active().General.LanguageEx },
	};
	if (!headerAcceptedResponseType.empty())
	{
		const size_t colon = headerAcceptedResponseType.find(": ");
		parameters.Headers.emplace_back(headerAcceptedResponseType.substr(0, colon), headerAcceptedResponseType.substr(colon + 2));
	}
	if (Data.getSize())
	{
		parameters.Body.Copy(Data);
		parameters.Headers.emplace_back("Content-Type", "text/plain; charset=utf-8");
	}

	std::lock_guard<std::mutex> lock(SystemRequestMutex);
	Error.clear();
	fSuccess = false;
	iDownloadedSize = iTotalSize = 0;
	SystemBusy = true;
	SystemRequest = std::make_unique<C4SystemHTTPRequest>(parameters, SystemNotify);
}

void C4HTTPClient::ExecuteSystemRequest()
{
	{
		std::lock_guard<std::mutex> lock(SystemRequestMutex);
		if (!SystemRequest) return;
		C4SystemHTTPRequest::News news = SystemRequest->Update();
		iDownloadedSize = news.DownloadedSize;
		iTotalSize = news.TotalSize;
		if (!news.Data.empty() && WriteCallback(news.Data.data(), news.Data.size()) != news.Data.size())
		{
			news.Finished = true;
			news.Error = "The answer is too big";
		}
		if (!news.Finished) return;
		fSuccess = news.Error.empty();
		Error = news.Error;
		if (news.ServerIP.empty()) ServerAddr.Clear(); else ServerAddr.SetHost(news.ServerIP);
		SystemRequest.reset();
		SystemBusy = false;
	}
	if (pNotify)
		pNotify->PushEvent(Ev_HTTP_Response, this);
}

void C4HTTPClient::CancelSystemRequest()
{
	std::lock_guard<std::mutex> lock(SystemRequestMutex);
	SystemRequest.reset();
	SystemBusy = false;
}
#endif

bool C4HTTPClient::Execute(int iMaxTime, pollfd *readyfd)
{
#ifdef OC_PLATFORM_IOS
	ExecuteSystemRequest();
#endif
	int running;
	// The scheduler only passes the first of our sockets, and also when it
	// merely calls us because curl's timeout expired. Check all of them.
	(void)readyfd;
	std::vector<pollfd> fds;
	GetFDs(fds);
	if (!fds.empty() && poll(&fds[0], fds.size(), 0) > 0)
		for (const pollfd &fd : fds)
		{
			int ev_bitmask = 0;
			if (fd.revents & POLLIN)  ev_bitmask |= CURL_CSELECT_IN;
			if (fd.revents & POLLOUT) ev_bitmask |= CURL_CSELECT_OUT;
			if (fd.revents & (POLLERR | POLLHUP)) ev_bitmask |= CURL_CSELECT_ERR;
			if (ev_bitmask)
				curl_multi_socket_action(MultiHandle, fd.fd, ev_bitmask, &running);
		}
	// Let curl handle its timeouts (connection progress, retries, ...)
	long timeout = -1;
	curl_multi_timeout(MultiHandle, &timeout);
	if (timeout == 0)
		curl_multi_socket_action(MultiHandle, CURL_SOCKET_TIMEOUT, 0, &running);

	CURLMsg *m;
	do {
		int msgq = 0;
		m = curl_multi_info_read(MultiHandle, &msgq);
		if(m && (m->msg == CURLMSG_DONE)) {
			CURL *e = m->easy_handle;
			assert(e == CurlHandle);
			curl_multi_remove_handle(MultiHandle, e);

			// Check for errors and notify listeners. Note that curl fills
			// the Error buffer automatically.
			fSuccess = m->data.result == CURLE_OK;
			Error.resize(std::strlen(Error.c_str()));
			if (!fSuccess && Error.empty())
				Error = curl_easy_strerror(m->data.result);
			char *ip;
			curl_easy_getinfo(e, CURLINFO_PRIMARY_IP, &ip);
			ServerAddr.SetHost(ip ? ip : "");
			FinishRequest();
			if (pNotify)
				pNotify->PushEvent(Ev_HTTP_Response, this);
		}
	} while(m);

	return true;
}

C4TimeMilliseconds C4HTTPClient::GetNextTick(C4TimeMilliseconds tNow)
{
	long timeout;
	curl_multi_timeout(MultiHandle, &timeout);
	if (timeout < 0)
		timeout = 1000;
	return tNow + timeout;
}

void C4HTTPClient::GetFDs(std::vector<pollfd> &pollfds)
{
#ifdef OC_PLATFORM_IOS
	if (SystemNotify) SystemNotify->GetFDs(pollfds);
#endif
	for (const auto& kv : sockets)
	{
		pollfd pfd;
		pfd.fd = kv.first;
		pfd.revents = 0;
		switch (kv.second)
		{
		case CURL_POLL_IN:
			pfd.events = POLLIN; break;
		case CURL_POLL_OUT:
			pfd.events = POLLOUT; break;
		case CURL_POLL_INOUT:
			pfd.events = POLLIN | POLLOUT; break;
		default:
			pfd.events = 0;
		}
		pollfds.push_back(pfd);
	}
}

bool C4HTTPClient::Query(const StdBuf &Data, bool fBinary)
{
	if (URL.empty()) return false;
	// Cancel previous request
	if (isBusy())
		Cancel("Cancelled");
	// No result known yet
	ResultString.clear();
	ResultBin.Clear();
	// store mode
	this->fBinary = fBinary;
#ifdef OC_PLATFORM_IOS
	if (SEqual2NoCase(URL.c_str(), "https:"))
	{
		StartSystemRequest(Data);
		return true;
	}
#endif
	// Create request
	CURL *curl = curl_easy_init();
	if (!curl) return false;
#ifdef C4HTTP_DEBUG
	curl_easy_setopt(curl, CURLOPT_VERBOSE, 1);
#endif
	curl_easy_setopt(curl, CURLOPT_URL, URL.c_str());
	// no local files or other protocols, whatever address a server gives us
#if CURL_AT_LEAST_VERSION(7, 85, 0)
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
#else
	curl_easy_setopt(curl, CURLOPT_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
	curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS, static_cast<long>(CURLPROTO_HTTP | CURLPROTO_HTTPS));
#endif
#ifdef __ANDROID__
	const std::string &certificates = GetSystemCertificates();
	if (!certificates.empty())
	{
		curl_blob blob{ const_cast<char *>(certificates.data()), certificates.size(), CURL_BLOB_NOCOPY };
		curl_easy_setopt(curl, CURLOPT_CAINFO_BLOB, &blob);
	}
#endif
	curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
	curl_easy_setopt(curl, CURLOPT_USERAGENT, C4ENGINENAME "/" C4VERSION );
	curl_easy_setopt(curl, CURLOPT_TIMEOUT, C4HTTPQueryTimeout);
	// curl uses the header list until the request is done (see FinishRequest)
	curl_slist *headers = nullptr;
	headers = curl_slist_append(headers, "Accept-Charset: utf-8");
	headers = curl_slist_append(headers, FormatString("Accept-Language: %s", C4Config::Active().General.LanguageEx.c_str()).c_str());
	if (!headerAcceptedResponseType.empty())
		headers = curl_slist_append(headers, headerAcceptedResponseType.c_str());

	if (Data.getSize())
	{
		RequestData = Data;
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, RequestData.getData());
		curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, RequestData.getSize());
		// Disable the Expect: 100-Continue header which curl automatically
		// adds for POST requests.
		headers = curl_slist_append(headers, "Expect:");
		headers = curl_slist_append(headers, "Content-Type: text/plain; charset=utf-8");
	}

	curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
	curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, &C4HTTPClient::SWriteCallback);
	curl_easy_setopt(curl, CURLOPT_WRITEDATA, this);
	curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, &C4HTTPClient::SProgressCallback);
	curl_easy_setopt(curl, CURLOPT_XFERINFODATA, this);
	Error.assign(CURL_ERROR_SIZE, '\0');
	curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, Error.data());

	curl_multi_add_handle(MultiHandle, curl);
	CurlHandle = curl;
	Headers = headers;
	iDownloadedSize = iTotalSize = 0;

	int running;
	curl_multi_socket_action(MultiHandle, CURL_SOCKET_TIMEOUT, 0, &running);

	return true;
}

size_t C4HTTPClient::SWriteCallback(char *ptr, size_t size, size_t nmemb, void *userdata)
{
	C4HTTPClient *client = reinterpret_cast<C4HTTPClient*>(userdata);
	return client->WriteCallback(ptr, size * nmemb);
}

size_t C4HTTPClient::WriteCallback(char *ptr, size_t realsize)
{
	// too big? returning something else than the size cancels the request
	if (realsize > (fBinary ? C4HTTPMaxBinarySize - ResultBin.getSize() : C4HTTPMaxTextSize - ResultString.size()))
		return 0;
	if (fBinary)
		ResultBin.Append(ptr, realsize);
	else
		ResultString.append(ptr, realsize);
	return realsize;
}

int C4HTTPClient::SProgressCallback(void *clientp, int64_t dltotal, int64_t dlnow, int64_t ultotal, int64_t ulnow)
{
	C4HTTPClient *client = reinterpret_cast<C4HTTPClient*>(clientp);
	return client->ProgressCallback(dltotal, dlnow, ultotal, ulnow);
}

int C4HTTPClient::ProgressCallback(int64_t dltotal, int64_t dlnow, int64_t ultotal, int64_t ulnow)
{
	iDownloadedSize = dlnow;
	iTotalSize = dltotal;
	return 0;
}

int C4HTTPClient::SSocketCallback(CURL *easy, curl_socket_t s, int what, void *userp, void *socketp)
{
	C4HTTPClient *client = reinterpret_cast<C4HTTPClient*>(userp);
	return client->SocketCallback(easy, s, what, socketp);
}

int C4HTTPClient::SocketCallback(CURL *easy, curl_socket_t s, int what, void *socketp)
{
	if (what == CURL_POLL_REMOVE)
		sockets.erase(s);
	else
		sockets[s] = what;
	return 0;
}

void C4HTTPClient::FinishRequest()
{
	curl_easy_cleanup(CurlHandle);
	CurlHandle = nullptr;
	curl_slist_free_all(Headers);
	Headers = nullptr;
}

void C4HTTPClient::Cancel(const char *szReason)
{
#ifdef OC_PLATFORM_IOS
	CancelSystemRequest();
#endif
	if (CurlHandle)
	{
		curl_multi_remove_handle(MultiHandle, CurlHandle);
		FinishRequest();
	}
	fBinary = false;
	iDownloadedSize = iTotalSize = 0;
	Error = szReason ? szReason : "";
}

void C4HTTPClient::Clear()
{
	Cancel(nullptr);
	ServerAddr.Clear();
	ResultBin.Clear();
	ResultString.clear();
}

bool C4HTTPClient::SetServer(const char *szServerAddress)
{
	static std::regex HostnameRegex(R"(^(:?[a-z]+:\/\/)?([^/:]+).*)", std::regex::icase);
	std::cmatch match;
	if (std::regex_match(szServerAddress, match, HostnameRegex))
	{
		// CURL validates URLs only on connect.
		URL = szServerAddress;
		ServerName = match[2].str();
		return true;
	}
	// The HostnameRegex above is pretty stupid, so we will reject only very
	// malformed URLs immediately.
	SetError("Malformed URL");
	return false;
}

void C4HTTPClient::SetExpectedResponseType(C4HTTPClient::ResponseType type)
{
	switch (type)
	{
	case C4HTTPClient::ResponseType::XML:
		headerAcceptedResponseType = "Accept: application/xml";
		break;
	case C4HTTPClient::ResponseType::NoPreference: // fallthrough
	default:
		headerAcceptedResponseType = "";
		break;
	};
}
