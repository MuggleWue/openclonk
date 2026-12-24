/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Watches the frame times while a game is running and writes drops and regular summaries to the log

#ifndef INC_C4PerformanceMonitor
#define INC_C4PerformanceMonitor

#include <chrono>

class C4PerformanceMonitor
{
public:
	// Tags at the start of log messages, used to filter the log
	static constexpr const char *TagSummary = "[PERF]";
	static constexpr const char *TagDrop = "[FPS]";

	void OnFrame();     // a frame was shown
	void OnSec1Timer(); // once per second
	void OnReturn();    // from the background: the time there does not count
	static void LogDevice(); // system data at program start

	// What the main thread is busy with
	enum Section { Other, Simulation, Light, World, Interface, Glass, Output, SectionCount };
	// Measures a section until the end of the block. Time in an inner section only counts there.
	class Timer
	{
	public:
		explicit Timer(Section section);
		~Timer();
		Timer(const Timer &) = delete;
		Timer &operator=(const Timer &) = delete;
	private:
		Section previous;
	};

private:
	using Clock = std::chrono::steady_clock;

	Section Enter(Section section); // returns the section before

	bool IsMeasuring() const;
	void Interrupt(); // game not running or in the background: measure anew afterwards
	void EndDrop();
	void WriteSummary();
	void ResetTimes();

	Clock::time_point last_frame{};
	Section current{Other};
	Clock::time_point section_start{};
	Clock::duration section_times[SectionCount]{}; // since the last summary
	std::vector<float> frame_times; // since the last summary, in milliseconds
	int32_t frames_this_second{0};
	int32_t seconds{0};        // measured since the last summary
	int32_t warmup{0};         // seconds to wait before drops are looked for
	int32_t min_fps{0};
	int32_t drop_count{0}, stall_count{0};
	float usual_fps{0.0f};     // running average outside of drops
	int32_t drop_seconds{0}, drop_min_fps{0};
	std::clock_t cpu_start{0};
};

#endif
