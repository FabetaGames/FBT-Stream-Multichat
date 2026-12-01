#include "core/twitch-irc.hpp"
#include "core/chat-hub.hpp"
#include "core/json-lite.hpp"
#include "core/log.hpp"
#include "core/net.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <vector>

namespace uc {

namespace {

std::string unescape_tag(const std::string &v)
{
	std::string out;
	for (size_t i = 0; i < v.size(); i++) {
		if (v[i] != '\\' || i + 1 >= v.size()) {
			out.push_back(v[i]);
			continue;
		}
		char n = v[++i];
		switch (n) {
		case ':':
			out.push_back(';');
			break;
		case 's':
			out.push_back(' ');
			break;
		case 'r':
			out.push_back('\r');
			break;
		case 'n':
			out.push_back('\n');
			break;
		default:
			out.push_back(n);
		}
	}
	return out;
}

std::string html_escape(const std::string &s)
{
	std::string out;
	out.reserve(s.size());
	for (char c : s) {
		switch (c) {
		case '&':
			out += "&amp;";
			break;
		case '<':
			out += "&lt;";
			break;
		case '>':
			out += "&gt;";
			break;
		case '"':
			out += "&quot;";
			break;
		case '\'':
			out += "&#39;";
			break;
		default:
			out.push_back(c);
		}
	}
	return out;
}

struct IrcLine {
	std::map<std::string, std::string> tags;
	std::string prefix;
	std::string command;
	std::vector<std::string> params;
	std::string trailing;
	bool has_trailing = false;
};

IrcLine parse_irc(const std::string &raw)
{
	IrcLine l;
	size_t i = 0;
	if (i < raw.size() && raw[i] == '@') {
		size_t sp = raw.find(' ', i);
		std::string tags = raw.substr(1, sp == std::string::npos ? std::string::npos : sp - 1);
		size_t start = 0;
		while (start <= tags.size()) {
			size_t semi = tags.find(';', start);
			std::string kv =
				tags.substr(start, semi == std::string::npos ? std::string::npos : semi - start);
			size_t eq = kv.find('=');
			if (!kv.empty())
				l.tags[kv.substr(0, eq)] = eq == std::string::npos ? ""
										   : unescape_tag(kv.substr(eq + 1));
			if (semi == std::string::npos)
				break;
			start = semi + 1;
		}
		i = sp == std::string::npos ? raw.size() : sp + 1;
	}
	if (i < raw.size() && raw[i] == ':') {
		size_t sp = raw.find(' ', i);
		l.prefix = raw.substr(i + 1, sp == std::string::npos ? std::string::npos : sp - i - 1);
		i = sp == std::string::npos ? raw.size() : sp + 1;
	}
	size_t sp = raw.find(' ', i);
	l.command = raw.substr(i, sp == std::string::npos ? std::string::npos : sp - i);
	i = sp == std::string::npos ? raw.size() : sp + 1;
	while (i < raw.size()) {
		if (raw[i] == ':') {
			l.trailing = raw.substr(i + 1);
			l.has_trailing = true;
			break;
		}
		sp = raw.find(' ', i);
		l.params.push_back(raw.substr(i, sp == std::string::npos ? std::string::npos : sp - i));
		i = sp == std::string::npos ? raw.size() : sp + 1;
	}
	return l;
}

/* Byte offset of each code point, plus a terminating offset. Twitch emote ranges count code points. */
std::vector<size_t> codepoint_offsets(const std::string &s)
{
	std::vector<size_t> offs;
	for (size_t i = 0; i < s.size(); i++)
		if (((unsigned char)s[i] & 0xC0) != 0x80)
			offs.push_back(i);
	offs.push_back(s.size());
	return offs;
}

std::string render_message(const std::string &text, const std::string &emotes_tag)
{
	struct Range {
		size_t start, end;
		std::string id;
	};
	std::vector<Range> ranges;
	/* emotes=25:0-4,12-16/1902:6-10 */
	size_t start = 0;
	while (!emotes_tag.empty() && start <= emotes_tag.size()) {
		size_t slash = emotes_tag.find('/', start);
		std::string group =
			emotes_tag.substr(start, slash == std::string::npos ? std::string::npos : slash - start);
		size_t colon = group.find(':');
		if (colon != std::string::npos) {
			std::string id = group.substr(0, colon);
			std::string list = group.substr(colon + 1);
			size_t p = 0;
			while (p <= list.size()) {
				size_t comma = list.find(',', p);
				std::string r =
					list.substr(p, comma == std::string::npos ? std::string::npos : comma - p);
				size_t dash = r.find('-');
				if (dash != std::string::npos) {
					Range rg{strtoul(r.substr(0, dash).c_str(), nullptr, 10),
						 strtoul(r.substr(dash + 1).c_str(), nullptr, 10), id};
					if (rg.end >= rg.start)
						ranges.push_back(rg);
				}
				if (comma == std::string::npos)
					break;
				p = comma + 1;
			}
		}
		if (slash == std::string::npos)
			break;
		start = slash + 1;
	}
	std::sort(ranges.begin(), ranges.end(), [](const Range &a, const Range &b) { return a.start < b.start; });

	auto offs = codepoint_offsets(text);
	size_t cp_count = offs.size() - 1;
	std::string out;
	size_t cp = 0;
	for (const Range &r : ranges) {
		if (r.start < cp || r.end >= cp_count)
			continue;
		out += html_escape(text.substr(offs[cp], offs[r.start] - offs[cp]));
		std::string name = text.substr(offs[r.start], offs[r.end + 1] - offs[r.start]);
		bool safe_id = std::all_of(r.id.begin(), r.id.end(),
					   [](unsigned char c) { return std::isalnum(c) || c == '_'; });
		if (safe_id)
			out += "<img class=\"emote\" src=\"https://static-cdn.jtvnw.net/emoticons/v2/" + r.id +
			       "/default/dark/2.0\" alt=\"" + html_escape(name) + "\">";
		else
			out += html_escape(name);
		cp = r.end + 1;
	}
	out += html_escape(text.substr(offs[cp]));
	return out;
}

std::string badges_json(const std::string &badges_tag)
{
	static const std::map<std::string, std::string> labels = {
		{"broadcaster", "Streamer"}, {"moderator", "Mod"},   {"vip", "VIP"},
		{"subscriber", "Sub"},       {"founder", "Founder"}, {"staff", "Staff"},
		{"partner", "Partner"},      {"premium", "Prime"},   {"turbo", "Turbo"},
	};
	std::string out = "[";
	bool first = true;
	size_t start = 0;
	while (!badges_tag.empty() && start <= badges_tag.size()) {
		size_t comma = badges_tag.find(',', start);
		std::string b =
			badges_tag.substr(start, comma == std::string::npos ? std::string::npos : comma - start);
		std::string name = b.substr(0, b.find('/'));
		auto it = labels.find(name);
		if (it != labels.end()) {
			if (!first)
				out += ",";
			first = false;
			out += "{\"type\":\"text\",\"text\":" + json::quote(it->second) +
			       ",\"key\":" + json::quote(name) + "}";
		}
		if (comma == std::string::npos)
			break;
		start = comma + 1;
	}
	return out + "]";
}

std::string tag(const IrcLine &l, const char *key)
{
	auto it = l.tags.find(key);
	return it == l.tags.end() ? std::string() : it->second;
}

std::string nick_from_prefix(const std::string &prefix)
{
	return prefix.substr(0, prefix.find('!'));
}

} // namespace

std::string TwitchIrc::normalize_channel(const std::string &input)
{
	std::string s = input;
	/* Accept full URLs like https://www.twitch.tv/name or twitch.tv/popout/name/chat */
	size_t pos = s.find("twitch.tv/");
	if (pos != std::string::npos) {
		s = s.substr(pos + 10);
		if (s.rfind("popout/", 0) == 0)
			s = s.substr(7);
		s = s.substr(0, s.find_first_of("/?#"));
	}
	if (!s.empty() && (s[0] == '#' || s[0] == '@'))
		s = s.substr(1);
	std::string out;
	for (unsigned char c : s)
		if (std::isalnum(c) || c == '_')
			out.push_back((char)std::tolower(c));
	return out;
}

std::string TwitchIrc::line_to_message(const std::string &raw)
{
	IrcLine l = parse_irc(raw);
	if (l.command != "PRIVMSG" && l.command != "USERNOTICE")
		return {};

	std::string name = tag(l, "display-name");
	if (name.empty())
		name = tag(l, "login");
	if (name.empty())
		name = nick_from_prefix(l.prefix);

	std::string text = l.trailing;
	bool action = false;
	if (text.size() > 8 &&
	    text.rfind("\x01"
		       "ACTION ",
		       0) == 0 &&
	    text.back() == '\x01') {
		text = text.substr(8, text.size() - 9);
		action = true;
	}

	std::string html = text.empty() ? std::string() : render_message(text, tag(l, "emotes"));
	if (action)
		html = "<i>" + html + "</i>";

	std::string event;
	std::string donation;
	std::string membership;
	if (l.command == "USERNOTICE") {
		event = tag(l, "msg-id");
		std::string sys = html_escape(tag(l, "system-msg"));
		html = html.empty() ? sys : sys + " &mdash; " + html;
		if (event == "sub" || event == "resub" || event == "subgift" || event == "submysterygift" ||
		    event == "giftpaidupgrade" || event == "primepaidupgrade")
			membership = "Sub";
	}
	std::string bits = tag(l, "bits");
	if (!bits.empty())
		donation = bits + (bits == "1" ? " bit" : " bits");

	std::string m = "{\"chatname\":" + json::quote(name) + ",\"chatmessage\":" + json::quote(html) +
			",\"chatimg\":\"\",\"nameColor\":" + json::quote(tag(l, "color")) +
			",\"chatbadges\":" + badges_json(tag(l, "badges")) +
			",\"hasDonation\":" + json::quote(donation) + ",\"membership\":" + json::quote(membership) +
			",\"textonly\":false,\"type\":\"twitch\"" + ",\"id\":" + json::quote(tag(l, "id")) +
			",\"userid\":" + json::quote(tag(l, "user-id"));
	if (!event.empty())
		m += ",\"event\":" + json::quote(event);
	m += "}";
	return m;
}

TwitchIrc::TwitchIrc(ChatHub &hub, std::string source_id, std::string channel)
	: hub_(hub),
	  source_id_(std::move(source_id)),
	  channel_(normalize_channel(channel))
{
}

TwitchIrc::~TwitchIrc()
{
	stop();
}

void TwitchIrc::start()
{
	if (running_ || channel_.empty()) {
		if (channel_.empty())
			hub_.set_source_state(source_id_, "error");
		return;
	}
	running_ = true;
	thread_ = std::thread(&TwitchIrc::run, this);
}

void TwitchIrc::stop()
{
	running_ = false;
	if (thread_.joinable())
		thread_.join();
}

void TwitchIrc::run()
{
	int backoff_s = 2;
	while (running_) {
		bool ok = session();
		if (!running_)
			break;
		hub_.set_source_state(source_id_, "offline");
		if (ok)
			backoff_s = 2;
		/* Sleep in small steps so stop() stays responsive. */
		for (int i = 0; i < backoff_s * 10 && running_; i++)
			std::this_thread::sleep_for(std::chrono::milliseconds(100));
		backoff_s = std::min(backoff_s * 2, 60);
	}
}

bool TwitchIrc::session()
{
	net::socket_t s = net::connect_tcp("irc.chat.twitch.tv", 6667, 8000);
	if (s == net::invalid_socket) {
		uc::log(LogLevel::Warning, "twitch #%s: connection failed", channel_.c_str());
		return false;
	}

	std::mt19937 rng((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
	std::string nick = "justinfan" + std::to_string(10000 + rng() % 80000);
	std::string hello = "CAP REQ :twitch.tv/tags twitch.tv/commands\r\n"
			    "PASS SCHMOOPIIE\r\n"
			    "NICK " +
			    nick + "\r\nJOIN #" + channel_ + "\r\n";
	if (!net::send_all(s, hello.data(), hello.size())) {
		net::close_socket(s);
		return false;
	}

	bool joined = false;
	std::string buf;
	char chunk[8192];
	auto last_rx = std::chrono::steady_clock::now();
	auto last_ping = last_rx;

	while (running_) {
		int r = net::wait_readable(s, 250);
		auto now = std::chrono::steady_clock::now();
		if (r < 0)
			break;
		if (r == 0) {
			if (now - last_ping > std::chrono::seconds(120)) {
				const char *ping = "PING :unified-chat\r\n";
				net::send_all(s, ping, strlen(ping));
				last_ping = now;
			}
			if (now - last_rx > std::chrono::seconds(330))
				break; /* silent connection */
			continue;
		}
		int n = (int)::recv(s, chunk, (int)sizeof(chunk), 0);
		if (n <= 0)
			break;
		last_rx = now;
		buf.append(chunk, (size_t)n);

		size_t eol;
		while ((eol = buf.find("\r\n")) != std::string::npos) {
			std::string line = buf.substr(0, eol);
			buf.erase(0, eol + 2);
			if (line.rfind("PING", 0) == 0) {
				std::string pong = "PONG" + line.substr(4) + "\r\n";
				net::send_all(s, pong.data(), pong.size());
				continue;
			}
			IrcLine l = parse_irc(line);
			if (l.command == "RECONNECT") {
				net::close_socket(s);
				return true;
			}
			if (l.command == "NOTICE" && l.trailing.find("authentication failed") != std::string::npos) {
				hub_.set_source_state(source_id_, "error");
			}
			if (!joined && (l.command == "366" || l.command == "ROOMSTATE")) {
				joined = true;
				hub_.set_source_state(source_id_, "connected");
				uc::log(LogLevel::Info, "twitch #%s: joined", channel_.c_str());
			}
			if (l.command == "CLEARMSG") {
				std::string id = tag(l, "target-msg-id");
				if (!id.empty())
					hub_.ingest_collector(source_id_, "{\"t\":\"delete\",\"d\":{\"id\":" +
										  json::quote(id) + "}}");
				continue;
			}
			if (l.command == "CLEARCHAT") {
				std::string uid = tag(l, "target-user-id");
				if (!uid.empty())
					hub_.ingest_collector(source_id_, "{\"t\":\"delete\",\"d\":{\"userid\":" +
										  json::quote(uid) + "}}");
				continue;
			}
			std::string m = line_to_message(line);
			if (!m.empty())
				hub_.publish_chat(source_id_, m);
		}
		if (buf.size() > 1024 * 1024)
			break;
	}
	net::close_socket(s);
	return joined;
}

} // namespace uc
