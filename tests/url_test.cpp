#include "platforms.hpp"
#include <algorithm>
#include <cstdio>
#include <string>
#include <fstream>
#include <sstream>
int fails = 0;
void t(const char *p, const char *in, const char *want)
{
	std::string got = uc::collector_url(p, in);
	bool ok = got == want;
	if (!ok)
		fails++;
	printf("%s %-10s %-55s -> %s\n", ok ? "ok  " : "FAIL", p, in, got.c_str());
	if (!ok)
		printf("      esperado: %s\n", want);
}
int main()
{
	t("youtube", "@Casimiro", "https://www.youtube.com/@Casimiro/live");
	t("youtube", "Casimiro", "https://www.youtube.com/@Casimiro/live");
	t("youtube", "dQw4w9WgXcQ", "https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ");
	t("youtube", "https://www.youtube.com/watch?v=dQw4w9WgXcQ&t=10",
	  "https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ");
	t("youtube", "https://youtu.be/dQw4w9WgXcQ?si=x",
	  "https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ");
	t("youtube", "https://www.youtube.com/live/dQw4w9WgXcQ?feature=share",
	  "https://www.youtube.com/live_chat?is_popout=1&v=dQw4w9WgXcQ");
	t("youtube", "https://www.youtube.com/@Casimiro/live", "https://www.youtube.com/@Casimiro/live");
	t("youtube", "https://www.youtube.com/channel/UCabc123/", "https://www.youtube.com/channel/UCabc123/live");
	t("kick", "gaules", "https://kick.com/popout/gaules/chat");
	t("kick", "https://kick.com/gaules", "https://kick.com/popout/gaules/chat");
	t("kick", "https://kick.com/popout/gaules/chat", "https://kick.com/popout/gaules/chat");
	t("kick", "fabetagames#123456", "https://kick.com/popout/fabetagames/chat#room=123456");
	t("kick", "https://kick.com/fabetagames#99", "https://kick.com/popout/fabetagames/chat#room=99");
	t("tiktok", "@fulano", "https://www.tiktok.com/@fulano/live");
	t("instagram", "fulano", "https://www.instagram.com/fulano/live/");
	t("steam", "76561197960287930", "https://steamcommunity.com/broadcast/chatonly/76561197960287930");
	t("bilibili", "21452505", "https://live.bilibili.com/21452505");
	t("starvios", "canal", "https://starvios.com/popout/chat/canal");
	t("velora", "canal", "https://velora.tv/canal");
	t("gosh", "canal", "https://gosh.com/canal");
	t("x", "fulano", "https://x.com/fulano/chat");
	t("facebook", "https://www.facebook.com/fulano/videos/123", "https://www.facebook.com/fulano/videos/123");
	t("custom", "https://exemplo.com/chat", "https://exemplo.com/chat");
	t("custom", "sem link", "");
	t("tiktok", "<script>", "https://www.tiktok.com/@script/live");
	t("kick", "  ", "");
	// match patterns
	auto mt = [&](const char *url, const char *pat, bool want) {
		bool got = uc::url_matches_pattern(url, pat);
		if (got != want)
			fails++;
		printf("%s match %-45s %-35s %d\n", got == want ? "ok  " : "FAIL", url, pat, (int)got);
	};
	mt("https://rumble.com/chat/popup/123", "https://rumble.com/chat/popup/*", true);
	mt("https://www.twitch.tv/popout/x/chat", "*://*.twitch.tv/*", true);
	mt("https://twitch.tv/x", "*://*.twitch.tv/*", true);
	mt("https://eviltwitch.tv/x", "*://*.twitch.tv/*", false);
	mt("ftp://twitch.tv/x", "*://*.twitch.tv/*", false);
	mt("https://dlive.tv/c/abc?x=1#y", "https://dlive.tv/c/*", true);
	mt("https://dlive.tv/abc", "https://dlive.tv/c/*", false);
	// real rules shipped with the plugin
	std::ifstream f(std::string(DATA_DIR) + "/scrapers/ssn/sites.txt");
	std::stringstream ss;
	ss << f.rdbuf();
	auto rules = uc::parse_site_rules(ss.str());
	printf("%zu regras carregadas\n", rules.size());
	if (rules.size() < 150)
		fails++;
	auto first = [&](const char *url) {
		auto v = uc::scripts_for_custom_url(url, rules);
		return v.empty() ? std::string() : v[0];
	};
	auto has = [&](const char *url, const char *script) {
		auto v = uc::scripts_for_custom_url(url, rules);
		bool ok = std::find(v.begin(), v.end(), script) != v.end();
		if (!ok)
			fails++;
		printf("%s custom %-50s -> %s\n", ok ? "ok  " : "FAIL", url, v.empty() ? "" : v[0].c_str());
	};
	has("https://rumble.com/chat/popup/123", "ssn/rumble.js");
	has("https://dlive.tv/c/canal/canal", "ssn/dlive.js");
	has("https://www.youtube.com/live_chat?v=abc", "youtube-api.js");
	has("https://kick.com/popout/x/chat", "kick-ws.js");
	has("https://www.twitch.tv/popout/canal/chat", "ssn/twitch.js");
	has("https://site-desconhecido.example/chat", "custom.js");
	(void)first;
	return fails;
}
