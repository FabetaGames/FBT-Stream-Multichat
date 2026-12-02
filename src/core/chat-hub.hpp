#pragma once

#include "core/local-server.hpp"

#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace uc {

/*
 * Routes chat between producers (browser collectors, native connectors) and
 * viewers (dock + overlays, connected over the local WebSocket).
 *
 * Wire protocol, server -> viewer (JSON text frames):
 *   {"t":"chat","id":N,"ts":ms,"sourceId":"..","platform":"..","label":"..","m":{...}}
 *   {"t":"delete","sourceId":"..","platform":"..","d":{...}}
 *   {"t":"history","items":[<chat>...]}
 *   {"t":"activity","items":[<chat>...]}  recent events only (subs, donations, follows, raids...)
 *   {"t":"sources","items":[{"id","platform","label","state","native","viewers"}...]}
 *   {"t":"clear"}
 *   {"t":"style","fonts":{"bubble":N,"clean":N,"compact":N}}  overlay font sizes set from the panel (0 = as in the URL)
 * viewer -> server:
 *   {"t":"hello"}                          request history + sources
 *   {"t":"cmd","cmd":"clear"|"clearActivity"|"openConnections"|"reload"|"settings","sourceId"?}
 *   {"t":"viewers","sourceId":"..","n":N}  viewer count for native sources (Twitch)
 *   {"t":"cmd","cmd":"overlayFont","style":"bubble"|"clean"|"compact","delta":±N}
 *
 * "m" follows the Social Stream Ninja message shape (chatname, chatmessage,
 * chatimg, nameColor, chatbadges, hasDonation, membership, textonly, event...).
 */
class ChatHub {
public:
	struct SourceInfo {
		std::string id;
		std::string platform;
		std::string label;
		std::string state = "waiting"; /* waiting | connected | live | offline | error | disabled */
		bool native = false;
		int64_t last_seen_ms = 0;
		int64_t viewers = -1; /* -1 = unknown */
		std::string login;    /* native Twitch channel, so pages can look up its viewer count */
	};

	using CommandHandler = std::function<void(const std::string &cmd, const std::string &source_id)>;

	explicit ChatHub(LocalServer &server);

	void set_history_size(size_t n);
	/* Runs on the server thread; keep it short and thread-safe. */
	void on_command(CommandHandler h) { on_command_ = std::move(h); }

	/* Replaces the configured source list (keeps live states of ids that remain). */
	void set_sources(const std::vector<SourceInfo> &sources);
	void set_source_state(const std::string &source_id, const std::string &state);
	void set_viewers(const std::string &source_id, int64_t viewers);

	/* A collector page delivered a payload: {"t":"chat","m":{..}} | {"t":"delete","d":{..}} | {"t":"status","s":".."} */
	void ingest_collector(const std::string &source_id, const std::string &payload_json);
	/* Native connectors publish an SSN-shaped message object directly. */
	void publish_chat(const std::string &source_id, const std::string &message_json);

	void clear();

	/* Overlay font sizes per style; 0 means "use the size in the overlay URL". */
	void set_overlay_fonts(int bubble, int clean, int compact);
	void overlay_fonts(int &bubble, int &clean, int &compact) const;
	/* Marks sources silent for longer than timeout_ms as offline. Call periodically. */
	void expire_stale(int64_t now_ms, int64_t timeout_ms);

	/* Wire these to the LocalServer handlers. */
	void handle_viewer_open(LocalServer::ClientId id);
	void handle_viewer_message(LocalServer::ClientId id, const std::string &text);
	void handle_viewer_close(LocalServer::ClientId id);

	static int64_t now_ms();
	/* True for SSN-shaped messages that are events: subs, donations, follows, raids... */
	static bool is_activity(const std::string &message_json);

private:
	std::string sources_json_locked() const;
	void broadcast_sources_locked();
	void touch_locked(const std::string &source_id, const std::string &state);

	LocalServer &server_;
	mutable std::mutex mutex_;
	std::deque<std::string> history_;
	std::deque<std::string> activity_; /* events kept apart so chat traffic does not push them out */
	size_t history_size_ = 150;
	uint64_t next_id_ = 1;
	std::map<std::string, SourceInfo> sources_;
	std::vector<std::string> source_order_;
	CommandHandler on_command_;
	int font_bubble_ = 0, font_clean_ = 0, font_compact_ = 0;
	std::string style_json_locked() const;
};

} // namespace uc
