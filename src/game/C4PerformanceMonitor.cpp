/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "game/C4PerformanceMonitor.h"

#include "game/C4Application.h"
#include "game/C4Game.h"
#include "game/C4GraphicsSystem.h"
#include "object/C4GameObjects.h"
#include "platform/C4Window.h"

#include <thread>
#ifdef __APPLE__
#include <mach/mach.h>
#include <sys/sysctl.h>
#endif

namespace
{
constexpr int32_t summary_interval = 60;  // seconds
constexpr int32_t warmup_seconds = 5;     // the first seconds of a game are always uneven
constexpr float stall_time = 250.0f;      // a single frame that takes this long is noticed as a stall
constexpr float drop_factor = 0.6f;       // below this part of the usual rate it is a drop
constexpr float recovered_factor = 0.8f;
constexpr int32_t max_messages = 20;      // of stalls and drops each per summary, to keep the log readable

// Memory in use by this process in MiB, 0 if unknown
int32_t GetUsedMemory()
{
#ifdef __linux__
	if (FILE *file = fopen("/proc/self/statm", "r"))
	{
		long total = 0, resident = 0;
		const int read = fscanf(file, "%ld %ld", &total, &resident);
		fclose(file);
		if (read == 2) return int32_t(int64_t(resident) * sysconf(_SC_PAGESIZE) / (1024 * 1024));
	}
#elif defined(__APPLE__)
	// The value that the system compares with the limit for apps
	task_vm_info_data_t info;
	mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
	if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&info), &count) == KERN_SUCCESS)
		return int32_t(info.phys_footprint / (1024 * 1024));
#endif
	return 0;
}

std::string GetScene()
{
	auto &game = C4Game::Active();
	return FormatString("frame %d, %d objects, game speed %d, memory %d MiB", int(game.FrameCounter), int(game.Objects.ObjectCount()), int(game.FPS), int(GetUsedMemory()));
}
}

void C4PerformanceMonitor::LogDevice()
{
	int32_t memory = 0;
#ifdef __linux__
	memory = int32_t(int64_t(sysconf(_SC_PHYS_PAGES)) * sysconf(_SC_PAGESIZE) / (1024 * 1024));
#elif defined(__APPLE__)
	uint64_t bytes = 0;
	size_t size = sizeof(bytes);
	if (!sysctlbyname("hw.memsize", &bytes, &size, nullptr, 0)) memory = int32_t(bytes / (1024 * 1024));
#endif
	auto &app = C4Application::Instance();
	LogSilentF("%s device: %d processors, %d MiB memory, display scale %.2f", TagSummary, int(std::thread::hardware_concurrency()), int(memory),
	           app.pWindow ? app.pWindow->GetDisplayScale() : 1.0f);
}

bool C4PerformanceMonitor::IsMeasuring() const
{
	return C4Application::Instance().Active && C4Game::HasActive() && C4Game::Active().IsRunning && !C4Game::Active().HaltCount;
}

C4PerformanceMonitor::Timer::Timer(Section section)
	: previous(C4Application::Instance().GraphicsSystem.PerformanceMonitor.Enter(section)) {}

C4PerformanceMonitor::Timer::~Timer()
{
	C4Application::Instance().GraphicsSystem.PerformanceMonitor.Enter(previous);
}

C4PerformanceMonitor::Section C4PerformanceMonitor::Enter(Section section)
{
	const auto now = Clock::now();
	section_times[current] += now - section_start;
	section_start = now;
	return std::exchange(current, section);
}

void C4PerformanceMonitor::OnReturn()
{
	if (warmup != warmup_seconds) Interrupt();
	section_start = Clock::now();
}

void C4PerformanceMonitor::Interrupt()
{
	EndDrop();
	WriteSummary();
	last_frame = {};
	frames_this_second = 0;
	usual_fps = 0.0f;
	warmup = warmup_seconds;
}

void C4PerformanceMonitor::OnFrame()
{
	if (!IsMeasuring())
	{
		last_frame = {};
		return;
	}
	const auto now = Clock::now();
	if (last_frame != Clock::time_point{} && !warmup)
	{
		const float time = std::chrono::duration<float, std::milli>(now - last_frame).count();
		frame_times.push_back(time);
		if (time >= stall_time && ++stall_count <= max_messages)
			LogSilentF("%s stall: one frame took %d ms (%s)", TagDrop, int(time), GetScene().c_str());
	}
	last_frame = now;
	++frames_this_second;
}

void C4PerformanceMonitor::OnSec1Timer()
{
	if (!IsMeasuring())
	{
		if (warmup != warmup_seconds) Interrupt();
		return;
	}
	const int32_t fps = std::exchange(frames_this_second, 0);
	if (warmup)
	{
		if (!--warmup)
		{
			usual_fps = float(fps);
			ResetTimes();
		}
		return;
	}
	min_fps = seconds ? std::min(min_fps, fps) : fps;
	++seconds;
	if (drop_seconds)
	{
		if (fps >= usual_fps * recovered_factor)
			EndDrop();
		else
		{
			++drop_seconds;
			drop_min_fps = std::min(drop_min_fps, fps);
			// A lasting change, such as a new frame limit or a warm device: this is the usual rate now.
			if (drop_seconds >= 30)
			{
				EndDrop();
				usual_fps = float(fps);
			}
		}
	}
	else if (fps < usual_fps * drop_factor)
	{
		drop_seconds = 1;
		drop_min_fps = fps;
		if (++drop_count <= max_messages)
			LogSilentF("%s drop: %d FPS instead of %d (%s)", TagDrop, int(fps), int(usual_fps + 0.5f), GetScene().c_str());
	}
	else
		usual_fps += (fps - usual_fps) * 0.1f;
	if (seconds >= summary_interval) WriteSummary();
}

void C4PerformanceMonitor::EndDrop()
{
	if (drop_seconds && drop_count <= max_messages)
		LogSilentF("%s drop ended after %d s, lowest %d FPS", TagDrop, int(drop_seconds), int(drop_min_fps));
	drop_seconds = 0;
}

void C4PerformanceMonitor::WriteSummary()
{
	if (seconds && !frame_times.empty())
	{
		std::sort(frame_times.begin(), frame_times.end());
		const auto percentile = [this](float part) { return frame_times[std::min(frame_times.size() - 1, size_t(frame_times.size() * part))]; };
		const float cpu = 100.0f * float(std::clock() - cpu_start) / CLOCKS_PER_SEC / seconds;
		LogSilentF("%s %d s: average %d FPS, lowest %d FPS, frame time median %.1f ms, 95%% %.1f ms, 99%% %.1f ms, longest %.1f ms, %d drops, %d stalls, processor %d%% (%s)",
		           TagSummary, int(seconds), int(frame_times.size() / seconds), int(min_fps), percentile(0.5f), percentile(0.95f), percentile(0.99f), frame_times.back(),
		           int(drop_count), int(stall_count), int(cpu), C4Game::HasActive() ? GetScene().c_str() : "");
		// A long output means that the graphics chip is the bottleneck: the main thread waits for it there.
		const auto part = [this](Section section) { return std::chrono::duration<float, std::milli>(section_times[section]).count() / frame_times.size(); };
		LogSilentF("%s time per frame: game logic %.1f ms, light %.1f ms, world %.1f ms, interface %.1f ms, glass %.1f ms, output %.1f ms, idle and other %.1f ms",
		           TagSummary, part(Simulation), part(Light), part(World), part(Interface), part(Glass), part(Output), part(Other));
	}
	frame_times.clear();
	seconds = drop_count = stall_count = 0;
	ResetTimes();
}

void C4PerformanceMonitor::ResetTimes()
{
	cpu_start = std::clock();
	section_start = Clock::now();
	std::fill(std::begin(section_times), std::end(section_times), Clock::duration::zero());
}
