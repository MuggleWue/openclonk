/*
 * A stand-in for the home screen of SailfishOS, to test the app without a device.
 * It has one touch screen in portrait and shows nothing; run.py builds it and
 * tells it through a named pipe what to do:
 *
 *   down ID X Y, move ID X Y, up ID   a finger, in pixels of the portrait screen
 *   shot FILE                         save the screen as a PNG file
 *   visibility N                      QWindow::Visibility: 0 hidden, 3 minimized, 5 full screen
 *   transform N                       how the device is held (wl_output.transform)
 *   close                             close the app
 */

#include <errno.h>
#include <fcntl.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <wayland-server-protocol.h>
#include <wayland-server.h>

#include "wayland-surface-extension-server-protocol.h"

enum { MaxCallbacks = 64, MaxOutputs = 16 };

static struct wl_display *display;
static int screen_width = 1080, screen_height = 2520, width_mm = 68, height_mm = 158, transform = 0;
static struct wl_resource *outputs[MaxOutputs], *callbacks[MaxCallbacks], *surface, *attached, *touch, *extended;
static int output_count, callback_count, visible = 1;
static unsigned char *picture;
static int picture_width, picture_height, picture_stride;
static unsigned frames;

static uint32_t Now(void)
{
	struct timespec time;
	clock_gettime(CLOCK_MONOTONIC, &time);
	return (uint32_t)(time.tv_sec * 1000 + time.tv_nsec / 1000000);
}

static struct wl_resource *Create(struct wl_client *client, const struct wl_interface *interface, uint32_t version, uint32_t id,
                                  const void *implementation, wl_resource_destroy_func_t destroyed)
{
	struct wl_resource *resource = wl_resource_create(client, interface, (int)version, id);
	wl_resource_set_implementation(resource, implementation, NULL, destroyed);
	return resource;
}

static void Destroy(struct wl_client *client, struct wl_resource *resource) { wl_resource_destroy(resource); }

static void Remove(struct wl_resource **list, int *count, struct wl_resource *resource)
{
	for (int i = 0; i < *count; ++i)
		if (list[i] == resource) { list[i] = list[--*count]; return; }
}

/* Surfaces */

static void SurfaceAttach(struct wl_client *client, struct wl_resource *resource, struct wl_resource *buffer, int32_t x, int32_t y) { attached = buffer; }
static void SurfaceRect(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y, int32_t width, int32_t height) {}
static void SurfaceRegion(struct wl_client *client, struct wl_resource *resource, struct wl_resource *region) {}
static void SurfaceNumber(struct wl_client *client, struct wl_resource *resource, int32_t number) {}
static void SurfaceDestroyed(struct wl_resource *resource) { if (surface == resource) surface = NULL; }
static void CallbackDestroyed(struct wl_resource *resource) { Remove(callbacks, &callback_count, resource); }

static void SurfaceFrame(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	struct wl_resource *callback = Create(client, &wl_callback_interface, 1, id, NULL, CallbackDestroyed);
	if (callback_count < MaxCallbacks) callbacks[callback_count++] = callback;
}

static void SurfaceCommit(struct wl_client *client, struct wl_resource *resource)
{
	if (!attached) return;
	struct wl_shm_buffer *buffer = wl_shm_buffer_get(attached);
	if (buffer && wl_shm_buffer_get_width(buffer) >= screen_width / 2)
	{
		surface = resource;
		picture_width = wl_shm_buffer_get_width(buffer);
		picture_height = wl_shm_buffer_get_height(buffer);
		picture_stride = wl_shm_buffer_get_stride(buffer);
		picture = realloc(picture, (size_t)picture_stride * picture_height);
		wl_shm_buffer_begin_access(buffer);
		memcpy(picture, wl_shm_buffer_get_data(buffer), (size_t)picture_stride * picture_height);
		wl_shm_buffer_end_access(buffer);
		++frames;
	}
	wl_buffer_send_release(attached);
	attached = NULL;
}

static const struct wl_surface_interface surface_implementation = {
	.destroy = Destroy, .attach = SurfaceAttach, .damage = SurfaceRect, .frame = SurfaceFrame,
	.set_opaque_region = SurfaceRegion, .set_input_region = SurfaceRegion, .commit = SurfaceCommit,
	.set_buffer_transform = SurfaceNumber, .set_buffer_scale = SurfaceNumber, .damage_buffer = SurfaceRect };

static void RegionRect(struct wl_client *client, struct wl_resource *resource, int32_t x, int32_t y, int32_t width, int32_t height) {}
static const struct wl_region_interface region_implementation = { Destroy, RegionRect, RegionRect };

static void CreateSurface(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	Create(client, &wl_surface_interface, wl_resource_get_version(resource), id, &surface_implementation, SurfaceDestroyed);
}

static void CreateRegion(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	Create(client, &wl_region_interface, 1, id, &region_implementation, NULL);
}

static const struct wl_compositor_interface compositor_implementation = { CreateSurface, CreateRegion };

static void BindCompositor(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	Create(client, &wl_compositor_interface, version, id, &compositor_implementation, NULL);
}

/* Windows. Everything that the app does not use is left out and would end this program. */

static void ShellToplevel(struct wl_client *client, struct wl_resource *resource) { puts("window"); }
static void ShellTitle(struct wl_client *client, struct wl_resource *resource, const char *title) { printf("title %s\n", title); }
static void ShellClass(struct wl_client *client, struct wl_resource *resource, const char *class) { printf("class %s\n", class); }
static const struct wl_shell_surface_interface shell_surface_implementation = {
	.set_toplevel = ShellToplevel, .set_title = ShellTitle, .set_class = ShellClass };

static void GetShellSurface(struct wl_client *client, struct wl_resource *resource, uint32_t id, struct wl_resource *window)
{
	Create(client, &wl_shell_surface_interface, 1, id, &shell_surface_implementation, NULL);
}

static const struct wl_shell_interface shell_implementation = { GetShellSurface };

static void BindShell(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	Create(client, &wl_shell_interface, 1, id, &shell_implementation, NULL);
}

static void ExtendedOrientation(struct wl_client *client, struct wl_resource *resource, int32_t orientation) { printf("orientation %d\n", orientation); }
static void ExtendedDestroyed(struct wl_resource *resource) { if (extended == resource) extended = NULL; }
static const struct qt_extended_surface_interface extended_implementation = { .set_content_orientation_mask = ExtendedOrientation };

static void GetExtendedSurface(struct wl_client *client, struct wl_resource *resource, uint32_t id, struct wl_resource *window)
{
	extended = Create(client, &qt_extended_surface_interface, 1, id, &extended_implementation, ExtendedDestroyed);
	qt_extended_surface_send_onscreen_visibility(extended, 5);
}

static const struct qt_surface_extension_interface extension_implementation = { GetExtendedSurface };

static void BindExtension(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	Create(client, &qt_surface_extension_interface, 1, id, &extension_implementation, NULL);
}

static void OpenUrl(struct wl_client *client, struct wl_resource *resource, uint32_t remaining, const char *url) { printf("url %s\n", url); }
static const struct qt_windowmanager_interface window_manager_implementation = { OpenUrl };

static void BindWindowManager(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	Create(client, &qt_windowmanager_interface, 1, id, &window_manager_implementation, NULL);
}

/* Screen and fingers */

static void SendOutput(struct wl_resource *output)
{
	wl_output_send_geometry(output, 0, 0, width_mm, height_mm, WL_OUTPUT_SUBPIXEL_UNKNOWN, "Test", "Test", transform);
	wl_output_send_mode(output, WL_OUTPUT_MODE_CURRENT | WL_OUTPUT_MODE_PREFERRED, screen_width, screen_height, 60000);
	if (wl_resource_get_version(output) < 2) return;
	wl_output_send_scale(output, 1);
	wl_output_send_done(output);
}

static void OutputDestroyed(struct wl_resource *resource) { Remove(outputs, &output_count, resource); }

static void BindOutput(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *output = Create(client, &wl_output_interface, version, id, NULL, OutputDestroyed);
	if (output_count < MaxOutputs) outputs[output_count++] = output;
	SendOutput(output);
}

static const struct wl_touch_interface touch_implementation = { Destroy };
static void TouchDestroyed(struct wl_resource *resource) { if (touch == resource) touch = NULL; }

static void GetTouch(struct wl_client *client, struct wl_resource *resource, uint32_t id)
{
	touch = Create(client, &wl_touch_interface, wl_resource_get_version(resource), id, &touch_implementation, TouchDestroyed);
}

static const struct wl_seat_interface seat_implementation = { .get_touch = GetTouch, .release = Destroy };

static void BindSeat(struct wl_client *client, void *data, uint32_t version, uint32_t id)
{
	struct wl_resource *seat = Create(client, &wl_seat_interface, version, id, &seat_implementation, NULL);
	wl_seat_send_capabilities(seat, WL_SEAT_CAPABILITY_TOUCH);
	if (version >= 2) wl_seat_send_name(seat, "test");
}

/* Commands */

static void SavePicture(const char *filename)
{
	FILE *file = picture ? fopen(filename, "wb") : NULL;
	if (!file) { printf("error %s\n", picture ? strerror(errno) : "no picture yet"); return; }
	png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
	png_infop info = png_create_info_struct(png);
	png_init_io(png, file);
	png_set_compression_level(png, 1);
	png_set_IHDR(png, info, (png_uint_32)picture_width, (png_uint_32)picture_height, 8, PNG_COLOR_TYPE_RGB,
	             PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
	png_write_info(png, info);
	png_set_bgr(png);
	png_set_filler(png, 0, PNG_FILLER_AFTER);
	for (int y = 0; y < picture_height; ++y) png_write_row(png, picture + (size_t)y * picture_stride);
	png_write_end(png, NULL);
	png_destroy_write_struct(&png, &info);
	fclose(file);
	printf("shot %u\n", frames);
}

static void Execute(const char *command)
{
	char filename[1024];
	int id;
	double x, y;
	if (sscanf(command, "down %d %lf %lf", &id, &x, &y) == 3 && touch && surface)
	{
		wl_touch_send_down(touch, wl_display_next_serial(display), Now(), surface, id, wl_fixed_from_double(x), wl_fixed_from_double(y));
		wl_touch_send_frame(touch);
	}
	else if (sscanf(command, "move %d %lf %lf", &id, &x, &y) == 3 && touch)
	{
		wl_touch_send_motion(touch, Now(), id, wl_fixed_from_double(x), wl_fixed_from_double(y));
		wl_touch_send_frame(touch);
	}
	else if (sscanf(command, "up %d", &id) == 1 && touch)
	{
		wl_touch_send_up(touch, wl_display_next_serial(display), Now(), id);
		wl_touch_send_frame(touch);
	}
	else if (sscanf(command, "shot %1023[^\n]", filename) == 1) SavePicture(filename);
	else if (sscanf(command, "visibility %d", &id) == 1 && extended)
	{
		visible = id != 0 && id != 3;
		qt_extended_surface_send_onscreen_visibility(extended, id);
	}
	else if (sscanf(command, "transform %d", &id) == 1)
	{
		transform = id;
		for (int i = 0; i < output_count; ++i) SendOutput(outputs[i]);
	}
	else if (!strcmp(command, "close") && extended) qt_extended_surface_send_close(extended);
	else printf("error cannot do: %s\n", command);
}

static int ReadCommands(int pipe, uint32_t mask, void *data)
{
	static char buffer[4096];
	static size_t length;
	const ssize_t count = read(pipe, buffer + length, sizeof(buffer) - length - 1);
	if (count <= 0) return 0;
	length += (size_t)count;
	buffer[length] = 0;
	for (char *end; (end = strchr(buffer, '\n')); )
	{
		*end = 0;
		Execute(buffer);
		length -= (size_t)(end + 1 - buffer);
		memmove(buffer, end + 1, length + 1);
	}
	return 0;
}

static struct wl_event_source *frame_timer;

static int NextFrame(void *data)
{
	while (visible && callback_count)
	{
		struct wl_resource *callback = callbacks[0];
		wl_callback_send_done(callback, Now());
		wl_resource_destroy(callback);
	}
	wl_event_source_timer_update(frame_timer, 16);
	return 0;
}

int main(int argc, char **argv)
{
	if (argc != 3 && argc != 7)
	{
		fprintf(stderr, "Usage: %s SOCKET PIPE [WIDTH HEIGHT WIDTH_MM HEIGHT_MM]\n", argv[0]);
		return 1;
	}
	if (argc == 7)
	{
		screen_width = atoi(argv[3]);
		screen_height = atoi(argv[4]);
		width_mm = atoi(argv[5]);
		height_mm = atoi(argv[6]);
	}
	setvbuf(stdout, NULL, _IOLBF, 0);
	const int pipe = open(argv[2], O_RDWR | O_NONBLOCK);
	display = wl_display_create();
	if (pipe < 0 || wl_display_add_socket(display, argv[1])) { perror(argv[0]); return 1; }
	wl_display_init_shm(display);
	wl_global_create(display, &wl_compositor_interface, 4, NULL, BindCompositor);
	wl_global_create(display, &wl_shell_interface, 1, NULL, BindShell);
	wl_global_create(display, &wl_output_interface, 2, NULL, BindOutput);
	wl_global_create(display, &wl_seat_interface, 5, NULL, BindSeat);
	wl_global_create(display, &qt_surface_extension_interface, 1, NULL, BindExtension);
	wl_global_create(display, &qt_windowmanager_interface, 1, NULL, BindWindowManager);
	struct wl_event_loop *loop = wl_display_get_event_loop(display);
	wl_event_loop_add_fd(loop, pipe, WL_EVENT_READABLE, ReadCommands, NULL);
	frame_timer = wl_event_loop_add_timer(loop, NextFrame, NULL);
	NextFrame(NULL);
	puts("ready");
	wl_display_run(display);
	return 0;
}
