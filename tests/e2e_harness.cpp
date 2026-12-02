#include "core/local-server.hpp"
#include "core/chat-hub.hpp"
#include "ui/title-relay.hpp"
#include <iostream>
using namespace uc;
// Reads "<sourceId>\t<title>" lines from stdin, exactly what QCefWidget::titleChanged would deliver.
int main(int argc, char **argv)
{
	LocalServer server;
	ChatHub hub(server);
	server.on_message([&](LocalServer::ClientId id, const std::string &t) { hub.handle_viewer_message(id, t); });
	hub.on_command(
		[](const std::string &c, const std::string &s) { std::cout << "CMD " << c << " " << s << std::endl; });
	hub.set_sources({{"steam1", "steam", "Steam Teste"},
			 {"gosh1", "gosh", "Gosh Teste"},
			 {"tw1", "twitch", "gaules", "connected", true, 0, -1, "gaules"},
			 {"yt1", "youtube", "Canal YT", "waiting"},
			 {"cu1", "custom", "Meu site"},
			 {"ki1", "kick", "canalkick"}});
	std::map<std::string, std::unique_ptr<TitleRelay>> relays;
	auto sink = [&](const std::string &sid, const std::string &json) {
		hub.ingest_collector(sid, json);
		std::cout << "INGEST " << sid << " " << json.size() << std::endl;
	};
	if (!server.start(18766, argv[1]))
		return 2;
	std::cout << "READY" << std::endl;
	std::string ln;
	while (std::getline(std::cin, ln)) {
		if (ln == "quit")
			break;
		if (ln.rfind("twitch ", 0) == 0) {
			hub.publish_chat("tw1", ln.substr(7));
			continue;
		}
		size_t tab = ln.find('\t');
		if (tab == std::string::npos)
			continue;
		std::string sid = ln.substr(0, tab);
		auto &r = relays[sid];
		if (!r)
			r = std::make_unique<TitleRelay>(sid, sink);
		if (!r->feed(ln.substr(tab + 1)))
			std::cout << "IGNORED " << ln.substr(tab + 1).substr(0, 30) << std::endl;
	}
	server.stop();
}
