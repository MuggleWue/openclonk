/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#ifndef INC_C4AppIOS
#define INC_C4AppIOS

// Functions of the iPhone and iPad app that use the system directly

// Plays next to the music of other apps and follows the mute switch. The function is called in the main
// thread when something else, such as a phone call, takes the sound away and when it gives it back.
void InitAudioSession(void (*on_interruption)(bool interrupted));

#ifdef __OBJC__
#import <UIKit/UIKit.h>
// Where to show dialogs of the system; nil if there is no window
UIViewController *GetTopViewController();
#endif

#endif
