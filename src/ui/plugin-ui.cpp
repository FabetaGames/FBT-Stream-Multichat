#include "ui/plugin-ui.hpp"
#include "ui/connections-dock.hpp"
#include "ui/settings-dialog.hpp"
#include "core/json-lite.hpp"
#include "core/log.hpp"
#include "overlay-source.hpp"
#include "platforms.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>
#include <browser-panel.hpp>

#include <QDockWidget>
#include <QLabel>
#include <QMainWindow>
#include <QVBoxLayout>

#include <algorithm>
#include <fstream>
#include <sstream>

namespace uc {

namespace {
constexpr const char *kConnectionsDockId = "unified_chat_connections";

QString T(const char *key)
{
	return QString::fromUtf8(obs_module_text(key));
}

QDockWidget *dockOf(QWidget *w)
{
	for (QWidget *p = w ? w->parentWidget() : nullptr; p; p = p->parentWidget())
		if (auto *d = qobject_cast<QDockWidget *>(p))
			return d;
	return nullptr;
}
} // namespace

int current_port()
{
	return Controller::instance().port();
}

std::string overlay_url(const std::string &query)
{
	return "http://127.0.0.1:" + std::to_string(current_port()) + "/overlay.html" +
	       (query.empty() ? "" : "?" + query);
}

Controller &Controller::instance()
{
	static Controller *c = new Controller(); /* lives until process exit; Qt parts are torn down in shutdown() */
	return *c;
}

Controller::Controller()
{
	settings_ = load_settings();

	server_.on_message(
		[this](LocalServer::ClientId id, const std::string &text) { hub_.handle_viewer_message(id, text); });
	hub_.on_command([this](const std::string &cmd, const std::string &source_id) {
		/* Called on the server thread: hop to the Qt thread. */
		QMetaObject::invokeMethod(
			this, [this, cmd, source_id]() { handleCommand(cmd, source_id); }, Qt::QueuedConnection);
	});

	staleTimer_.setInterval(15000);
	connect(&staleTimer_, &QTimer::timeout, this, [this]() { hub_.expire_stale(ChatHub::now_ms(), 150000); });
}

void Controller::createDocks()
{
	if (docksAdded_)
		return;
	docksAdded_ = true;

	createWebDock(chatDock_);
	createWebDock(messagesDock_);
	createWebDock(activityDock_);

	/* The connections dock gets its content once obs-browser is ready (start()). */
	auto *holder = new QWidget();
	holder->setObjectName("UnifiedChatConnectionsHolder");
	auto *holderLayout = new QVBoxLayout(holder);
	holderLayout->setContentsMargins(0, 0, 0, 0);
	obs_frontend_add_dock_by_id(kConnectionsDockId, obs_module_text("Dock.ConnectionsTitle"), holder);
	connectionsHolder_ = holder;
}

void Controller::startCore()
{
	if (coreStarted_)
		return;
	coreStarted_ = true;
	applyCore(settings_, true);
}

void Controller::start()
{
	if (started_)
		return;
	started_ = true;

	cef_ = obs_browser_init_panel();
	if (cef_) {
		cef_->init_browser();
		cef_->wait_for_browser_init();
		cookies_ = cef_->create_cookie_manager("unified_chat", true);
	} else {
		uc::log(LogLevel::Warning, "obs-browser panels unavailable (Wayland or browser disabled)");
	}

	if (QWidget *holder = connectionsHolder_) {
		connections_ = new ConnectionsDock(
			cef_, cookies_,
			[this](const std::string &source_id, const std::string &json) {
				hub_.ingest_collector(source_id, json);
			},
			holder);
		holder->layout()->addWidget(connections_);
		connect(connections_, &ConnectionsDock::settingsRequested, this, &Controller::openSettings);
	}

	if (!coreStarted_)
		startCore();
	applyUi();
	staleTimer_.start();

	/* First run: make the chat dock visible so people find it. */
	char *flag = obs_module_config_path("first_run_done");
	if (flag && !os_file_exists(flag)) {
		if (QDockWidget *d = dockOf(chatDock_.holder)) {
			d->setVisible(true);
			d->raise();
		}
		std::ofstream(flag) << "1";
	}
	bfree(flag);
}

void Controller::shutdown()
{
	if (!started_ && !coreStarted_)
		return;
	started_ = false;
	staleTimer_.stop();

	for (auto &t : twitch_)
		t->stop();
	twitch_.clear();
	server_.stop();
	coreStarted_ = false;

	/* Browsers must be closed before obs-browser shuts CEF down. */
	if (connections_)
		connections_->closeAll();
	closeWebDock(chatDock_);
	closeWebDock(messagesDock_);
	closeWebDock(activityDock_);
	obs_frontend_remove_dock(kConnectionsDockId);
	delete cookies_;
	cookies_ = nullptr;
	delete cef_;
	cef_ = nullptr;
}

std::string Controller::readDataFile(const std::string &relative)
{
	auto it = file_cache_.find(relative);
	if (it != file_cache_.end())
		return it->second;
	std::string content;
	char *path = obs_module_file(relative.c_str());
	if (path) {
		std::ifstream f(path, std::ios::binary);
		std::ostringstream ss;
		ss << f.rdbuf();
		content = ss.str();
	} else {
		uc::log(LogLevel::Warning, "missing data file: %s", relative.c_str());
	}
	bfree(path);
	file_cache_[relative] = content;
	return content;
}

const std::vector<SiteRule> &Controller::siteRules()
{
	if (siteRulesLoaded_)
		return siteRules_;
	siteRulesLoaded_ = true;
	siteRules_ = parse_site_rules(readDataFile("scrapers/ssn/sites.txt"));
	uc::log(LogLevel::Info, "loaded %zu site rules", siteRules_.size());
	return siteRules_;
}

std::string Controller::buildCollectorScript(const SourceConfig &c, const std::string &url)
{
	const PlatformInfo *p = find_platform(c.platform);
	if (!p)
		return {};

	std::string cfg = "{\"sourceId\":" + json::quote(c.id) + ",\"platform\":" + json::quote(c.platform) +
			  ",\"url\":" + json::quote(url) + ",\"custom\":{\"row\":" + json::quote(c.custom_row) +
			  ",\"name\":" + json::quote(c.custom_name) + ",\"text\":" + json::quote(c.custom_text) +
			  ",\"avatar\":" + json::quote(c.custom_avatar) + "}}";

	std::string script = "window.__OCU_CFG=" + cfg + ";\n";
	script += readDataFile("scrapers/bridge.js");
	/* A pasted link ("Personalizado") picks its reader from the link itself. */
	std::vector<std::string> scripts = c.platform == "custom" ? scripts_for_custom_url(url, siteRules())
								  : p->scripts;
	for (const auto &entry : scripts) {
		/* "lazy:" scripts are only registered; a reader starts them as a fallback. */
		bool lazy = entry.rfind("lazy:", 0) == 0;
		std::string file = lazy ? entry.substr(5) : entry;
		std::string body = readDataFile("scrapers/" + file);
		if (body.empty())
			continue;
		if (lazy) {
			script += "\n;(window.__OCU_LAZY=window.__OCU_LAZY||[]).push(function(){try{\n" + body +
				  "\n}catch(e){console.error('[unified-chat] " + file + "',e)}});\n";
			continue;
		}
		/* Each reader is isolated so one failing file does not stop the next. */
		script += "\n;try{\n" + body + "\n}catch(e){console.error('[unified-chat] " + file + "',e)}\n";
	}
	return script;
}

void Controller::createWebDock(WebDock &d)
{
	auto *w = new QWidget();
	auto *layout = new QVBoxLayout(w);
	layout->setContentsMargins(0, 0, 0, 0);
	d.message = new QLabel(T("Dock.Starting"), w);
	d.message->setAlignment(Qt::AlignCenter);
	d.message->setWordWrap(true);
	layout->addWidget(d.message, 1);
	d.holder = w;
	obs_frontend_add_dock_by_id(d.id, obs_module_text(d.title_key), w);
}

void Controller::loadWebDock(WebDock &d)
{
	if (!d.holder)
		return;
	std::string url = "http://127.0.0.1:" + std::to_string(port()) + "/" + d.page;
	if (!server_.running()) {
		d.message->setText(T("Dock.ServerFailed").arg(port()));
		d.message->show();
		if (d.view)
			d.view->hide();
		return;
	}
	if (!cef_) {
		d.message->setText(T("Dock.NoBrowser").arg(QString::fromStdString(url)));
		d.message->setTextInteractionFlags(Qt::TextSelectableByMouse);
		d.message->show();
		return;
	}
	d.message->hide();
	if (!d.view) {
		d.view = cef_->create_widget(d.holder, url, cookies_);
		d.holder->layout()->addWidget(d.view);
	} else if (url != d.url) {
		d.view->setURL(url);
	}
	d.view->show();
	d.url = url;
}

void Controller::closeWebDock(WebDock &d)
{
	if (d.view) {
		d.view->closeBrowser();
		d.view = nullptr;
	}
	obs_frontend_remove_dock(d.id);
}

void Controller::loadChatView()
{
	loadWebDock(chatDock_);
	loadWebDock(messagesDock_);
	loadWebDock(activityDock_);
}

void Controller::applyCore(const PluginSettings &next, bool initial)
{
	bool restartServer = initial || next.port != settings_.port || !server_.running();
	settings_ = next;
	if (!initial)
		save_settings(settings_);

	hub_.set_history_size((size_t)std::max(0, settings_.history));
	hub_.set_overlay_fonts(settings_.font_bubble, settings_.font_clean, settings_.font_compact);

	if (restartServer) {
		server_.stop();
		char *web = obs_module_file("web");
		std::string root = web ? web : "";
		bfree(web);
		/* If the port is taken (another OBS open, another app), use the next free one
		 * instead of failing: every page and overlay URL is built from port(). */
		activePort_ = 0;
		for (int candidate = settings_.port; candidate < settings_.port + 20 && candidate <= 65535;
		     ++candidate) {
			if (server_.start((uint16_t)candidate, root)) {
				activePort_ = candidate;
				break;
			}
		}
		if (!activePort_)
			uc::log(LogLevel::Error, "could not start the local server on ports %d-%d", settings_.port,
				settings_.port + 19);
		else if (activePort_ != settings_.port)
			uc::log(LogLevel::Warning, "port %d is in use, local server is on port %d instead",
				settings_.port, activePort_);
		if (!initial)
			refresh_overlay_sources();
	}

	for (auto &t : twitch_)
		t->stop();
	twitch_.clear();

	std::vector<ChatHub::SourceInfo> infos;
	collectorSources_.clear();
	for (const auto &c : settings_.sources) {
		if (!c.enabled)
			continue;
		const PlatformInfo *p = find_platform(c.platform);
		if (!p)
			continue;

		ChatHub::SourceInfo info;
		info.id = c.id;
		info.platform = c.platform;
		info.label = !c.label.empty() ? c.label : (!c.target.empty() ? c.target : p->name);
		info.native = p->native;
		if (c.platform == "twitch")
			info.login = TwitchIrc::normalize_channel(c.target);
		infos.push_back(info);

		if (p->native) {
			if (c.platform == "twitch")
				twitch_.push_back(std::make_unique<TwitchIrc>(hub_, c.id, c.target));
		} else {
			collectorSources_.push_back(c);
		}
	}
	hub_.set_sources(infos);
	for (auto &t : twitch_)
		t->start();
}

void Controller::applyUi()
{
	loadChatView();
	if (!connections_)
		return;

	std::vector<CollectorSpec> collectors;
	for (const auto &c : collectorSources_) {
		const PlatformInfo *p = find_platform(c.platform);
		if (!p)
			continue;
		std::string label = !c.label.empty() ? c.label : (!c.target.empty() ? c.target : p->name);
		CollectorSpec spec;
		spec.source = c;
		spec.url = collector_url(c.platform, c.target);
		spec.script = spec.url.empty() ? std::string() : buildCollectorScript(c, spec.url);
		spec.title = p->name + (label != p->name ? ": " + label : "");
		spec.needs_login = p->needs_login;
		collectors.push_back(spec);
		if (spec.url.empty())
			hub_.set_source_state(c.id, "error");
	}
	connections_->setSummaryUrl("http://127.0.0.1:" + std::to_string(port()) + "/status.html");
	connections_->setCollectors(collectors);
	ensureCollectorsStarted();
}

void Controller::ensureCollectorsStarted()
{
	if (!connections_ || !connections_->hasUnprimed())
		return;
	QDockWidget *dock = dockOf(connections_);
	if (!dock)
		return;
	bool wasVisible = dock->isVisible();
	if (!wasVisible)
		dock->setVisible(true);
	QPointer<QDockWidget> guard(dock);
	connections_->primeCollectors([guard, wasVisible]() {
		if (guard && !wasVisible)
			guard->setVisible(false);
	});
}

void Controller::showConnections(const std::string &source_id)
{
	if (!connections_)
		return;
	if (QDockWidget *dock = dockOf(connections_)) {
		dock->setVisible(true);
		dock->raise();
	}
	if (!source_id.empty())
		connections_->focusSource(source_id);
}

void Controller::handleCommand(const std::string &cmd, const std::string &source_id)
{
	if (cmd == "openConnections")
		showConnections(source_id);
	else if (cmd == "openPages") {
		showConnections(std::string());
		if (connections_)
			connections_->showPages(true);
	} else if (cmd == "settings")
		openSettings();
	else if (cmd == "overlayFont") {
		/* Remember the sizes chosen in the panel. */
		hub_.overlay_fonts(settings_.font_bubble, settings_.font_clean, settings_.font_compact);
		save_settings(settings_);
	} else if (cmd == "reload" && connections_)
		connections_->reloadSource(source_id);
}

void Controller::openSettings()
{
	auto *main = static_cast<QWidget *>(obs_frontend_get_main_window());
	SettingsDialog dlg(settings_, main);
	if (dlg.exec() == QDialog::Accepted) {
		applyCore(dlg.result(), false);
		if (started_)
			applyUi();
	}
}

} // namespace uc
