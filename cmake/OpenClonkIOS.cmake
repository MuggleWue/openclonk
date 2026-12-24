# OpenClonk, http://www.openclonk.org
#
# Copyright (c) 2026, The OpenClonk Team and contributors
#
# Distributed under the terms of the ISC license; see accompanying file
# "COPYING" for details.
#
# "Clonk" is a registered trademark of Matthes Bender, used with permission.
# See accompanying file "TRADEMARK" for details.
#
# To redistribute this file separately, substitute the full license texts
# for the above references.

############################################################################
# The app bundle for iPhone and iPad. tools/ios/build.sh runs CMake with the
# right options; see docs/ios/README.md.
############################################################################
set(OC_IOS_BUNDLE_ID "io.github.mugglewue.openclonk" CACHE STRING "Identifier of the app; has to be unique when signing with your own Apple ID")
set(OC_IOS_BUILD_NUMBER "" CACHE STRING "Tells uploads of the same version apart; default: the version")
set(OC_IOS_GAME_DATA "" CACHE PATH "Folder with the packed game data (tools/android/pack_game_data.py --directory)")

function(oc_configure_ios_client target)
	if(NOT CMAKE_GENERATOR STREQUAL "Xcode")
		message(FATAL_ERROR "The iOS client needs the Xcode generator.")
	endif()
	if(NOT EXISTS "${OC_IOS_GAME_DATA}/System.ocg" OR NOT OC_IOS_GAME_DATA MATCHES "/game$")
		message(FATAL_ERROR "Set OC_IOS_GAME_DATA to the packed game data in a folder named game (see tools/ios/build.sh).")
	endif()

	set(build_number "${OC_IOS_BUILD_NUMBER}")
	if(NOT build_number)
		set(build_number "${C4RELEASE}")
	endif()

	target_compile_definitions(${target} PRIVATE GLES_SILENCE_DEPRECATION)
	set_target_properties(${target} PROPERTIES
		OUTPUT_NAME OpenClonk
		MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in"
		MACOSX_BUNDLE_BUNDLE_VERSION "${build_number}"
		XCODE_ATTRIBUTE_PRODUCT_BUNDLE_IDENTIFIER "${OC_IOS_BUNDLE_ID}"
		XCODE_ATTRIBUTE_TARGETED_DEVICE_FAMILY "1,2"
		XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon
		XCODE_ATTRIBUTE_CLANG_ENABLE_OBJC_ARC YES
		XCODE_ATTRIBUTE_ENABLE_BITCODE NO
		XCODE_ATTRIBUTE_LD_RUNPATH_SEARCH_PATHS "@executable_path/Frameworks"
		XCODE_EMBED_FRAMEWORKS "${OpenAL_LIBRARIES}"
		XCODE_EMBED_FRAMEWORKS_CODE_SIGN_ON_COPY ON
		XCODE_GENERATE_SCHEME ON
	)

	# Xcode copies these folders as they are
	set(folders "${OC_IOS_GAME_DATA}" "${CMAKE_CURRENT_SOURCE_DIR}/ios/de.lproj" "${CMAKE_CURRENT_SOURCE_DIR}/ios/en.lproj")
	target_sources(${target} PRIVATE ${folders})
	set_source_files_properties(${folders} PROPERTIES
		MACOSX_PACKAGE_LOCATION Resources
		XCODE_LAST_KNOWN_FILE_TYPE folder)
endfunction()
