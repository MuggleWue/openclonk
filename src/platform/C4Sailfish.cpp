/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "platform/C4Sailfish.h"

#include "graphics/C4GL.h"

#include <dbus/dbus.h>
#include <dlfcn.h>
#include <wayland-client.h>

#include <algorithm>
#include <cmath>
#include <list>
#include <string>
#include <vector>

#include "wayland-surface-extension-client-protocol.h"

namespace
{
	/* Screen and window */

	// Values of Qt::ScreenOrientation. In landscape, the picture is turned clockwise on a portrait screen.
	enum Orientation
	{
		Portrait = 1,
		Landscape = 2,
		PortraitInverted = 4,
		LandscapeInverted = 8
	};

	wl_display *display = nullptr;
	wl_registry *registry = nullptr;
	wl_shell *shell = nullptr;
	wl_output *output = nullptr;
	qt_surface_extension *surface_extension = nullptr;
	qt_windowmanager *window_manager = nullptr;
	wl_shell_surface *shell_surface = nullptr;
	qt_extended_surface *extended_surface = nullptr;
	SDL_Window *window = nullptr;

	int screen_width = 0, screen_height = 0; // pixels, does not depend on how the device is held
	int screen_width_mm = 0, screen_height_mm = 0;
	Orientation orientation = Landscape;
	Orientation wanted_orientation = Landscape;
	bool in_background = false;

	bool IsScreenPortrait() { return screen_height > screen_width; }

	// Clockwise quarter turns from the picture of the game to the screen
	int GetTurns()
	{
		const int from_portrait = orientation == Landscape ? 1 : 3;
		return IsScreenPortrait() ? from_portrait : from_portrait - 1;
	}

	int GetGameWidth() { return std::max(screen_width, screen_height); }
	int GetGameHeight() { return std::min(screen_width, screen_height); }

	void OnOutputGeometry(void *, wl_output *, int32_t, int32_t, int32_t width_mm, int32_t height_mm, int32_t,
	                      const char *, const char *, int32_t transform)
	{
		screen_width_mm = width_mm;
		screen_height_mm = height_mm;
		// The home screen reports here how the device is held. Follow it only between the two landscape
		// orientations; in portrait, the picture stays as it is.
		if (transform == WL_OUTPUT_TRANSFORM_270 || (transform == WL_OUTPUT_TRANSFORM_NORMAL && !IsScreenPortrait()))
			wanted_orientation = Landscape;
		else if ((transform == WL_OUTPUT_TRANSFORM_90 && IsScreenPortrait()) || (transform == WL_OUTPUT_TRANSFORM_180 && !IsScreenPortrait()))
			wanted_orientation = LandscapeInverted;
	}

	void OnOutputMode(void *, wl_output *, uint32_t flags, int32_t width, int32_t height, int32_t)
	{
		if (!(flags & WL_OUTPUT_MODE_CURRENT) || width <= 0 || height <= 0) return;
		screen_width = width;
		screen_height = height;
	}

	void OnOutputDone(void *, wl_output *) {}
	void OnOutputScale(void *, wl_output *, int32_t) {}

	const wl_output_listener output_listener = { OnOutputGeometry, OnOutputMode, OnOutputDone, OnOutputScale };

	void PushEvent(SDL_EventType type)
	{
		SDL_Event event;
		SDL_zero(event);
		event.type = type;
		SDL_PushEvent(&event);
	}

	void OnHints(void *, qt_windowmanager *, int32_t) {}
	void OnQuit(void *, qt_windowmanager *) { PushEvent(SDL_EVENT_QUIT); }

	const qt_windowmanager_listener window_manager_listener = { OnHints, OnQuit };

	void OnGlobal(void *, wl_registry *registry, uint32_t name, const char *interface, uint32_t version)
	{
		if (SEqual(interface, wl_shell_interface.name) && !shell)
			shell = static_cast<wl_shell *>(wl_registry_bind(registry, name, &wl_shell_interface, 1));
		else if (SEqual(interface, qt_surface_extension_interface.name) && !surface_extension)
			surface_extension = static_cast<qt_surface_extension *>(wl_registry_bind(registry, name, &qt_surface_extension_interface, 1));
		else if (SEqual(interface, qt_windowmanager_interface.name) && !window_manager)
		{
			window_manager = static_cast<qt_windowmanager *>(wl_registry_bind(registry, name, &qt_windowmanager_interface, 1));
			qt_windowmanager_add_listener(window_manager, &window_manager_listener, nullptr);
		}
		else if (SEqual(interface, wl_output_interface.name) && !output)
		{
			output = static_cast<wl_output *>(wl_registry_bind(registry, name, &wl_output_interface, std::min<uint32_t>(version, 2)));
			wl_output_add_listener(output, &output_listener, nullptr);
		}
	}

	void OnGlobalRemove(void *, wl_registry *, uint32_t) {}

	const wl_registry_listener registry_listener = { OnGlobal, OnGlobalRemove };

	void OnShellPing(void *, wl_shell_surface *shell_surface, uint32_t serial)
	{
		wl_shell_surface_pong(shell_surface, serial);
	}

	void OnShellConfigure(void *, wl_shell_surface *, uint32_t, int32_t, int32_t) {}
	void OnShellPopupDone(void *, wl_shell_surface *) {}

	const wl_shell_surface_listener shell_surface_listener = { OnShellPing, OnShellConfigure, OnShellPopupDone };

	void PushWindowEvent(SDL_EventType type)
	{
		SDL_Event event;
		SDL_zero(event);
		event.type = type;
		event.window.windowID = SDL_GetWindowID(window);
		SDL_PushEvent(&event);
	}

	void OnVisibility(void *, qt_extended_surface *, int32_t visibility)
	{
		// Values of QWindow::Visibility: 0 is hidden, 3 is minimized, i.e. a cover on the home screen
		const bool hidden = visibility == 0 || visibility == 3;
		if (hidden == in_background) return;
		in_background = hidden;
		// The same events as on Android and iOS
		PushEvent(hidden ? SDL_EVENT_DID_ENTER_BACKGROUND : SDL_EVENT_DID_ENTER_FOREGROUND);
	}

	void OnGenericProperty(void *, qt_extended_surface *, const char *, wl_array *) {}
	void OnClose(void *, qt_extended_surface *) { PushEvent(SDL_EVENT_QUIT); }

	const qt_extended_surface_listener extended_surface_listener = { OnVisibility, OnGenericProperty, OnClose };

	// Finds out about the home screen and the size of the screen
	bool Connect()
	{
		if (registry) return screen_width > 0;
		const char *driver = SDL_GetCurrentVideoDriver();
		if (!driver || !SEqual(driver, "wayland")) return false;
		display = static_cast<wl_display *>(SDL_GetPointerProperty(SDL_GetGlobalProperties(), SDL_PROP_GLOBAL_VIDEO_WAYLAND_WL_DISPLAY_POINTER, nullptr));
		if (!display) return false;
		registry = wl_display_get_registry(display);
		wl_registry_add_listener(registry, &registry_listener, nullptr);
		wl_display_roundtrip(display); // the list of interfaces
		wl_display_roundtrip(display); // the properties of the screen
		return screen_width > 0;
	}

	/* Camera and round corners */

	int cutout_top = 0, cutout_bottom = 0, corner_radius = 0; // pixels of the portrait screen

	// All numbers of a setting of the device, which is a list of lists there
	std::vector<int> ReadDeviceSetting(const char *key)
	{
		std::vector<int> numbers;
		void *library = dlopen("libdconf.so.1", RTLD_NOW | RTLD_LOCAL);
		if (!library) return numbers;
		// These functions are part of dconf and of GLib, which it needs.
		static void *client = nullptr;
		const auto create = reinterpret_cast<void *(*)()>(dlsym(library, "dconf_client_new"));
		const auto read = reinterpret_cast<void *(*)(void *, const char *)>(dlsym(library, "dconf_client_read"));
		const auto print = reinterpret_cast<char *(*)(void *, int)>(dlsym(library, "g_variant_print"));
		const auto release = reinterpret_cast<void (*)(void *)>(dlsym(library, "g_variant_unref"));
		const auto free_text = reinterpret_cast<void (*)(void *)>(dlsym(library, "g_free"));
		if (!create || !read || !print || !release || !free_text) return numbers;
		if (!client) client = create();
		void *value = client ? read(client, key) : nullptr;
		if (!value) return numbers;
		char *text = print(value, 0);
		for (const char *position = text; position && *position; )
		{
			char *end = nullptr;
			const long number = std::strtol(position, &end, 10);
			if (end == position) { ++position; continue; }
			numbers.push_back(static_cast<int>(std::clamp<long>(number, 0, 100000)));
			position = end;
		}
		free_text(text);
		release(value);
		return numbers;
	}

	void ReadScreenShape()
	{
		// The settings that apps with the user interface of the system follow, too (Screen.topCutout and so on)
		const std::vector<int> cutouts = ReadDeviceSetting("/desktop/sailfish/silica/cutouts"); // x, y, width, height
		for (size_t i = 0; i + 3 < cutouts.size(); i += 4)
		{
			const int top = cutouts[i + 1], bottom = top + cutouts[i + 3];
			if (bottom <= screen_height / 4)
				cutout_top = std::max(cutout_top, bottom);
			else if (top >= screen_height * 3 / 4 && top < screen_height)
				cutout_bottom = std::max(cutout_bottom, screen_height - top);
		}
		const std::vector<int> corners = ReadDeviceSetting("/desktop/sailfish/silica/rounded_corners"); // x, y, radius
		for (size_t i = 0; i + 2 < corners.size(); i += 3)
			if (corners[i + 2] < screen_width / 2) corner_radius = std::max(corner_radius, corners[i + 2]);
	}

	/* The turned picture */

	GLuint framebuffer = 0, color_texture = 0, depth_buffer = 0, present_program = 0, present_array = 0;
	GLint uniform_x = -1, uniform_y = -1;
	int framebuffer_width = 0, framebuffer_height = 0;

	// How far the picture is moved up so that the keyboard does not cover the text field
	float shift = 0;
	int wanted_shift = 0;

	GLuint CompileShader(GLenum type, const char *source)
	{
		const GLuint shader = glCreateShader(type);
		glShaderSource(shader, 1, &source, nullptr);
		glCompileShader(shader);
		GLint success = 0;
		glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
		if (success) return shader;
		char message[1024] = "";
		glGetShaderInfoLog(shader, sizeof(message), nullptr, message);
		LogF("ERROR: Screen shader: %s", message);
		glDeleteShader(shader);
		return 0;
	}

	bool CreatePresentProgram()
	{
		// One triangle that covers the screen. The uniforms turn screen positions (0 to 1, from the top left)
		// into positions in the picture.
		const GLuint vertex = CompileShader(GL_VERTEX_SHADER, R"(#version 300 es
			uniform highp vec3 pictureX, pictureY;
			out highp vec2 position;
			void main()
			{
				vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
				gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
				vec3 screen = vec3(corner.x, 1.0 - corner.y, 1.0);
				position = vec2(dot(pictureX, screen), 1.0 - dot(pictureY, screen));
			})");
		const GLuint fragment = CompileShader(GL_FRAGMENT_SHADER, R"(#version 300 es
			precision mediump float;
			uniform sampler2D picture;
			in highp vec2 position;
			out vec4 color;
			void main()
			{
				color = position.y < 0.0 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(texture(picture, position).rgb, 1.0);
			})");
		if (vertex && fragment)
		{
			present_program = glCreateProgram();
			glAttachShader(present_program, vertex);
			glAttachShader(present_program, fragment);
			glLinkProgram(present_program);
			GLint success = 0;
			glGetProgramiv(present_program, GL_LINK_STATUS, &success);
			if (!success)
			{
				glDeleteProgram(present_program);
				present_program = 0;
			}
		}
		if (vertex) glDeleteShader(vertex);
		if (fragment) glDeleteShader(fragment);
		if (!present_program) return false;
		uniform_x = glGetUniformLocation(present_program, "pictureX");
		uniform_y = glGetUniformLocation(present_program, "pictureY");
		glUseProgram(present_program);
		glUniform1i(glGetUniformLocation(present_program, "picture"), 0);
		glUseProgram(0);
		glGenVertexArrays(1, &present_array);
		return true;
	}

	bool CreateFramebuffer()
	{
		framebuffer_width = GetGameWidth();
		framebuffer_height = GetGameHeight();
		if (!present_program && !CreatePresentProgram()) return false;
		glGenTextures(1, &color_texture);
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, color_texture);
		glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, framebuffer_width, framebuffer_height);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glBindTexture(GL_TEXTURE_2D, 0);
		glGenRenderbuffers(1, &depth_buffer);
		glBindRenderbuffer(GL_RENDERBUFFER, depth_buffer);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, framebuffer_width, framebuffer_height);
		glBindRenderbuffer(GL_RENDERBUFFER, 0);
		glGenFramebuffers(1, &framebuffer);
		glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color_texture, 0);
		glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_buffer);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE) return true;
		Log("ERROR: The picture for the screen could not be created.");
		return false;
	}

	/* D-Bus: keyboard and display */

	// The library belongs to the system and is loaded when it is needed first.
#define DBUS_FUNCTIONS \
	X(dbus_bus_get_private) X(dbus_connection_open_private) X(dbus_connection_close) X(dbus_connection_unref) \
	X(dbus_connection_set_exit_on_disconnect) X(dbus_connection_get_is_connected) X(dbus_connection_read_write) \
	X(dbus_connection_pop_message) X(dbus_connection_send) X(dbus_connection_flush) \
	X(dbus_connection_send_with_reply_and_block) X(dbus_message_new_method_call) X(dbus_message_new_method_return) \
	X(dbus_message_new_error) X(dbus_message_set_no_reply) X(dbus_message_get_no_reply) X(dbus_message_get_type) \
	X(dbus_message_is_method_call) X(dbus_message_unref) X(dbus_message_append_args) X(dbus_message_get_args) \
	X(dbus_message_iter_init) X(dbus_message_iter_init_append) X(dbus_message_iter_recurse) \
	X(dbus_message_iter_get_arg_type) X(dbus_message_iter_get_basic) X(dbus_message_iter_append_basic) \
	X(dbus_message_iter_open_container) X(dbus_message_iter_close_container)

	struct DBusLibrary
	{
#define X(name) decltype(&::name) name = nullptr;
		DBUS_FUNCTIONS
#undef X
		bool Load()
		{
			if (tried) return loaded;
			tried = true;
			void *library = dlopen("libdbus-1.so.3", RTLD_NOW | RTLD_LOCAL);
			loaded = library != nullptr;
#define X(name) if (loaded && !(name = reinterpret_cast<decltype(name)>(dlsym(library, #name)))) loaded = false;
			DBUS_FUNCTIONS
#undef X
			if (!loaded) Log("WARNING: D-Bus is not available: no keyboard, and the display may turn off during the game.");
			return loaded;
		}
	private:
		bool tried = false, loaded = false;
	} dbus;
#undef DBUS_FUNCTIONS

	DBusConnection *GetBus(DBusBusType type)
	{
		static DBusConnection *buses[2] = {};
		static bool tried[2] = {};
		const int index = type == DBUS_BUS_SYSTEM ? 1 : 0;
		if (tried[index] || !dbus.Load()) return buses[index];
		tried[index] = true;
		buses[index] = dbus.dbus_bus_get_private(type, nullptr);
		if (buses[index]) dbus.dbus_connection_set_exit_on_disconnect(buses[index], false);
		return buses[index];
	}

	void Send(DBusConnection *connection, DBusMessage *message)
	{
		if (!message) return;
		dbus.dbus_message_set_no_reply(message, true);
		dbus.dbus_connection_send(connection, message, nullptr);
		dbus.dbus_connection_flush(connection);
		dbus.dbus_message_unref(message);
	}

	/* Keyboard. It is a program of its own (Maliit) with a private D-Bus connection to each app. */

	constexpr const char *KeyboardPath = "/com/meego/inputmethod/uiserver1";
	constexpr const char *KeyboardInterface = "com.meego.inputmethod.uiserver1";
	constexpr const char *ContextInterface = "com.meego.inputmethod.inputcontext1";

	DBusConnection *keyboard = nullptr;
	bool keyboard_wanted = false, keyboard_password = false;
	SDL_Rect keyboard_field = {};
	int keyboard_height = 0; // the part of the picture that it covers
	std::string preedit; // text that the keyboard has not confirmed yet

	void DisconnectKeyboard()
	{
		if (!keyboard) return;
		dbus.dbus_connection_close(keyboard);
		dbus.dbus_connection_unref(keyboard);
		keyboard = nullptr;
	}

	bool ConnectKeyboard()
	{
		if (keyboard && dbus.dbus_connection_get_is_connected(keyboard)) return true;
		DisconnectKeyboard();
		DBusConnection *bus = GetBus(DBUS_BUS_SESSION);
		if (!bus) return false;
		DBusMessage *request = dbus.dbus_message_new_method_call("org.maliit.server", "/org/maliit/server/address", "org.freedesktop.DBus.Properties", "Get");
		if (!request) return false;
		const char *interface = "org.maliit.Server.Address", *property = "address";
		dbus.dbus_message_append_args(request, DBUS_TYPE_STRING, &interface, DBUS_TYPE_STRING, &property, DBUS_TYPE_INVALID);
		DBusMessage *reply = dbus.dbus_connection_send_with_reply_and_block(bus, request, 1000, nullptr);
		dbus.dbus_message_unref(request);
		std::string address;
		if (reply)
		{
			DBusMessageIter iter, value;
			if (dbus.dbus_message_iter_init(reply, &iter) && dbus.dbus_message_iter_get_arg_type(&iter) == DBUS_TYPE_VARIANT)
			{
				dbus.dbus_message_iter_recurse(&iter, &value);
				if (dbus.dbus_message_iter_get_arg_type(&value) == DBUS_TYPE_STRING)
				{
					const char *text = nullptr;
					dbus.dbus_message_iter_get_basic(&value, &text);
					if (text) address = text;
				}
			}
			dbus.dbus_message_unref(reply);
		}
		if (!address.empty()) keyboard = dbus.dbus_connection_open_private(address.c_str(), nullptr);
		if (!keyboard)
		{
			LogSilent("WARNING: The keyboard of the system cannot be reached.");
			return false;
		}
		dbus.dbus_connection_set_exit_on_disconnect(keyboard, false);
		return true;
	}

	void CallKeyboard(const char *method)
	{
		Send(keyboard, dbus.dbus_message_new_method_call(nullptr, KeyboardPath, KeyboardInterface, method));
	}

	void CallKeyboard(const char *method, dbus_int32_t value)
	{
		DBusMessage *message = dbus.dbus_message_new_method_call(nullptr, KeyboardPath, KeyboardInterface, method);
		if (message) dbus.dbus_message_append_args(message, DBUS_TYPE_INT32, &value, DBUS_TYPE_INVALID);
		Send(keyboard, message);
	}

	void AppendState(DBusMessageIter &map, const char *key, int type, const void *value)
	{
		const char signature[] = { static_cast<char>(type), 0 };
		DBusMessageIter entry, variant;
		dbus.dbus_message_iter_open_container(&map, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
		dbus.dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
		dbus.dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
		dbus.dbus_message_iter_append_basic(&variant, type, value);
		dbus.dbus_message_iter_close_container(&entry, &variant);
		dbus.dbus_message_iter_close_container(&map, &entry);
	}

	void SendKeyboardState(bool focus)
	{
		DBusMessage *message = dbus.dbus_message_new_method_call(nullptr, KeyboardPath, KeyboardInterface, "updateWidgetInformation");
		if (!message) return;
		DBusMessageIter iter, map;
		dbus.dbus_message_iter_init_append(message, &iter);
		dbus.dbus_message_iter_open_container(&iter, DBUS_TYPE_ARRAY, "{sv}", &map);
		const dbus_bool_t focus_state = focus, no = false, hidden = keyboard_password;
		const dbus_int32_t free_text = 0;
		// Qt::InputMethodHints: no automatic upper case and no predictions, because the text fields of the
		// game cannot show unconfirmed text. For passwords also: hidden text, sensitive data.
		const dbus_int32_t hints = 0x4 | 0x40 | (keyboard_password ? 0x1 | 0x2 : 0);
		AppendState(map, "focusState", DBUS_TYPE_BOOLEAN, &focus_state);
		if (focus)
		{
			AppendState(map, "contentType", DBUS_TYPE_INT32, &free_text);
			AppendState(map, "correctionEnabled", DBUS_TYPE_BOOLEAN, &no);
			AppendState(map, "predictionEnabled", DBUS_TYPE_BOOLEAN, &no);
			AppendState(map, "autocapitalizationEnabled", DBUS_TYPE_BOOLEAN, &no);
			AppendState(map, "hiddenText", DBUS_TYPE_BOOLEAN, &hidden);
			AppendState(map, "maliit-inputmethod-hints", DBUS_TYPE_INT32, &hints);
		}
		dbus.dbus_message_iter_close_container(&iter, &map);
		const dbus_bool_t focus_changed = true;
		dbus.dbus_message_iter_append_basic(&iter, DBUS_TYPE_BOOLEAN, &focus_changed);
		Send(keyboard, message);
	}

	void OpenKeyboard()
	{
		if (!ConnectKeyboard()) return;
		const dbus_int32_t angle = GetTurns() * 90;
		CallKeyboard("activateContext");
		SendKeyboardState(true);
		CallKeyboard("appOrientationAboutToChange", angle);
		CallKeyboard("appOrientationChanged", angle);
		CallKeyboard("showInputMethod");
	}

	void CloseKeyboard()
	{
		preedit.clear();
		keyboard_height = 0;
		if (!keyboard || !dbus.dbus_connection_get_is_connected(keyboard)) return;
		CallKeyboard("hideInputMethod");
		SendKeyboardState(false);
	}

	void InsertText(const char *text)
	{
		if (!text || !*text || !window) return;
		SDL_Event event;
		SDL_zero(event);
		event.type = SDL_EVENT_TEXT_INPUT;
		event.text.windowID = SDL_GetWindowID(window);
		// The event is handled later; SDL keeps only the pointer.
		static std::list<std::string> texts;
		texts.emplace_back(text);
		if (texts.size() > 64) texts.pop_front();
		event.text.text = texts.back().c_str();
		SDL_PushEvent(&event);
	}

	void ConfirmPreedit()
	{
		InsertText(preedit.c_str());
		preedit.clear();
	}

	// key: Qt::Key
	void OnKeyboardKey(bool down, int key, const char *text)
	{
		SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN;
		switch (key)
		{
		case 0x01000000: scancode = SDL_SCANCODE_ESCAPE; break;
		case 0x01000001: scancode = SDL_SCANCODE_TAB; break;
		case 0x01000003: scancode = SDL_SCANCODE_BACKSPACE; break;
		case 0x01000004: case 0x01000005: scancode = SDL_SCANCODE_RETURN; break;
		case 0x01000007: scancode = SDL_SCANCODE_DELETE; break;
		case 0x01000010: scancode = SDL_SCANCODE_HOME; break;
		case 0x01000011: scancode = SDL_SCANCODE_END; break;
		case 0x01000012: scancode = SDL_SCANCODE_LEFT; break;
		case 0x01000013: scancode = SDL_SCANCODE_UP; break;
		case 0x01000014: scancode = SDL_SCANCODE_RIGHT; break;
		case 0x01000015: scancode = SDL_SCANCODE_DOWN; break;
		default:
			if (down) InsertText(text);
			return;
		}
		if (down && scancode == SDL_SCANCODE_RETURN) ConfirmPreedit();
		SDL_Event event;
		SDL_zero(event);
		event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
		event.key.windowID = SDL_GetWindowID(window);
		event.key.scancode = scancode;
		event.key.key = SDL_GetKeyFromScancode(scancode, SDL_KMOD_NONE, false);
		event.key.down = down;
		SDL_PushEvent(&event);
	}

	void OnKeyboardMessage(DBusMessage *message)
	{
		const char *text = nullptr;
		dbus_int32_t type, key, modifiers, x, y, width, height;
		dbus_bool_t flag;
		bool answered = false;
		if (dbus.dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_CALL) return;
		if (dbus.dbus_message_is_method_call(message, ContextInterface, "commitString"))
		{
			if (dbus.dbus_message_get_args(message, nullptr, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID))
			{
				preedit.clear();
				if (keyboard_wanted) InsertText(text);
			}
		}
		else if (dbus.dbus_message_is_method_call(message, ContextInterface, "updatePreedit"))
		{
			if (dbus.dbus_message_get_args(message, nullptr, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID)) preedit = text;
		}
		else if (dbus.dbus_message_is_method_call(message, ContextInterface, "keyEvent"))
		{
			// QEvent::KeyPress is 6, KeyRelease is 7
			if (dbus.dbus_message_get_args(message, nullptr, DBUS_TYPE_INT32, &type, DBUS_TYPE_INT32, &key, DBUS_TYPE_INT32, &modifiers,
			                               DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID) && keyboard_wanted)
				OnKeyboardKey(type == 6, key, text);
		}
		else if (dbus.dbus_message_is_method_call(message, ContextInterface, "updateInputMethodArea"))
		{
			// In landscape, the keyboard is always wider than high, whichever way the area is turned.
			if (dbus.dbus_message_get_args(message, nullptr, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &y, DBUS_TYPE_INT32, &width,
			                               DBUS_TYPE_INT32, &height, DBUS_TYPE_INVALID))
				keyboard_height = std::clamp<int>(std::min(width, height), 0, GetGameHeight());
		}
		else if (dbus.dbus_message_is_method_call(message, ContextInterface, "imInitiatedHide"))
		{
			// Closed by the player: C4AbstractApp::UpdateTextInput then leaves the text field.
			if (keyboard_wanted && window)
			{
				ConfirmPreedit();
				SDL_StopTextInput(window);
			}
			keyboard_height = 0;
		}
		else if (!dbus.dbus_message_get_no_reply(message))
		{
			// The questions of the keyboard: there is neither a selection nor unconfirmed text on the screen.
			DBusMessage *reply = nullptr;
			flag = false;
			if (dbus.dbus_message_is_method_call(message, ContextInterface, "selection"))
			{
				text = "";
				if ((reply = dbus.dbus_message_new_method_return(message)))
					dbus.dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &flag, DBUS_TYPE_STRING, &text, DBUS_TYPE_INVALID);
			}
			else if (dbus.dbus_message_is_method_call(message, ContextInterface, "preeditRectangle"))
			{
				x = 0;
				if ((reply = dbus.dbus_message_new_method_return(message)))
					dbus.dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &flag, DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &x,
					                              DBUS_TYPE_INT32, &x, DBUS_TYPE_INT32, &x, DBUS_TYPE_INVALID);
			}
			if (reply)
			{
				answered = true;
				Send(keyboard, reply);
			}
		}
		if (!answered && !dbus.dbus_message_get_no_reply(message))
			if (DBusMessage *reply = dbus.dbus_message_new_method_return(message))
				Send(keyboard, reply);
	}

	void ReadKeyboard()
	{
		if (!keyboard) return;
		if (!dbus.dbus_connection_read_write(keyboard, 0))
		{
			// The keyboard was restarted. The next tap on a text field connects again.
			DisconnectKeyboard();
			keyboard_height = 0;
			if (keyboard_wanted && window) SDL_StopTextInput(window);
			return;
		}
		while (keyboard)
		{
			DBusMessage *message = dbus.dbus_connection_pop_message(keyboard);
			if (!message) break;
			OnKeyboardMessage(message);
			dbus.dbus_message_unref(message);
		}
	}

	void UpdateShift()
	{
		wanted_shift = 0;
		if (keyboard_wanted && keyboard_height > 0)
		{
			const int margin = GetGameHeight() / 40;
			wanted_shift = std::clamp(keyboard_field.y + keyboard_field.h + margin - (GetGameHeight() - keyboard_height), 0, keyboard_height);
		}
		shift += (wanted_shift - shift) / 4;
		if (std::fabs(shift - wanted_shift) < 1) shift = float(wanted_shift);
	}

	// The display turns off by itself if nobody touches it. While a game runs, ask for more time every now and then.
	void KeepDisplayOn(bool keep_on)
	{
		constexpr Uint64 Interval = 30000; // the system grants 60 seconds
		static Uint64 last_request = 0;
		static bool is_kept_on = false;
		const Uint64 now = SDL_GetTicks();
		if (keep_on ? is_kept_on && now - last_request < Interval : !is_kept_on) return;
		DBusConnection *bus = GetBus(DBUS_BUS_SYSTEM);
		is_kept_on = keep_on;
		last_request = now;
		if (!bus || !dbus.dbus_connection_get_is_connected(bus)) return;
		Send(bus, dbus.dbus_message_new_method_call("com.nokia.mce", "/com/nokia/mce/request", "com.nokia.mce.request",
			keep_on ? "req_display_blanking_pause" : "req_display_cancel_blanking_pause"));
		// Nobody waits for messages of the bus; do not let them pile up.
		dbus.dbus_connection_read_write(bus, 0);
		while (DBusMessage *message = dbus.dbus_connection_pop_message(bus)) dbus.dbus_message_unref(message);
	}
}

SDL_Window *C4Sailfish::CreateGameWindow(const char *title)
{
	if (window) return nullptr;
	if (!Connect() || !shell)
	{
		SDL_SetError("This home screen is not supported");
		return nullptr;
	}
	ReadScreenShape();
	orientation = wanted_orientation;
	SDL_PropertiesID properties = SDL_CreateProperties();
	SDL_SetStringProperty(properties, SDL_PROP_WINDOW_CREATE_TITLE_STRING, title);
	SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_WIDTH_NUMBER, screen_width);
	SDL_SetNumberProperty(properties, SDL_PROP_WINDOW_CREATE_HEIGHT_NUMBER, screen_height);
	SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_OPENGL_BOOLEAN, true);
	// SDL only knows xdg-shell. The home screen gives such windows less room and does not let them turn.
	SDL_SetBooleanProperty(properties, SDL_PROP_WINDOW_CREATE_WAYLAND_SURFACE_ROLE_CUSTOM_BOOLEAN, true);
	window = SDL_CreateWindowWithProperties(properties);
	SDL_DestroyProperties(properties);
	if (!window) return nullptr;

	auto *surface = static_cast<wl_surface *>(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr));
	shell_surface = surface ? wl_shell_get_shell_surface(shell, surface) : nullptr;
	if (!shell_surface)
	{
		SDL_DestroyWindow(window);
		window = nullptr;
		return nullptr;
	}
	wl_shell_surface_add_listener(shell_surface, &shell_surface_listener, nullptr);
	wl_shell_surface_set_class(shell_surface, SDL_GetAppMetadataProperty(SDL_PROP_APP_METADATA_IDENTIFIER_STRING));
	wl_shell_surface_set_title(shell_surface, title);
	wl_shell_surface_set_toplevel(shell_surface);
	if (surface_extension)
	{
		extended_surface = qt_surface_extension_get_extended_surface(surface_extension, surface);
		qt_extended_surface_add_listener(extended_surface, &extended_surface_listener, nullptr);
		qt_extended_surface_set_content_orientation_mask(extended_surface, orientation);
	}
	wl_display_flush(display);
	LogSilentF("SailfishOS: screen %dx%d, %dx%d mm, scale %.2f, cutouts %d and %d, corners %d", screen_width, screen_height,
	           screen_width_mm, screen_height_mm, GetDisplayScale(), cutout_top, cutout_bottom, corner_radius);
	return window;
}

void C4Sailfish::WindowDestroyed()
{
	if (!window) return;
	KeepDisplayOn(false);
	if (keyboard_wanted) CloseKeyboard();
	keyboard_wanted = false;
	DisconnectKeyboard();
	if (extended_surface) wl_proxy_destroy(reinterpret_cast<wl_proxy *>(extended_surface));
	if (shell_surface) wl_shell_surface_destroy(shell_surface);
	extended_surface = nullptr;
	shell_surface = nullptr;
	window = nullptr;
	in_background = false;
}

void C4Sailfish::GetGameSize(int &width, int &height)
{
	width = GetGameWidth();
	height = GetGameHeight();
}

float C4Sailfish::GetDisplayScale()
{
	if (screen_width <= 0) return 1.0f;
	// Without a sensible physical size, assume a phone, which is about 400 points wide.
	float scale = GetGameHeight() / 400.0f;
	const float diagonal_mm = std::hypot(float(screen_width_mm), float(screen_height_mm));
	if (screen_width_mm > 0 && screen_height_mm > 0 && diagonal_mm > 80 && diagonal_mm < 400)
	{
		const float dpi = std::hypot(float(screen_width), float(screen_height)) / diagonal_mm * 25.4f;
		if (dpi > 100 && dpi < 800) scale = dpi / 160;
	}
	return std::clamp(scale, 1.0f, 4.0f);
}

C4SafeInsets C4Sailfish::GetSafeInsets()
{
	// The part of a round corner that covers a square one, along the long side of the screen
	const int corner = static_cast<int>(corner_radius * 0.3f);
	const int top = std::max(cutout_top, corner), bottom = std::max(cutout_bottom, corner);
	C4SafeInsets result;
	switch (GetTurns())
	{
	case 0: result.Top = top; result.Bottom = bottom; break;
	case 1: result.Left = top; result.Right = bottom; break;
	case 2: result.Top = bottom; result.Bottom = top; break;
	case 3: result.Left = bottom; result.Right = top; break;
	}
	return result;
}

void C4Sailfish::BindFramebuffer()
{
	if (!window) return;
	if (framebuffer && (framebuffer_width != GetGameWidth() || framebuffer_height != GetGameHeight())) DestroyFramebuffer();
	if (!framebuffer && !CreateFramebuffer()) return;
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
}

void C4Sailfish::PresentFramebuffer()
{
	if (!window || !framebuffer || !present_program) return;
	UpdateShift();
	const GLenum depth = GL_DEPTH_ATTACHMENT;
	glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &depth);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, screen_width, screen_height);
	glDisable(GL_BLEND);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_CULL_FACE);
	glUseProgram(present_program);
	// Matches TurnFinger
	const float offset = shift / GetGameHeight();
	switch (GetTurns())
	{
	case 0: glUniform3f(uniform_x, 1, 0, 0); glUniform3f(uniform_y, 0, 1, offset); break;
	case 1: glUniform3f(uniform_x, 0, 1, 0); glUniform3f(uniform_y, -1, 0, 1 + offset); break;
	case 2: glUniform3f(uniform_x, -1, 0, 1); glUniform3f(uniform_y, 0, -1, 1 + offset); break;
	case 3: glUniform3f(uniform_x, 0, -1, 1); glUniform3f(uniform_y, 1, 0, offset); break;
	}
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, color_texture);
	glBindVertexArray(present_array);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glUseProgram(0);
	glEnable(GL_BLEND);
}

void C4Sailfish::DestroyFramebuffer()
{
	if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
	if (color_texture) glDeleteTextures(1, &color_texture);
	if (depth_buffer) glDeleteRenderbuffers(1, &depth_buffer);
	if (present_array) glDeleteVertexArrays(1, &present_array);
	if (present_program) glDeleteProgram(present_program);
	framebuffer = color_texture = depth_buffer = present_array = present_program = 0;
}

void C4Sailfish::TurnFinger(SDL_TouchFingerEvent &event)
{
	const float x = event.x, y = event.y;
	switch (GetTurns())
	{
	case 0: break;
	case 1: event.x = y; event.y = 1 - x; break;
	case 2: event.x = 1 - x; event.y = 1 - y; break;
	case 3: event.x = 1 - y; event.y = x; break;
	}
	event.y += shift / GetGameHeight();
}

void C4Sailfish::TurnMousePosition(float &x, float &y)
{
	if (screen_width <= 0) return;
	SDL_TouchFingerEvent position;
	SDL_zero(position);
	position.x = x / screen_width;
	position.y = y / screen_height;
	TurnFinger(position);
	x = position.x * GetGameWidth();
	y = position.y * GetGameHeight();
}

void C4Sailfish::SetTextInput(bool active, const SDL_Rect &field, bool is_password)
{
	const bool changed = active != keyboard_wanted || (active && is_password != keyboard_password);
	if (active) keyboard_field = field;
	keyboard_wanted = active;
	keyboard_password = active && is_password;
	if (!changed) return;
	if (active)
		OpenKeyboard();
	else
		CloseKeyboard();
}

void C4Sailfish::ShowKeyboardAgain()
{
	if (keyboard_wanted) OpenKeyboard();
}

void C4Sailfish::Execute(bool game_is_running)
{
	if (!window) return;
	ReadKeyboard();
	KeepDisplayOn(game_is_running && !in_background);
	if (orientation != wanted_orientation && !keyboard_wanted)
	{
		orientation = wanted_orientation;
		if (extended_surface)
		{
			qt_extended_surface_set_content_orientation_mask(extended_surface, orientation);
			wl_display_flush(display);
		}
		// The camera is at the other side now
		PushWindowEvent(SDL_EVENT_WINDOW_SAFE_AREA_CHANGED);
	}
}

bool C4Sailfish::IsInBackground()
{
	return in_background;
}

bool C4Sailfish::OpenURL(const char *url)
{
	// The way of all Qt apps. The sandbox leaves neither xdg-open nor the D-Bus service for links usable.
	if (!window_manager) return false;
	qt_windowmanager_open_url(window_manager, 0, url);
	wl_display_flush(display);
	return true;
}
