#include "platforms.hpp"
#include <cstdio>
#include <string>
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
	return fails;
}
