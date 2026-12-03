#pragma once

#include "core/chat-hub.hpp"
#include "core/local-server.hpp"
#include "core/twitch-irc.hpp"
#include "platforms.hpp"
#include "settings.hpp"

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <map>
#include <memory>
#include <string>
#include <vector>

class QCefWidget;
class QLabel;
class QWidget;
struct QCef;
struct QCefCookieManager;

namespace uc {

class ConnectionsDock;

class Controller : public QObject {
	Q_OBJECT

public:
	static Controller &instance();

	void startCore();   /* obs_module_load: local server + native connectors, before scenes load */
	void createDocks(); /* obs_module_load: so OBS can restore their layout */
	void start();       /* OBS finished loading: browser panels and collectors */
	void shutdown();    /* OBS exiting */

	/* Port the local server really listens on (the configured one, or the next free one). */
	int port() const { return activePort_ ? activePort_ : settings_.port; }
	void openSettings();

private:
	Controller();
	void applyCore(const PluginSettings &next, bool initial);
	void applyUi();
	void handleCommand(const std::string &cmd, const std::string &source_id);
	void ensureCollectorsStarted();
	void showConnections(const std::string &source_id);
	std::string readDataFile(const std::string &relative);
	std::string buildCollectorScript(const SourceConfig &c, const std::string &url);
	const std::vector<SiteRule> &siteRules();
	/* A dock that only shows one page of the local server (chat, activity). */
	struct WebDock {
		const char *id;
		const char *title_key;
		const char *page;
		QPointer<QWidget> holder;
		QCefWidget *view = nullptr;
		QLabel *message = nullptr;
		std::string url;
	};
	void createWebDock(WebDock &d);
	void loadWebDock(WebDock &d);
	void closeWebDock(WebDock &d);
	void loadChatView();

	PluginSettings settings_;
	int activePort_ = 0;
	LocalServer server_;
	ChatHub hub_{server_};
	std::vector<std::unique_ptr<TwitchIrc>> twitch_;
	std::map<std::string, std::string> file_cache_;
	std::vector<SourceConfig> collectorSources_;
	std::vector<SiteRule> siteRules_;
	bool siteRulesLoaded_ = false;
	bool coreStarted_ = false;

	QCef *cef_ = nullptr;
	QCefCookieManager *cookies_ = nullptr;
	/* The main dock is a control panel; the chat itself has its own dock. */
	WebDock chatDock_{"unified_chat_dock", "Dock.ChatTitle", "panel.html"};
	WebDock messagesDock_{"unified_chat_messages", "Dock.MessagesTitle", "dock.html"};
	WebDock activityDock_{"unified_chat_activity", "Dock.ActivityTitle", "activity.html"};
	QPointer<QWidget> connectionsHolder_;
	QPointer<ConnectionsDock> connections_;
	QTimer staleTimer_;
	bool started_ = false;
	bool docksAdded_ = false;
};

} // namespace uc
