/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

// System functions of the iPhone and iPad app; windows and events are handled by SDL

#include "C4ForbidLibraryCompilation.h"
#include "C4Include.h"
#include "platform/C4App.h"
#include "platform/C4AppIOS.h"

#import <AVFAudio/AVFAudio.h>

bool IsGermanSystem()
{
	return [NSLocale.preferredLanguages.firstObject hasPrefix:@"de"];
}

bool OpenURL(const char *szURL)
{
	NSString *string = [NSString stringWithUTF8String:szURL];
	NSURL *url = string ? [NSURL URLWithString:string] : nil;
	if (!url) return false;
	[UIApplication.sharedApplication openURL:url options:@{} completionHandler:nil];
	return true;
}

bool EraseItemSafe(const char *szFilename)
{
	// Apps have no trash
	return false;
}

std::string C4AbstractApp::GetGameDataPath()
{
	return [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"game"].fileSystemRepresentation;
}

UIViewController *GetTopViewController()
{
	for (UIScene *scene in UIApplication.sharedApplication.connectedScenes)
	{
		if (![scene isKindOfClass:UIWindowScene.class]) continue;
		UIViewController *controller = static_cast<UIWindowScene *>(scene).keyWindow.rootViewController;
		while (controller.presentedViewController)
			controller = controller.presentedViewController;
		if (controller) return controller;
	}
	return nil;
}

// Lets the player choose where to save the file, for example in the Files app
bool ExportLogFile(const char *szSourcePath, std::string *szTargetPath)
{
	if (szTargetPath) szTargetPath->clear();
	NSString *path = szSourcePath ? [NSString stringWithUTF8String:szSourcePath] : nil;
	UIViewController *parent = GetTopViewController();
	if (!path || !parent || ![NSFileManager.defaultManager isReadableFileAtPath:path]) return false;
	auto *picker = [[UIDocumentPickerViewController alloc] initForExportingURLs:@[ [NSURL fileURLWithPath:path] ] asCopy:YES];
	[parent presentViewController:picker animated:YES completion:nil];
	return true;
}

void InitAudioSession(void (*on_interruption)(bool interrupted))
{
	AVAudioSession *session = AVAudioSession.sharedInstance;
	NSError *error = nil;
	if (![session setCategory:AVAudioSessionCategoryAmbient error:&error] || ![session setActive:YES error:&error])
		LogF("Sound system: audio session: %s", error.localizedDescription.UTF8String);
	[NSNotificationCenter.defaultCenter addObserverForName:AVAudioSessionInterruptionNotification object:session queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *notification)
	{
		const auto type = [notification.userInfo[AVAudioSessionInterruptionTypeKey] unsignedIntegerValue];
		if (type == AVAudioSessionInterruptionTypeEnded)
			[AVAudioSession.sharedInstance setActive:YES error:nil];
		on_interruption(type == AVAudioSessionInterruptionTypeBegan);
	}];
}
