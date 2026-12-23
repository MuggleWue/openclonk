# OpenClonk, http://www.openclonk.org
#
# Distributed under the terms of the ISC license; see accompanying file
# "COPYING" for details.

# The part of the client that talks to the home screen of SailfishOS (see docs/sailfishos/README.md)
function(oc_configure_sailfish_client target)
	find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
	find_library(WAYLAND_CLIENT_LIBRARY wayland-client REQUIRED)
	find_path(WAYLAND_CLIENT_INCLUDE_DIR wayland-client.h REQUIRED)
	find_path(DBUS_INCLUDE_DIR dbus/dbus.h PATH_SUFFIXES dbus-1.0 REQUIRED)
	find_path(DBUS_ARCH_INCLUDE_DIR dbus/dbus-arch-deps.h
		HINTS ${DBUS_INCLUDE_DIR} ${DBUS_INCLUDE_DIR}/.. PATH_SUFFIXES dbus-1.0/include lib/dbus-1.0/include
		PATHS /usr/lib/${CMAKE_LIBRARY_ARCHITECTURE} REQUIRED)

	set(protocol ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/wayland-surface-extension.xml)
	set(header ${CMAKE_CURRENT_BINARY_DIR}/sailfish/wayland-surface-extension-client-protocol.h)
	set(code ${CMAKE_CURRENT_BINARY_DIR}/sailfish/wayland-surface-extension-protocol.c)
	file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/sailfish)
	add_custom_command(OUTPUT ${header} ${code}
		COMMAND ${WAYLAND_SCANNER} client-header ${protocol} ${header}
		COMMAND ${WAYLAND_SCANNER} private-code ${protocol} ${code}
		DEPENDS ${protocol} VERBATIM)
	set_source_files_properties(${code} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
	target_sources(${target} PRIVATE src/platform/C4Sailfish.cpp src/platform/C4Sailfish.h ${header} ${code})
	target_include_directories(${target} SYSTEM PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/sailfish
		${WAYLAND_CLIENT_INCLUDE_DIR} ${DBUS_INCLUDE_DIR} ${DBUS_ARCH_INCLUDE_DIR})
	target_link_libraries(${target} PRIVATE ${WAYLAND_CLIENT_LIBRARY} ${CMAKE_DL_LIBS})
endfunction()
