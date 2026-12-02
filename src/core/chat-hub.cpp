#include "core/chat-hub.hpp"
#include "core/json-lite.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>

namespace uc {

namespace {
constexpr size_t kMaxPayload = 512 * 1024;
}

ChatHub::ChatHub(LocalServer &server) : server_(server) {}

int64_t ChatHub::now_ms()
{
	using namespace std::chrono;
	return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

bool ChatHub::is_activity(const std::string &m)
{
	std::string event = json::get_string(m, "event");
	if (event == "viewer_update")
		return false;
	return !event.empty() || !json::get_string(m, "hasDonation").empty() ||
	       !json::get_string(m, "membership").empty();
}

void ChatHub::set_history_size(size_t n)
{
	std::lock_guard<std::mutex> lock(mutex_);
	history_size_ = n;
	while (history_.size() > history_size_)
		history_.pop_front();
}

void ChatHub::set_sources(const std::vector<SourceInfo> &sources)
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::map<std::string, SourceInfo> next;
	source_order_.clear();
	for (const auto &s : sources) {
		SourceInfo info = s;
		auto old = sources_.find(s.id);
		if (old != sources_.end() && s.state != "disabled" && old->second.platform == s.platform) {
			info.state = old->second.state;
			info.last_seen_ms = old->second.last_seen_ms;
			info.viewers = old->second.viewers;
		}
		next[s.id] = info;
		source_order_.push_back(s.id);
	}
	sources_.swap(next);
	broadcast_sources_locked();
}

void ChatHub::set_source_state(const std::string &source_id, const std::string &state)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = sources_.find(source_id);
	if (it == sources_.end() || it->second.state == state)
		return;
	it->second.state = state;
	broadcast_sources_locked();
}

void ChatHub::set_viewers(const std::string &source_id, int64_t viewers)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = sources_.find(source_id);
	if (it == sources_.end() || it->second.viewers == viewers)
		return;
	it->second.viewers = viewers;
	broadcast_sources_locked();
}

void ChatHub::touch_locked(const std::string &source_id, const std::string &state)
{
	auto it = sources_.find(source_id);
	if (it == sources_.end())
		return;
	it->second.last_seen_ms = now_ms();
	if (it->second.state != state) {
		it->second.state = state;
		broadcast_sources_locked();
	}
}

void ChatHub::ingest_collector(const std::string &source_id, const std::string &payload)
{
	if (payload.size() > kMaxPayload || !json::is_object(payload))
		return;

	std::string type = json::get_string(payload, "t");
	if (type == "chat") {
		std::string m = json::get_raw(payload, "m");
		if (m.empty() || m[0] != '{')
			return;
		publish_chat(source_id, m);
	} else if (type == "delete") {
		std::string d = json::get_raw(payload, "d");
		if (d.empty())
			return;
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = sources_.find(source_id);
		if (it == sources_.end())
			return;
		server_.broadcast("{\"t\":\"delete\",\"sourceId\":" + json::quote(source_id) +
				  ",\"platform\":" + json::quote(it->second.platform) + ",\"d\":" + d + "}");
	} else if (type == "viewers") {
		std::string n = json::get_raw(payload, "n");
		if (n.empty() || n.size() > 18)
			return;
		set_viewers(source_id, std::max<int64_t>(0, strtoll(n.c_str(), nullptr, 10)));
	} else if (type == "status") {
		std::string s = json::get_string(payload, "s");
		std::lock_guard<std::mutex> lock(mutex_);
		/* A loaded page counts as connected; chat flowing upgrades it to live. */
		auto it = sources_.find(source_id);
		if (it == sources_.end())
			return;
		std::string next = it->second.state == "live" ? "live" : "connected";
		if (s == "error" || s == "waiting")
			next = s;
		touch_locked(source_id, next);
	}
}

void ChatHub::publish_chat(const std::string &source_id, const std::string &message_json)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = sources_.find(source_id);
	if (it == sources_.end() || it->second.state == "disabled")
		return;

	std::string envelope = "{\"t\":\"chat\",\"id\":" + std::to_string(next_id_++) +
			       ",\"ts\":" + std::to_string(now_ms()) + ",\"sourceId\":" + json::quote(source_id) +
			       ",\"platform\":" + json::quote(it->second.platform) +
			       ",\"label\":" + json::quote(it->second.label) + ",\"m\":" + message_json + "}";

	history_.push_back(envelope);
	while (history_.size() > history_size_)
		history_.pop_front();
	if (is_activity(message_json)) {
		activity_.push_back(envelope);
		while (activity_.size() > 200)
			activity_.pop_front();
	}

	touch_locked(source_id, "live");
	server_.broadcast(envelope);
}

void ChatHub::clear()
{
	std::lock_guard<std::mutex> lock(mutex_);
	history_.clear();
	server_.broadcast("{\"t\":\"clear\"}");
}

std::string ChatHub::style_json_locked() const
{
	return "{\"t\":\"style\",\"fonts\":{\"bubble\":" + std::to_string(font_bubble_) +
	       ",\"clean\":" + std::to_string(font_clean_) + ",\"compact\":" + std::to_string(font_compact_) + "}}";
}

void ChatHub::set_overlay_fonts(int bubble, int clean, int compact)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto clamp = [](int v) {
		return v <= 0 ? 0 : std::min(96, std::max(8, v));
	};
	font_bubble_ = clamp(bubble);
	font_clean_ = clamp(clean);
	font_compact_ = clamp(compact);
	server_.broadcast(style_json_locked());
}

void ChatHub::overlay_fonts(int &bubble, int &clean, int &compact) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	bubble = font_bubble_;
	clean = font_clean_;
	compact = font_compact_;
}

void ChatHub::expire_stale(int64_t now, int64_t timeout_ms)
{
	std::lock_guard<std::mutex> lock(mutex_);
	bool changed = false;
	for (auto &kv : sources_) {
		SourceInfo &s = kv.second;
		if (s.native || s.state == "disabled" || s.state == "waiting" || s.state == "offline")
			continue;
		if (s.last_seen_ms && now - s.last_seen_ms > timeout_ms) {
			s.state = "offline";
			changed = true;
		}
	}
	if (changed)
		broadcast_sources_locked();
}

std::string ChatHub::sources_json_locked() const
{
	std::string out = "{\"t\":\"sources\",\"items\":[";
	bool first = true;
	for (const auto &id : source_order_) {
		auto it = sources_.find(id);
		if (it == sources_.end())
			continue;
		const SourceInfo &s = it->second;
		if (!first)
			out += ",";
		first = false;
		out += "{\"id\":" + json::quote(s.id) + ",\"platform\":" + json::quote(s.platform) +
		       ",\"label\":" + json::quote(s.label) + ",\"state\":" + json::quote(s.state) +
		       ",\"native\":" + (s.native ? "true" : "false") +
		       ",\"viewers\":" + (s.viewers < 0 ? std::string("null") : std::to_string(s.viewers)) +
		       (s.login.empty() ? std::string() : ",\"login\":" + json::quote(s.login)) + "}";
	}
	out += "]}";
	return out;
}

void ChatHub::broadcast_sources_locked()
{
	server_.broadcast(sources_json_locked());
}

void ChatHub::handle_viewer_open(LocalServer::ClientId) {}

void ChatHub::handle_viewer_message(LocalServer::ClientId id, const std::string &text)
{
	if (text.size() > 4096 || !json::is_object(text))
		return;
	std::string type = json::get_string(text, "t");
	if (type == "hello") {
		auto join = [](const char *kind, const std::deque<std::string> &items) {
			std::string out = std::string("{\"t\":\"") + kind + "\",\"items\":[";
			bool first = true;
			for (const auto &h : items) {
				if (!first)
					out += ",";
				first = false;
				out += h;
			}
			return out + "]}";
		};
		std::string history, activity, sources, style;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			history = join("history", history_);
			activity = join("activity", activity_);
			sources = sources_json_locked();
			style = style_json_locked();
		}
		server_.send(id, sources);
		server_.send(id, history);
		server_.send(id, activity);
		server_.send(id, style);
	} else if (type == "viewers") {
		/* Pages may report counts only for native sources; browser collectors report their own. */
		std::string source_id = json::get_string(text, "sourceId");
		std::string n = json::get_raw(text, "n");
		bool native = false;
		{
			std::lock_guard<std::mutex> lock(mutex_);
			auto it = sources_.find(source_id);
			native = it != sources_.end() && it->second.native;
		}
		if (native && !n.empty() && n.size() <= 18)
			set_viewers(source_id, std::max<int64_t>(0, strtoll(n.c_str(), nullptr, 10)));
	} else if (type == "cmd") {
		std::string cmd = json::get_string(text, "cmd");
		std::string source_id = json::get_string(text, "sourceId");
		if (cmd == "clear") {
			clear();
		} else if (cmd == "overlayFont") {
			std::string style = json::get_string(text, "style");
			std::string delta_raw = json::get_raw(text, "delta");
			int delta = delta_raw.empty() || delta_raw.size() > 4 ? 0 : atoi(delta_raw.c_str());
			int b, c, k;
			overlay_fonts(b, c, k);
			/* The overlay default is 20 px; the first click starts from there. */
			auto step = [delta](int v) {
				return (v > 0 ? v : 20) + delta;
			};
			if (style == "bubble")
				b = step(b);
			else if (style == "clean")
				c = step(c);
			else if (style == "compact")
				k = step(k);
			else if (style == "reset")
				b = c = k = 0;
			else
				return;
			set_overlay_fonts(b, c, k);
			if (on_command_)
				on_command_("overlayFont", std::string());
		} else if (cmd == "clearActivity") {
			std::lock_guard<std::mutex> lock(mutex_);
			activity_.clear();
			server_.broadcast("{\"t\":\"clearActivity\"}");
		} else if ((cmd == "openConnections" || cmd == "reload" || cmd == "settings" || cmd == "openPages") &&
			   on_command_) {
			on_command_(cmd, source_id);
		}
	}
}

void ChatHub::handle_viewer_close(LocalServer::ClientId) {}

} // namespace uc
