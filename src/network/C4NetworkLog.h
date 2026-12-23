/*
 * OpenClonk, http://www.openclonk.org
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 */
// Keeps a separate log of network games, made for finding out why one was slow, stuttered or broke off

#ifndef INC_C4NetworkLog
#define INC_C4NetworkLog

#include <chrono>
#include <map>
#include <set>

// Main thread only. Messages of the network thread arrive through the regular log (see OnLogMessage).
class C4NetworkLog
{
public:
	// Marks in the file, used to filter and count
	static constexpr const char *TagProblem = "[PROBLEM]";
	static constexpr const char *GameStart = "=== Network game start ";
	static constexpr const char *GameEnd = "=== Network game end ";

	~C4NetworkLog();

	// A network game that is hosted or joined. Everything until EndGame belongs to it.
	void BeginGame(bool host, const char *title);
	void SetEndReason(const char *reason, bool problem); // the first one counts
	void EndGame();
	bool IsActive() const { return active; }

	void Note(const char *format, ...) GNUC_FORMAT_ATTRIBUTE_O;
	void Problem(const char *format, ...) GNUC_FORMAT_ATTRIBUTE_O;
	void NoteOnce(const std::string &text); // for errors that come again and again

	// Called for every line of the regular log: takes over what is about the network. Never chat messages.
	void OnLogMessage(std::string_view message);

	void OnControl(bool ready); // the game wants to go on: is the input of all players there?
	void OnSec1Timer();
	void OnStatusChange();      // the devices have to agree on a new state (start, pause, join, ...)
	void OnStatusReached();
	void OnClientReady(const char *name);
	void OnClientLeaves(int32_t client_id) { leaving_clients.insert(client_id); } // it said goodbye
	bool OnClientDisconnect(int32_t client_id, const char *name); // returns whether it was lost unexpectedly

	// The file
	static std::string GetPath();
	std::optional<std::string> GetContents();
	bool Clear();

private:
	using Clock = std::chrono::steady_clock;

	struct PingStatistics
	{
		int32_t samples{0}, max{0}, lost_packets{0};
		int64_t sum{0};
		void Add(int32_t ping, int32_t lost);
		std::string ToString() const;
	};
	struct Peer
	{
		std::string name;
		PingStatistics recent, total; // since the last overview, in the whole game
		int32_t slow_seconds{0}, good_seconds{0}, worst_ping{0};
		bool slow{false};
		int32_t waits{0};             // how often the game waited for this device
	};
	struct WaitStatistics
	{
		int32_t count{0}, longest{0}; // milliseconds
		int64_t time{0};
		void Add(int32_t duration);
	};

	bool Open();
	void Write(const std::string &text);
	void WriteMark(const char *mark);
	void WriteOverview();
	void CheckPeers();
	void EndWait();
	std::string GetMissingClients();
	static bool IsGameRunning();

	FILE *file{nullptr};
	bool active{false};
	std::string end_reason;
	bool end_problem{false};
	int32_t problems{0};
	Clock::time_point start{}, last_second{}, status_change{};
	int32_t overview_seconds{0};

	std::map<int32_t, Peer> peers; // by client ID
	std::set<int32_t> leaving_clients;
	std::set<std::string> noted;
	std::string last_recovery;

	Clock::time_point wait_start{};
	std::set<int32_t> wait_clients;
	bool long_wait_noted{false};
	WaitStatistics recent_waits, total_waits;
	int32_t behind_seconds{0};
};

#endif
