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

/* All the ifdefs in one place (Hah, I wish) */

#ifndef INC_PLATFORMABSTRACTION
#define INC_PLATFORMABSTRACTION

#include <string>
#include <vector>

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif // HAVE_CONFIG_H


// Integer dataypes
#include <cstdint>


#ifdef HAVE_UNISTD_H
#include <unistd.h>
#else
typedef ptrdiff_t ssize_t;
#endif

#ifdef __GNUC__
// Allow checks for correct printf-usage
#define GNUC_FORMAT_ATTRIBUTE __attribute__ ((format (printf, 1, 2)))
#define GNUC_FORMAT_ATTRIBUTE_O __attribute__ ((format (printf, 2, 3)))
#define ALWAYS_INLINE inline __attribute__ ((always_inline))
#else
#define GNUC_FORMAT_ATTRIBUTE
#define GNUC_FORMAT_ATTRIBUTE_O
#define ALWAYS_INLINE inline
#endif


#if defined(_DEBUG) && defined(__GNUC__) && (defined(__i386__) || defined(__x86_64__))
#  define BREAKPOINT_HERE asm volatile("int $3")
#elif defined(_DEBUG) && defined(HAVE_SIGNAL_H)
#  include <signal.h>
#  if defined(SIGTRAP)
#    define BREAKPOINT_HERE raise(SIGTRAP);
#  else
#    define BREAKPOINT_HERE ((void)0)
#  endif
#else
#  define BREAKPOINT_HERE ((void)0)
#endif


// Integer types with the names of the Windows API
typedef uint32_t       DWORD;
typedef uint8_t        BYTE;
typedef uint16_t       WORD;

#include <strings.h>
inline int stricmp(const char *s1, const char *s2)
{
	return strcasecmp(s1, s2);
}


#ifdef __linux__
#ifdef __x86_64__
#define C4_OS "linux-x86_64"
#else
#define C4_OS "linux-x86"
#endif
#elif defined(OC_PLATFORM_IOS)
#define C4_OS "ios-arm64"
#elif defined(__APPLE__)
#define C4_OS "mac-x86"
#else
#define C4_OS ""
#endif

// delete item to the recycle bin
bool EraseItemSafe(const char *szFilename);

// Check whether the OS is "German"
bool IsGermanSystem();

// open a weblink in an external browser
bool OpenURL(const char* szURL);

bool ExportLogFile(const char *szSourcePath, std::string *szTargetPath);
void SetActiveLogFilePath(const char *szPath);

#include <dirent.h>
#include <limits.h>
#define _O_BINARY 0
#define _MAX_PATH     PATH_MAX     // Max path length
#define _MAX_FNAME     NAME_MAX    // Max filename length

bool CopyFile(const char *szSource, const char *szTarget, bool FailIfExists);
#define _MAX_PATH_LEN _MAX_PATH + 1 // Max path length for array size
#define _MAX_FNAME_LEN _MAX_FNAME + 1// Max filename length for array size

#include <fcntl.h>
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

#define DirSep "/"
#define DirectorySeparator '/'
#define AltDirectorySeparator '\\'

#endif // INC_PLATFORMABSTRACTION
