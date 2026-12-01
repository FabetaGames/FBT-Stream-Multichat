#pragma once

#include <atomic>
#include <map>
#include <string>
#include <thread>

namespace uc {

class ChatHub;

/*
 * Anonymous, read-only Twitch chat over IRC (irc.chat.twitch.tv:6667).
 * No browser, no login, no API key: a single socket and a small thread.
 */
class TwitchIrc {
public:
	TwitchIrc(ChatHub &hub, std::string source_id, std::string channel);
	~TwitchIrc();
	TwitchIrc(const TwitchIrc &) = delete;
	TwitchIrc &operator=(const TwitchIrc &) = delete;

	void start();
	void stop();

	/* Exposed for tests: converts one raw IRC line into an SSN-shaped message (empty if not chat). */
	static std::string line_to_message(const std::string &line);
	static std::string normalize_channel(const std::string &input);

private:
	void run();
	bool session();

	ChatHub &hub_;
	std::string source_id_;
	std::string channel_;
	std::thread thread_;
	std::atomic<bool> running_{false};
};

} // namespace uc
