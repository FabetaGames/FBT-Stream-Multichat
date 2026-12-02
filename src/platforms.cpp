#include "platforms.hpp"

#include <algorithm>
#include <cctype>

namespace uc {

const std::vector<PlatformInfo> &platforms()
{
	static const std::vector<PlatformInfo> list = {
		{"twitch", "Twitch", true, false, "nome do canal (ex.: gaules)", {}},
		{"youtube",
		 "YouTube",
		 false,
		 false,
		 "link do canal ou da live (ou o @ exato, ex.: @canal-abc)",
		 {"youtube-api.js", "lazy:ssn/youtube.js"}},
		{"kick", "Kick", false, false, "nome do canal", {"kick-ws.js", "lazy:ssn/kick.js"}},
		{"tiktok", "TikTok", false, false, "@usuario", {"ssn/inject/tiktok-gift.js", "ssn/tiktok.js"}},
		{"facebook", "Facebook", false, true, "link do vídeo ao vivo", {"ssn/facebook.js"}},
		{"instagram", "Instagram", false, true, "@usuario ou link da live", {"ssn/instagram.js"}},
		{"x", "X (Twitter)", false, true, "link do chat da transmissão", {"ssn/x.js"}},
		{"steam", "Steam", false, false, "SteamID64 ou link do chat", {"ssn/steam.js"}},
		{"bilibili",
		 "Bilibili (live.bilibili.com)",
		 false,
		 false,
		 "número da sala ou link",
		 {"ssn/bilibilicom.js"}},
		{"bilibilitv", "Bilibili.tv", false, false, "link da live", {"ssn/bilibili.js"}},
		{"gosh", "Gosh Live", false, false, "canal ou link", {"ssn/gosh.js"}},
		{"starvios",
		 "Starvios",
		 false,
		 false,
		 "canal ou link do chat popout",
		 {"ssn/inject/starvios.js", "ssn/starvios.js"}},
		{"velora", "Velora", false, false, "canal ou link", {"ssn/velora.js"}},
		{"custom", "Personalizado", false, false, "link da página do chat", {"custom.js"}},
	};
	return list;
}

const PlatformInfo *find_platform(const std::string &id)
{
	for (const auto &p : platforms())
		if (p.id == id)
			return &p;
	return nullptr;
}

namespace {

std::string trim(const std::string &s)
{
	size_t a = s.find_first_not_of(" \t\r\n");
	size_t b = s.find_last_not_of(" \t\r\n");
	return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

bool is_url(const std::string &s)
{
	return s.rfind("http://", 0) == 0 || s.rfind("https://", 0) == 0;
}

/* Keeps only characters that are safe inside a URL path segment. */
std::string slug(std::string s)
{
	while (!s.empty() && (s[0] == '@' || s[0] == '/' || s[0] == '#'))
		s.erase(0, 1);
	while (!s.empty() && s.back() == '/')
		s.pop_back();
	std::string out;
	for (unsigned char c : s)
		if (std::isalnum(c) || c == '_' || c == '-' || c == '.')
			out.push_back((char)c);
	return out;
}

std::string path_after(const std::string &url, const std::string &host)
{
	size_t p = url.find(host);
	if (p == std::string::npos)
		return {};
	std::string rest = url.substr(p + host.size());
	return rest.substr(0, rest.find_first_of("?#"));
}

std::string query_param(const std::string &url, const std::string &key)
{
	size_t q = url.find('?');
	while (q != std::string::npos) {
		size_t start = q + 1;
		if (url.compare(start, key.size() + 1, key + "=") == 0) {
			size_t end = url.find_first_of("&#", start);
			return url.substr(start + key.size() + 1,
					  end == std::string::npos ? std::string::npos : end - start - key.size() - 1);
		}
		q = url.find('&', start);
	}
	return {};
}

bool looks_like_video_id(const std::string &s)
{
	return s.size() == 11 &&
	       std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
}

std::string youtube_url(const std::string &in)
{
	auto chat = [](const std::string &id) {
		return "https://www.youtube.com/live_chat?is_popout=1&v=" + id;
	};
	if (is_url(in)) {
		if (in.find("/live_chat") != std::string::npos)
			return in;
		std::string v = query_param(in, "v");
		if (looks_like_video_id(v))
			return chat(v);
		std::string short_path = path_after(in, "youtu.be/");
		if (looks_like_video_id(slug(short_path)))
			return chat(slug(short_path));
		std::string path = path_after(in, "youtube.com/");
		if (path.rfind("live/", 0) == 0 && looks_like_video_id(slug(path.substr(5))))
			return chat(slug(path.substr(5)));
		/* Channel page (@handle, /channel/UC..., /c/name): its /live page redirects to the current stream. */
		while (!path.empty() && path.back() == '/')
			path.pop_back();
		if (path.size() >= 5 && path.compare(path.size() - 5, 5, "/live") == 0)
			path.erase(path.size() - 5);
		return "https://www.youtube.com/" + path + "/live";
	}
	if (in[0] != '@' && looks_like_video_id(in))
		return chat(in);
	return "https://www.youtube.com/@" + slug(in) + "/live";
}

std::string kick_url(const std::string &raw)
{
	/* "canal#123456" pins the chatroom id, for when Kick's API refuses to tell it. */
	std::string in = raw, room;
	size_t hash = raw.find('#');
	if (hash != std::string::npos && hash > 0) {
		in = raw.substr(0, hash);
		for (char c : raw.substr(hash + 1))
			if (c >= '0' && c <= '9')
				room.push_back(c);
	}
	std::string channel = in;
	if (is_url(in)) {
		std::string path = path_after(in, "kick.com/");
		if (path.rfind("popout/", 0) == 0)
			path = path.substr(7);
		channel = path.substr(0, path.find('/'));
	}
	return "https://kick.com/popout/" + slug(channel) + "/chat" + (room.empty() ? "" : "#room=" + room);
}

} // namespace

namespace {

std::string lower_ascii(std::string s)
{
	for (auto &c : s)
		c = (char)std::tolower((unsigned char)c);
	return s;
}

/* Glob with '*' only. */
bool glob(const std::string &text, const std::string &pat)
{
	size_t t = 0, p = 0, star = std::string::npos, mark = 0;
	while (t < text.size()) {
		if (p < pat.size() && pat[p] == '*') {
			star = p++;
			mark = t;
		} else if (p < pat.size() && pat[p] == text[t]) {
			p++;
			t++;
		} else if (star != std::string::npos) {
			p = star + 1;
			t = ++mark;
		} else {
			return false;
		}
	}
	while (p < pat.size() && pat[p] == '*')
		p++;
	return p == pat.size();
}

struct UrlParts {
	std::string scheme, host, path; /* path includes the query, not the fragment */
};

bool split_url(const std::string &url, UrlParts &out)
{
	size_t s = url.find("://");
	if (s == std::string::npos)
		return false;
	out.scheme = lower_ascii(url.substr(0, s));
	std::string rest = url.substr(s + 3);
	rest = rest.substr(0, rest.find('#'));
	size_t slash = rest.find('/');
	out.host = lower_ascii(rest.substr(0, slash));
	out.path = slash == std::string::npos ? "/" : rest.substr(slash);
	size_t q = out.host.find('?');
	if (q != std::string::npos) {
		out.path = "/" + out.host.substr(q);
		out.host = out.host.substr(0, q);
	}
	size_t at = out.host.rfind('@');
	if (at != std::string::npos)
		out.host = out.host.substr(at + 1);
	size_t colon = out.host.find(':');
	if (colon != std::string::npos)
		out.host = out.host.substr(0, colon);
	return !out.host.empty();
}

} // namespace

std::vector<SiteRule> parse_site_rules(const std::string &text)
{
	std::vector<SiteRule> rules;
	SiteRule cur;
	auto flush = [&]() {
		if (!cur.matches.empty() && !cur.scripts.empty())
			rules.push_back(cur);
		cur = SiteRule();
	};
	size_t start = 0;
	while (start <= text.size()) {
		size_t end = text.find('\n', start);
		std::string line = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line == "--")
			flush();
		else if (line.size() > 2 && line[1] == ' ') {
			std::string value = line.substr(2);
			if (line[0] == 'm')
				cur.matches.push_back(value);
			else if (line[0] == 'x')
				cur.exclude.push_back(value);
			else if (line[0] == 'j')
				cur.scripts.push_back(value);
		}
		if (end == std::string::npos)
			break;
		start = end + 1;
	}
	flush();
	return rules;
}

bool url_matches_pattern(const std::string &url, const std::string &pattern)
{
	UrlParts u, p;
	if (!split_url(url, u))
		return false;
	size_t s = pattern.find("://");
	if (s == std::string::npos)
		return false;
	p.scheme = lower_ascii(pattern.substr(0, s));
	std::string rest = pattern.substr(s + 3);
	size_t slash = rest.find('/');
	p.host = lower_ascii(rest.substr(0, slash));
	p.path = slash == std::string::npos ? "/*" : rest.substr(slash);
	size_t colon = p.host.find(':');
	if (colon != std::string::npos)
		p.host = p.host.substr(0, colon);

	if (p.scheme == "*") {
		if (u.scheme != "http" && u.scheme != "https")
			return false;
	} else if (p.scheme != u.scheme) {
		return false;
	}

	if (p.host != "*") {
		if (p.host.rfind("*.", 0) == 0) {
			std::string base = p.host.substr(2);
			bool sub = u.host.size() > base.size() &&
				   u.host.compare(u.host.size() - base.size() - 1, base.size() + 1, "." + base) == 0;
			if (u.host != base && !sub)
				return false;
		} else if (p.host != u.host) {
			return false;
		}
	}
	return glob(u.path, p.path);
}

std::vector<std::string> scripts_for_custom_url(const std::string &url, const std::vector<SiteRule> &rules)
{
	UrlParts u;
	if (!split_url(url, u))
		return {"custom.js"};
	auto on = [&](const char *domain) {
		std::string d = domain;
		return u.host == d || (u.host.size() > d.size() &&
				       u.host.compare(u.host.size() - d.size() - 1, d.size() + 1, "." + d) == 0);
	};
	/* Our own readers for platforms that have them. */
	if (on("youtube.com") || on("youtu.be"))
		return find_platform("youtube")->scripts;
	if (on("kick.com"))
		return find_platform("kick")->scripts;

	std::vector<std::string> out;
	for (const auto &rule : rules) {
		bool hit = false;
		for (const auto &m : rule.matches)
			if (url_matches_pattern(url, m)) {
				hit = true;
				break;
			}
		for (const auto &x : rule.exclude)
			if (hit && url_matches_pattern(url, x))
				hit = false;
		if (!hit)
			continue;
		for (const auto &s : rule.scripts)
			if (std::find(out.begin(), out.end(), s) == out.end())
				out.push_back(s);
	}
	if (out.empty())
		out.push_back("custom.js");
	return out;
}

std::string collector_url(const std::string &platform_id, const std::string &raw_input)
{
	std::string in = trim(raw_input);
	if (in.empty())
		return {};

	if (platform_id == "youtube")
		return youtube_url(in);
	if (platform_id == "kick")
		return kick_url(in);
	if (is_url(in))
		return in;

	std::string s = slug(in);
	if (s.empty())
		return {};
	if (platform_id == "tiktok")
		return "https://www.tiktok.com/@" + s + "/live";
	if (platform_id == "instagram")
		return "https://www.instagram.com/" + s + "/live/";
	if (platform_id == "facebook")
		return "https://www.facebook.com/" + s + "/live";
	if (platform_id == "x")
		return "https://x.com/" + s + "/chat";
	if (platform_id == "steam")
		return "https://steamcommunity.com/broadcast/chatonly/" + s;
	if (platform_id == "bilibili")
		return "https://live.bilibili.com/" + s;
	if (platform_id == "gosh")
		return "https://gosh.com/" + s;
	if (platform_id == "starvios")
		return "https://starvios.com/popout/chat/" + s;
	if (platform_id == "velora")
		return "https://velora.tv/" + s;
	return {}; /* custom and bilibili.tv need a full link */
}

} // namespace uc
