/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */

#include "C4Include.h"
#include "network/C4NetworkLog.h"

#include "C4Version.h"
#include "config/C4Config.h"
#include "control/C4GameControl.h"
#include "game/C4Application.h"
#include "game/C4Game.h"
#include "game/C4PerformanceMonitor.h"
#include "network/C4Network2.h"

#ifdef _WIN32
#include <io.h>
#include <share.h>
#endif

namespace
{
constexpr int32_t overview_interval = 30;    // seconds
constexpr int32_t slow_ping = 400;           // milliseconds; from here on, players notice the delay
constexpr int32_t lossy_packets = 10;        // packets that had to be sent again within a second
constexpr int32_t slow_time = 3;             // seconds until a slow connection is reported, or a good one again
constexpr int32_t counted_wait = 100;        // milliseconds; shorter waits are normal
constexpr int32_t noticed_wait = 300;        // milliseconds; the game visibly stutters
constexpr int32_t max_wait_messages = 5;     // per overview, to keep the log readable
constexpr int32_t behind_frames = 76;        // two seconds of the game
constexpr int32_t behind_time = 5;           // seconds
constexpr size_t max_size = 1024 * 1024, kept_size = 512 * 1024;

int32_t Milliseconds(std::chrono::steady_clock::duration duration)
{
	return int32_t(std::chrono::duration_cast<std::chrono::milliseconds>(duration).count());
}

bool Contains(std::string_view text, std::initializer_list<const char *> parts)
{
	return std::any_of(parts.begin(), parts.end(), [text](const char *part) { return text.find(part) != std::string_view::npos; });
}

bool Truncate(FILE *file)
{
	fflush(file);
#ifdef _WIN32
	return !_chsize_s(_fileno(file), 0);
#else
	return !ftruncate(fileno(file), 0);
#endif
}
}

void C4NetworkLog::PingStatistics::Add(int32_t ping, int32_t lost)
{
	++samples;
	sum += ping;
	max = std::max(max, ping);
	lost_packets += lost;
}

std::string C4NetworkLog::PingStatistics::ToString() const
{
	if (!samples) return "ping unknown";
	return FormatString("ping average %d ms, highest %d ms, %d packets resent", int(sum / samples), int(max), int(lost_packets));
}

void C4NetworkLog::WaitStatistics::Add(int32_t duration)
{
	++count;
	time += duration;
	longest = std::max(longest, duration);
}

C4NetworkLog::~C4NetworkLog()
{
	if (file) fclose(file);
}

// *** File

std::string C4NetworkLog::GetPath()
{
	// Next to the regular log. That one has another number if the program runs more than once.
	std::string path = GetLogFilePath();
	const size_t extension = path.rfind(".log");
	return path.substr(0, extension) + "-Network.log";
}

bool C4NetworkLog::Open()
{
	if (file) return true;
	const std::string path = GetPath();
	std::string previous = LoadFileToString(path.c_str()).value_or(std::string());
#ifdef _WIN32
	file = _fsopen(path.c_str(), "ab", _SH_DENYWR);
#else
	file = fopen(path.c_str(), "ab");
#endif
	if (!file) return false;
	// Old games are dropped at some point, so the log does not grow without limit.
	if (previous.size() > max_size)
	{
		const size_t line = previous.find('\n', previous.size() - kept_size);
		previous.erase(0, line == std::string::npos ? previous.size() - kept_size : line + 1);
		if (Truncate(file)) fwrite(previous.data(), 1, previous.size(), file);
	}
	const size_t last_start = previous.rfind(GameStart);
	if (last_start != std::string::npos && previous.find(GameEnd, last_start) == std::string::npos)
		Write(std::string(TagProblem) + " The app ended during this network game (crash, out of memory or ended by the system)");
	return true;
}

std::optional<std::string> C4NetworkLog::GetContents()
{
	if (file) fflush(file);
	return LoadFileToString(GetPath().c_str());
}

bool C4NetworkLog::Clear()
{
	if (!FileExists(GetPath().c_str())) return true;
	return Open() && Truncate(file);
}

void C4NetworkLog::Write(const std::string &text)
{
	if (!Open()) return;
	const auto now = std::chrono::system_clock::now();
	const time_t seconds = std::chrono::system_clock::to_time_t(now);
	const int milliseconds = int(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
	char timestamp[16];
	strftime(timestamp, sizeof(timestamp), "%H:%M:%S", localtime(&seconds));
	fprintf(file, "[%s.%03d] %s\n", timestamp, milliseconds, text.c_str());
	fflush(file);
}

void C4NetworkLog::WriteMark(const char *mark)
{
	const time_t now = time(nullptr);
	char date[48];
	strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S", localtime(&now));
	Write(std::string(mark) + date + " ===");
}

void C4NetworkLog::Note(const char *format, ...)
{
	va_list args; va_start(args, format);
	const std::string text = FormatStringV(format, args);
	va_end(args);
	Write(text);
}

void C4NetworkLog::Problem(const char *format, ...)
{
	va_list args; va_start(args, format);
	const std::string text = FormatStringV(format, args);
	va_end(args);
	++problems;
	Write(std::string(TagProblem) + " " + text);
}

void C4NetworkLog::NoteOnce(const std::string &text)
{
	if (noted.insert(text).second) Write(text);
}

// *** Game

void C4NetworkLog::BeginGame(bool host, const char *title)
{
	EndGame();
	end_reason.clear();
	last_recovery.clear();
	end_problem = long_wait_noted = false;
	problems = overview_seconds = behind_seconds = 0;
	last_second = status_change = wait_start = {};
	peers.clear(); leaving_clients.clear(); wait_clients.clear(); noted.clear();
	recent_waits = total_waits = {};
	start = Clock::now();
	active = true;
	const auto &config = C4Config::Active().Network;
	WriteMark(GameStart);
	Note("Version: %s %s (%s)", C4VERSION, C4_OS, C4Application::Instance().GetRevision());
	Note("This device %s: %s", host ? "hosts" : "joins", title);
	if (host) Note("Game for %s%s", config.IsInternetGame() ? "the internet" : "the local network", config.IsLeagueGame() ? ", league" : "");
	Note("Ports: TCP %d, UDP %d, control mode %d, control rate %d", int(config.PortTCP), int(config.PortUDP), int(config.ControlMode), int(config.ControlRate));
}

void C4NetworkLog::SetEndReason(const char *reason, bool problem)
{
	if (!active || !end_reason.empty()) return;
	end_reason = reason;
	end_problem = problem;
}

void C4NetworkLog::EndGame()
{
	if (!active) return;
	EndWait();
	WriteOverview();
	const auto &network = C4Application::Instance().Network;
	if (end_reason.empty())
	{
		const auto state = network.Status.getState();
		const bool game_over = C4Game::HasActive() && C4Game::Active().GameOver;
		if (state == GS_Init) SetEndReason("no connection to the host", true);
		else if (state == GS_Lobby) SetEndReason("left the lobby", false);
		else SetEndReason(game_over ? "the round was over" : "left the running game", false);
	}
	if (end_problem) Problem("Network game ended: %s", end_reason.c_str());
	else Note("Network game ended: %s", end_reason.c_str());
	const int32_t seconds = Milliseconds(Clock::now() - start) / 1000;
	Note("Summary: %d min %d s, %d problems, waited %d times for other devices (%.1f s in total, longest %.1f s)", int(seconds / 60), int(seconds % 60), int(problems),
	     int(total_waits.count), total_waits.time / 1000.0, total_waits.longest / 1000.0);
	for (const auto &[id, peer] : peers)
		Note("Summary for %s: %s, waited for it %d times", peer.name.c_str(), peer.total.ToString().c_str(), int(peer.waits));
	WriteMark(GameEnd);
	active = false;
}

bool C4NetworkLog::IsGameRunning()
{
	return C4Game::HasActive() && C4Game::Active().IsRunning && C4Application::Instance().Network.isRunning();
}

void C4NetworkLog::OnLogMessage(std::string_view message)
{
	if (!active) return;
	if (message == LogAppPaused || message == LogAppResumed)
	{
		// The others have to wait meanwhile, and lose the connection after a while.
		if (message == LogAppPaused) Problem("The app went to the background");
		else Note("The app is in the foreground again");
		return;
	}
	if (message.starts_with(C4PerformanceMonitor::TagDrop) || message.starts_with("WARNING: the system is low on memory"))
	{
		Write("This device: " + std::string(message));
		return;
	}
	if (!message.starts_with("Network: ") && !message.starts_with("Adding address from puncher")) return;
	// one line for every few kilobytes of a download
	if (message.starts_with("Network: Res: added chunk") || message.starts_with("Network: Res: requesting chunk")) return;
	const std::string text(message.starts_with("Network: ") ? message.substr(9) : message);
	// repeated twice a second until the input arrives
	if (text.starts_with("Recovering: "))
	{
		if (text != last_recovery) Write(text);
		last_recovery = text;
		return;
	}
	// Attempts to connect that fail are normal: all addresses of the other device are tried.
	if (Contains(text, {"ping timeout", "closed (connection timeout", "Fatal", "fatal", " error", "damaged"}) ||
	    (Contains(text, {"could not"}) && !Contains(text, {"could not connect to"})))
		Problem("%s", text.c_str());
	else
		Write(text);
}

// *** Waiting for other devices

std::string C4NetworkLog::GetMissingClients()
{
	auto &network = C4Application::Instance().Network;
	auto &control = C4Application::Instance().Control;
	std::set<int32_t> missing;
	for (C4Network2Client *client = nullptr; (client = network.Clients.GetNextClient(client)); )
		if (client->isActivated() && !control.Network.ClientReady(client->getID(), control.ControlTick))
			missing.insert(client->getID());
	// In central mode, only the host knows whose input is missing.
	if (missing.empty() && !network.isHost()) missing.insert(C4ClientIDHost);
	// It may have arrived just now: keep those that were seen before.
	if (!missing.empty()) wait_clients = missing;
	std::string names;
	for (const int32_t id : wait_clients)
	{
		const C4Network2Client *client = network.Clients.GetClientByID(id);
		if (!client) continue;
		if (!names.empty()) names += ", ";
		names += client->isLocal() ? "this device" : client->getName();
	}
	return names.empty() ? "unknown" : names;
}

void C4NetworkLog::OnControl(bool ready)
{
	if (!active) return;
	if (C4Game::Active().HaltCount || !IsGameRunning())
	{
		// The game does not go on for another reason.
		wait_start = {};
		return;
	}
	const auto now = Clock::now();
	if (!ready)
	{
		if (wait_start == Clock::time_point{})
		{
			wait_start = now;
			wait_clients.clear();
			long_wait_noted = false;
		}
		else if (Milliseconds(now - wait_start) >= counted_wait)
		{
			const std::string names = GetMissingClients();
			// in case it never ends
			if (!long_wait_noted && Milliseconds(now - wait_start) >= 3000)
			{
				long_wait_noted = true;
				Problem("The game has been waiting for 3 s, input is missing from: %s", names.c_str());
			}
		}
	}
	else EndWait();
}

void C4NetworkLog::EndWait()
{
	if (wait_start == Clock::time_point{}) return;
	const int32_t duration = Milliseconds(Clock::now() - wait_start);
	wait_start = {};
	if (duration < counted_wait) return;
	recent_waits.Add(duration);
	total_waits.Add(duration);
	std::string names;
	for (const int32_t id : wait_clients)
	{
		const auto peer = peers.find(id);
		if (peer == peers.end()) continue;
		++peer->second.waits;
		names += (names.empty() ? "" : ", ") + peer->second.name;
	}
	if (duration >= noticed_wait && recent_waits.count <= max_wait_messages)
		Problem("The game waited %.1f s for input from: %s (frame %d)", duration / 1000.0, names.empty() ? "unknown" : names.c_str(), int(C4Game::Active().FrameCounter));
}

// *** Regular checks

void C4NetworkLog::OnSec1Timer()
{
	if (!active) return;
	const auto now = Clock::now();
	const bool running = IsGameRunning();
	if (last_second != Clock::time_point{})
	{
		const int32_t gap = Milliseconds(now - last_second);
		if (gap >= 3000)
		{
			// Loading takes its time, but nobody can play with a device that hangs.
			if (running) Problem("This device did not respond for %.1f s", gap / 1000.0);
			else Note("This device was busy for %.1f s", gap / 1000.0);
		}
	}
	last_second = now;
	CheckPeers();
	if (running)
	{
		const auto &control = C4Application::Instance().Control;
		const int32_t behind = control.Network.GetBehind(control.ControlTick) * control.ControlRate;
		if (behind < behind_frames) behind_seconds = 0;
		else if (++behind_seconds == behind_time) Problem("This device cannot keep up with the game: %d frames behind", int(behind));
	}
	if (++overview_seconds >= overview_interval) WriteOverview();
}

void C4NetworkLog::CheckPeers()
{
	auto &network = C4Application::Instance().Network;
	for (C4Network2Client *client = nullptr; (client = network.Clients.GetNextClient(client)); )
	{
		if (client->isLocal()) continue;
		C4Network2IOConnection *connection = client->getMsgConn();
		const int32_t ping = connection ? connection->getLag() : -1;
		Peer &peer = peers[client->getID()];
		peer.name = client->getName();
		if (ping < 0) continue;
		const int32_t lost = connection->getPacketLoss();
		peer.recent.Add(ping, lost);
		peer.total.Add(ping, lost);
		if (ping >= slow_ping || lost >= lossy_packets)
		{
			peer.good_seconds = 0;
			peer.worst_ping = std::max(peer.worst_ping, ping);
			if (++peer.slow_seconds >= slow_time && !peer.slow)
			{
				peer.slow = true;
				Problem("Bad connection to %s: ping %d ms, %d packets resent within a second", peer.name.c_str(), int(ping), int(lost));
			}
		}
		else if (!peer.slow)
		{
			peer.slow_seconds = peer.worst_ping = 0;
		}
		else if (++peer.good_seconds >= slow_time)
		{
			Note("Connection to %s is good again: ping %d ms, highest %d ms", peer.name.c_str(), int(ping), int(peer.worst_ping));
			peer.slow = false;
			peer.slow_seconds = peer.worst_ping = 0;
		}
	}
}

void C4NetworkLog::WriteOverview()
{
	overview_seconds = 0;
	auto &network = C4Application::Instance().Network;
	const auto &io = network.NetIO;
	const double in = (io.getProtIRate(P_TCP) + io.getProtIRate(P_UDP)) / 1024.0, out = (io.getProtORate(P_TCP) + io.getProtORate(P_UDP)) / 1024.0;
	if (IsGameRunning())
	{
		const auto &control = C4Application::Instance().Control;
		Note("Overview: %s, frame %d, %d FPS, in %.1f KiB/s, out %.1f KiB/s, input sent %d frames ahead, waited %d times (%.1f s, longest %.1f s)", network.Status.getStateName(),
		     int(C4Game::Active().FrameCounter), int(C4Game::Active().FPS), in, out, int(control.Network.getControlPreSend()), int(recent_waits.count), recent_waits.time / 1000.0, recent_waits.longest / 1000.0);
	}
	else
		Note("Overview: %s, in %.1f KiB/s, out %.1f KiB/s", network.Status.getStateName(), in, out);
	recent_waits = {};
	for (C4Network2Client *client = nullptr; (client = network.Clients.GetNextClient(client)); )
	{
		const auto peer = peers.find(client->getID());
		if (client->isLocal() || peer == peers.end()) continue;
		const C4Network2IOConnection *connection = client->getMsgConn();
		Note("  %s: %s, %s, %s", client->getName(), connection ? network.NetIO.getNetIOName(connection->getNetClass()) : "no direct connection",
		     peer->second.recent.ToString().c_str(), client->isObserver() ? "observer" : client->isActivated() ? "active" : "not active");
		peer->second.recent = {};
	}
	// downloads
	int32_t id = -1;
	while (C4Network2Res::Ref resource = network.ResList.getRefNextRes(id + 1))
	{
		id = resource->getResID();
		if (resource->isLoading()) Note("  Download: %s, %d%%", resource->getCore().getFileName(), int(resource->getPresentPercent()));
	}
}

// *** Events

void C4NetworkLog::OnStatusChange()
{
	status_change = Clock::now();
}

void C4NetworkLog::OnStatusReached()
{
	if (!active || status_change == Clock::time_point{}) return;
	const int32_t duration = Milliseconds(Clock::now() - status_change);
	status_change = {};
	if (duration >= 1000) Note("It took %.1f s until all devices were ready", duration / 1000.0);
}

void C4NetworkLog::OnClientReady(const char *name)
{
	if (!active || status_change == Clock::time_point{}) return;
	Note("%s is ready after %.1f s", name, Milliseconds(Clock::now() - status_change) / 1000.0);
}

bool C4NetworkLog::OnClientDisconnect(int32_t client_id, const char *name)
{
	if (!active) return false;
	if (!C4Application::Instance().Network.isHost() && client_id != C4ClientIDHost)
	{
		// The host decides whether this one stays in the game.
		Note("No direct connection to %s (the host passes everything on)", name);
		return false;
	}
	const bool game_over = C4Game::HasActive() && C4Game::Active().GameOver;
	const bool lost = !leaving_clients.erase(client_id) && !game_over;
	if (lost) Problem("Connection to %s lost", name);
	else Note("%s left the game", name);
	return lost;
}
