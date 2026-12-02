#include "core/local-server.hpp"
#include "core/chat-hub.hpp"
#include "core/twitch-irc.hpp"
#include "core/json-lite.hpp"
#include "core/sha1.hpp"
#include <cassert>
#include <cstdio>
#include <iostream>
#include <thread>
#include <chrono>
using namespace uc;
int main(int argc, char **argv)
{
	// json-lite
	std::string j = R"({"t":"chat","m":{"chatname":"a\"b","x":[1,{"y":"}"}]},"z":true})";
	assert(json::is_object(j));
	assert(json::get_string(j, "t") == "chat");
	assert(json::get_raw(j, "m") == R"({"chatname":"a\"b","x":[1,{"y":"}"}]})");
	assert(json::get_raw(j, "z") == "true");
	assert(!json::is_object("{\"a\":1} x"));
	assert(!json::is_object("{\"a\":}"));
	assert(json::get_string(R"({"s":"é😀"})", "s") == "\xC3\xA9\xF0\x9F\x98\x80");
	// sha1 / ws accept known vector (RFC 6455)
	auto d = sha1(std::string("dGhlIHNhbXBsZSBub25jZQ==") + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
	assert(base64_encode(d.data(), d.size()) == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=");
	std::string dec;
	assert(base64_decode(base64_encode((const uint8_t *)"ol\xC3\xA1!", 5), dec) && dec == "ol\xC3\xA1!");
	// twitch parse
	std::string line =
		"@badge-info=;badges=broadcaster/1,premium/1;color=#FF4500;display-name=Fulano;emotes=25:5-9,16-20;id=abc-1;user-id=42 :fulano!fulano@fulano.tmi.twitch.tv PRIVMSG #canal :olá! Kappa <b>x Kappa é";
	std::string m = TwitchIrc::line_to_message(line);
	std::cout << m << "\n";
	assert(json::is_object(m));
	assert(json::get_string(m, "chatname") == "Fulano");
	std::string html = json::get_string(m, "chatmessage");
	assert(html.find("emoticons/v2/25/") != std::string::npos);
	assert(html.find("&lt;b&gt;") != std::string::npos);
	std::cout << html << std::endl;
	assert(html.size() >= 2 && html.compare(html.size() - 2, 2, "é") == 0);
	std::string sub =
		"@display-name=Ana;msg-id=resub;system-msg=Ana\\ssubscribed\\sfor\\s3\\smonths!;badges=subscriber/3 :tmi.twitch.tv USERNOTICE #canal :valeu";
	std::string ms = TwitchIrc::line_to_message(sub);
	std::cout << ms << "\n";
	assert(json::get_string(ms, "event") == "resub");
	assert(json::get_string(ms, "chatmessage").find("Ana subscribed for 3 months!") == 0);
	assert(TwitchIrc::normalize_channel("https://www.twitch.tv/popout/Gaules/chat?x") == "gaules");
	assert(TwitchIrc::normalize_channel("#Alanzoka") == "alanzoka");
	{
		LocalServer srv;
		ChatHub hub(srv);
		hub.set_sources({{"a", "kick", "K"}, {"t", "twitch", "T", "waiting", true, 0, -1, "gaules"}});
		hub.ingest_collector("a", R"({"t":"viewers","n":1234,"live":true})");
		hub.handle_viewer_message(1, R"({"t":"viewers","sourceId":"a","n":5})"); // not native: ignored
		hub.handle_viewer_message(1, R"({"t":"viewers","sourceId":"t","n":777})");
		hub.handle_viewer_message(1, R"({"t":"viewers","sourceId":"t","n":"x"})");
	}
	std::cout << "unit tests ok\n";
	if (argc < 2)
		return 0;
	// server mode for node integration test
	LocalServer server;
	ChatHub hub(server);
	server.on_message([&](LocalServer::ClientId id, const std::string &t) { hub.handle_viewer_message(id, t); });
	hub.on_command(
		[](const std::string &c, const std::string &s) { std::cout << "CMD " << c << " " << s << std::endl; });
	hub.set_sources({{"s1", "youtube", "Meu YT"}, {"s2", "twitch", "Twitch", {}, true}});
	if (!server.start(18765, argv[1]))
		return 2;
	std::cout << "READY" << std::endl;
	std::string ln;
	while (std::getline(std::cin, ln)) {
		if (ln == "quit")
			break;
		if (ln.rfind("collector ", 0) == 0)
			hub.ingest_collector("s1", ln.substr(10));
		if (ln == "twitch")
			hub.publish_chat("s2", m);
		if (ln == "expire")
			hub.expire_stale(ChatHub::now_ms() + 999999, 1000);
	}
	server.stop();
	return 0;
}
