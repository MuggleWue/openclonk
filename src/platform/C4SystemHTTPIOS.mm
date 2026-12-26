/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

// Encrypted requests with NSURLSession. The behavior is that of the other platforms, where curl does this:
// no redirects, cookies, cache or passwords, and an answer such as "404 Not Found" is not an error.

#include "C4ForbidLibraryCompilation.h"
#include "C4Include.h"
#include "platform/C4SystemHTTP.h"

#include <mutex>

#import <Foundation/Foundation.h>

struct C4SystemHTTPRequest::State
{
	std::mutex Mutex; // for everything except Session
	News Pending;
	std::string ServerIP;
	bool Notified{false};
	std::shared_ptr<CStdNotifyProc> Notify;
	NSURLSession *Session{nil};

	// Call with locked mutex. Once is enough until the next update; the pipe could fill up otherwise.
	void Signal()
	{
		if (!Notified) Notify->Notify();
		Notified = true;
	}

	void Finish(const char *error)
	{
		std::lock_guard<std::mutex> lock(Mutex);
		Pending.Finished = true;
		Pending.Error = error ? error : "";
		Pending.ServerIP = ServerIP;
		Signal();
	}
};

@interface C4SystemHTTPDelegate : NSObject <NSURLSessionDataDelegate>
{
@public
	std::shared_ptr<C4SystemHTTPRequest::State> state;
}
@end

@implementation C4SystemHTTPDelegate

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task willPerformHTTPRedirection:(NSHTTPURLResponse *)response
	newRequest:(NSURLRequest *)request completionHandler:(void (^)(NSURLRequest *))completionHandler
{
	completionHandler(nil);
}

- (void)URLSession:(NSURLSession *)session dataTask:(NSURLSessionDataTask *)task didReceiveData:(NSData *)data
{
	std::lock_guard<std::mutex> lock(state->Mutex);
	std::string *target = &state->Pending.Data;
	[data enumerateByteRangesUsingBlock:^(const void *bytes, NSRange range, BOOL *stop)
	{
		target->append(static_cast<const char *>(bytes), range.length);
	}];
	state->Pending.DownloadedSize = static_cast<size_t>(std::max<int64_t>(0, task.countOfBytesReceived));
	state->Pending.TotalSize = static_cast<size_t>(std::max<int64_t>(0, task.countOfBytesExpectedToReceive)); // (-1 if unknown)
	state->Signal();
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didFinishCollectingMetrics:(NSURLSessionTaskMetrics *)metrics
{
	NSString *address = metrics.transactionMetrics.lastObject.remoteAddress;
	std::lock_guard<std::mutex> lock(state->Mutex);
	state->ServerIP = address ? address.UTF8String : "";
}

- (void)URLSession:(NSURLSession *)session task:(NSURLSessionTask *)task didCompleteWithError:(NSError *)error
{
	const char *message = nullptr;
	if (error)
	{
		message = error.localizedDescription.UTF8String;
		if (!message || !*message) message = "Unknown error";
	}
	state->Finish(message);
}

@end

C4SystemHTTPRequest::C4SystemHTTPRequest(const Parameters &parameters, std::shared_ptr<CStdNotifyProc> notify)
	: state(std::make_shared<State>())
{
	state->Notify = std::move(notify);
	// Requests also start in threads of the engine, which have no pool for the objects of the system
	@autoreleasepool
	{
		NSString *address = [NSString stringWithUTF8String:parameters.URL.c_str()];
		NSURL *url = address ? [NSURL URLWithString:address] : nil;
		if (!url)
		{
			state->Finish("Malformed URL");
			return;
		}
		NSURLSessionConfiguration *configuration = NSURLSessionConfiguration.ephemeralSessionConfiguration;
		configuration.timeoutIntervalForRequest = parameters.Timeout;
		configuration.timeoutIntervalForResource = parameters.Timeout;
		configuration.requestCachePolicy = NSURLRequestReloadIgnoringLocalCacheData;
		configuration.URLCache = nil;
		configuration.URLCredentialStorage = nil;
		configuration.HTTPCookieStorage = nil;
		configuration.HTTPShouldSetCookies = NO;

		NSMutableURLRequest *request = [NSMutableURLRequest requestWithURL:url];
		for (const auto &[name, value] : parameters.Headers)
		{
			NSString *header_name = [NSString stringWithUTF8String:name.c_str()], *header_value = [NSString stringWithUTF8String:value.c_str()];
			if (header_name && header_value) [request setValue:header_value forHTTPHeaderField:header_name];
		}
		if (parameters.Body.getSize())
		{
			request.HTTPMethod = @"POST";
			request.HTTPBody = [NSData dataWithBytes:parameters.Body.getData() length:parameters.Body.getSize()];
		}

		C4SystemHTTPDelegate *delegate = [[C4SystemHTTPDelegate alloc] init];
		delegate->state = state;
		// Without a queue of ours, the session calls the delegate one after the other in a thread of its own
		state->Session = [NSURLSession sessionWithConfiguration:configuration delegate:delegate delegateQueue:nil];
		[[state->Session dataTaskWithRequest:request] resume];
		// Releases the delegate when the request is done
		[state->Session finishTasksAndInvalidate];
	}
}

C4SystemHTTPRequest::~C4SystemHTTPRequest()
{
	@autoreleasepool
	{
		// (does nothing if the request is done)
		[state->Session invalidateAndCancel];
		state->Session = nil;
	}
}

C4SystemHTTPRequest::News C4SystemHTTPRequest::Update()
{
	std::lock_guard<std::mutex> lock(state->Mutex);
	state->Notify->CheckAndReset();
	state->Notified = false;
	News news = std::move(state->Pending);
	state->Pending = News();
	// The sizes stay valid until the next part arrives
	state->Pending.DownloadedSize = news.DownloadedSize;
	state->Pending.TotalSize = news.TotalSize;
	return news;
}
