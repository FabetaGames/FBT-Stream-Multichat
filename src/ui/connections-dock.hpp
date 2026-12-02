#pragma once

#include "settings.hpp"

#include <QLabel>
#include <QToolButton>
#include <QPointer>
#include <QTabWidget>
#include <QWidget>

#include <functional>
#include <map>
#include <string>
#include <vector>

class QCefWidget;
struct QCef;
struct QCefCookieManager;

namespace uc {

class TitleRelay;

/* One browser-based collector: which page to open and what to inject into it. */
struct CollectorSpec {
	SourceConfig source;
	std::string url;
	std::string script;
	std::string title; /* tab text */
	bool needs_login = false;
};

/*
 * "Chat connections" dock: one tab per browser-based source. Each tab is an
 * obs-browser panel that loads the platform's chat page, so logging in works
 * like in any OBS browser dock and the session is kept between restarts.
 */
class ConnectionsDock : public QWidget {
	Q_OBJECT

public:
	using PayloadSink = std::function<void(const std::string &source_id, const std::string &json)>;

	ConnectionsDock(QCef *cef, QCefCookieManager *cookies, PayloadSink sink, QWidget *parent = nullptr);

	/* Summary page (platform icon + viewers) served by the local server. */
	void setSummaryUrl(const std::string &url);
	/* false = summary, true = the platform pages (for signing in). */
	void showPages(bool pages);
	~ConnectionsDock() override;

	/* Adds, removes or reloads tabs so they match the list. Unchanged tabs keep running. */
	void setCollectors(const std::vector<CollectorSpec> &specs);
	void focusSource(const std::string &source_id);
	void reloadSource(const std::string &source_id);
	void closeAll();
	/* Asks every page to report that it is alive (page timers are throttled while hidden). */
	void pingAll();

	/* Shows each tab once so every browser gets created (obs-browser creates lazily on show). */
	void primeCollectors(std::function<void()> done = nullptr);
	bool hasUnprimed() const;

signals:
	void settingsRequested();

protected:
	void showEvent(QShowEvent *event) override;

private:
	struct Entry {
		CollectorSpec spec;
		QPointer<QWidget> page;
		QCefWidget *view = nullptr;
		bool primed = false;
	};

	QWidget *makePage(Entry &e);
	int indexOf(const std::string &source_id) const;
	void primeNext(std::vector<std::string> ids, int restore, std::function<void()> done);

	QCef *cef_;
	QCefCookieManager *cookies_;
	PayloadSink sink_;
	QWidget *summaryPage_;
	QWidget *pagesPage_;
	bool pagesShown_ = false;
	QCefWidget *summaryView_ = nullptr;
	QLabel *summaryFallback_ = nullptr;
	std::string summaryUrl_;
	QToolButton *modeButton_;
	QToolButton *reloadButton_;
	QTabWidget *tabs_;
	QLabel *empty_;
	std::map<std::string, Entry> entries_;
	bool priming_ = false;
};

} // namespace uc
