/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

// The photo picker of iPhone and iPad. It runs outside the app, which gets only the chosen picture and
// needs no permission.

#include "C4ForbidLibraryCompilation.h"
#include "C4Include.h"
#include "platform/C4AppIOS.h"
#include "platform/C4ImagePicker.h"

#import <PhotosUI/PhotosUI.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

namespace
{
	// Only used in the main thread
	C4ImagePicker::State state = C4ImagePicker::State::Idle;
	std::string chosen_path;
	unsigned int request = 0; // late results of canceled requests are ignored

	// The engine shows the picture much smaller
	const CGFloat MaxPictureSize = 1024;

	void Finish(unsigned int finished_request, C4ImagePicker::State result, NSString *path = nil)
	{
		if (finished_request != request || state != C4ImagePicker::State::Pending)
		{
			if (path) [NSFileManager.defaultManager removeItemAtPath:path error:nil];
			return;
		}
		if (path) chosen_path = path.fileSystemRepresentation;
		state = result;
	}

	// Stores the picture upright and scaled down as PNG, whatever format it has. Returns nil on failure.
	NSString *StorePicture(UIImage *image)
	{
		const CGSize size = image.size; // (in the upright orientation)
		if (size.width <= 0 || size.height <= 0) return nil;
		const CGFloat scale = std::min<CGFloat>(1, MaxPictureSize / std::max(size.width, size.height));
		const CGSize new_size = CGSizeMake(std::max<CGFloat>(1, std::round(size.width * scale)), std::max<CGFloat>(1, std::round(size.height * scale)));
		UIGraphicsImageRendererFormat *format = [UIGraphicsImageRendererFormat preferredFormat];
		format.scale = 1;
		format.preferredRange = UIGraphicsImageRendererFormatRangeStandard;
		auto *renderer = [[UIGraphicsImageRenderer alloc] initWithSize:new_size format:format];
		NSData *png = [renderer PNGDataWithActions:^(UIGraphicsImageRendererContext *)
		{
			[image drawInRect:CGRectMake(0, 0, new_size.width, new_size.height)];
		}];
		NSString *path = [NSTemporaryDirectory() stringByAppendingPathComponent:[NSUUID.UUID.UUIDString stringByAppendingString:@".png"]];
		return [png writeToFile:path atomically:YES] ? path : nil;
	}
}

@interface C4PicturePickerDelegate : NSObject <PHPickerViewControllerDelegate, UIAdaptivePresentationControllerDelegate>
@property(nonatomic) unsigned int request;
@end

@implementation C4PicturePickerDelegate

- (void)picker:(PHPickerViewController *)picker didFinishPicking:(NSArray<PHPickerResult *> *)results
{
	[picker dismissViewControllerAnimated:YES completion:nil];
	const unsigned int picked_request = self.request;
	NSItemProvider *provider = results.firstObject.itemProvider;
	if (!provider)
	{
		Finish(picked_request, C4ImagePicker::State::Canceled);
		return;
	}
	if (![provider canLoadObjectOfClass:UIImage.class])
	{
		Finish(picked_request, C4ImagePicker::State::Failed);
		return;
	}
	// Runs in another thread. Pictures in iCloud are downloaded first.
	[provider loadObjectOfClass:UIImage.class completionHandler:^(id<NSItemProviderReading> object, NSError *)
	{
		NSString *path = [static_cast<id>(object) isKindOfClass:UIImage.class] ? StorePicture(static_cast<UIImage *>(object)) : nil;
		dispatch_async(dispatch_get_main_queue(), ^{
			Finish(picked_request, path ? C4ImagePicker::State::Chosen : C4ImagePicker::State::Failed, path);
		});
	}];
}

// Swiped away
- (void)presentationControllerDidDismiss:(UIPresentationController *)controller
{
	Finish(self.request, C4ImagePicker::State::Canceled);
}

@end

void C4ImagePicker::Start()
{
	state = State::Pending;
	++request;
	UIViewController *parent = GetTopViewController();
	if (!parent)
	{
		state = State::Failed;
		return;
	}
	auto *configuration = [[PHPickerConfiguration alloc] init];
	configuration.filter = PHPickerFilter.imagesFilter;
	configuration.selectionLimit = 1;
	auto *picker = [[PHPickerViewController alloc] initWithConfiguration:configuration];
	static C4PicturePickerDelegate *delegate; // the picker does not keep it
	delegate = [[C4PicturePickerDelegate alloc] init];
	delegate.request = request;
	picker.delegate = delegate;
	picker.presentationController.delegate = delegate;
	[parent presentViewController:picker animated:YES completion:nil];
}

C4ImagePicker::State C4ImagePicker::Poll(std::string &path, bool &temporary)
{
	const State result = state;
	if (result != State::Pending) state = State::Idle;
	if (result == State::Chosen) path = chosen_path;
	temporary = true;
	return result;
}

void C4ImagePicker::Cancel()
{
	state = State::Idle;
}
