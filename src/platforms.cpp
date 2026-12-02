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
