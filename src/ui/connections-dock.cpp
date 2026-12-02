#include "ui/connections-dock.hpp"
#include "ui/title-relay.hpp"

#include <obs-module.h>
#include <browser-panel.hpp>

#include <QHBoxLayout>
#include <QPushButton>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace uc {

ConnectionsDock::ConnectionsDock(QCef *cef, QCefCookieManager *cookies, PayloadSink sink, QWidget *parent)
	: QWidget(parent),
	  cef_(cef),
	  cookies_(cookies),
	  sink_(std::move(sink))
{
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(2);

	/* Toolbar: switch between the summary and the platform pages. */
	auto *bar = new QHBoxLayout();
	bar->setContentsMargins(6, 4, 6, 2);
	modeButton_ = new QToolButton(this);
	connect(modeButton_, &QToolButton::clicked, this, [this]() { showPages(!pagesShown_); });
	bar->addWidget(modeButton_);
	bar->addStretch(1);

	reloadButton_ = new QToolButton(this);
	reloadButton_->setText(QString::fromUtf8(obs_module_text("Connections.Reload")));
	connect(reloadButton_, &QToolButton::clicked, this, [this]() {
		QWidget *page = tabs_->currentWidget();
		for (auto &kv : entries_)
			if (kv.second.page == page && kv.second.view)
				kv.second.view->reloadPage();
	});
	bar->addWidget(reloadButton_);

	auto *settings = new QToolButton(this);
	settings->setText(QString::fromUtf8(obs_module_text("Connections.Settings")));
	connect(settings, &QToolButton::clicked, this, &ConnectionsDock::settingsRequested);
	bar->addWidget(settings);
	layout->addLayout(bar);

	/*
	 * The summary is never hidden: a browser that is hidden right after it is
	 * created can stay black. The platform pages open below it on request.
	 */
	summaryPage_ = new QWidget(this);
	auto *summaryLayout = new QVBoxLayout(summaryPage_);
	summaryLayout->setContentsMargins(0, 0, 0, 0);
	summaryFallback_ = new QLabel(
		QString::fromUtf8(obs_module_text(cef_ ? "Dock.Starting" : "Connections.NoBrowser")), summaryPage_);
	summaryFallback_->setAlignment(Qt::AlignCenter);
	summaryFallback_->setWordWrap(true);
	summaryLayout->addWidget(summaryFallback_, 1);
	layout->addWidget(summaryPage_, 1);

	pagesPage_ = new QWidget(this);
	auto *pagesLayout = new QVBoxLayout(pagesPage_);
	pagesLayout->setContentsMargins(0, 0, 0, 0);
	pagesLayout->setSpacing(2);
	auto *hint = new QLabel(QString::fromUtf8(obs_module_text("Connections.Hint")), pagesPage_);
	hint->setWordWrap(true);
	hint->setStyleSheet("color: palette(mid); padding: 0 6px;");
	pagesLayout->addWidget(hint);
	tabs_ = new QTabWidget(pagesPage_);
	tabs_->setDocumentMode(true);
	tabs_->setUsesScrollButtons(true);
	pagesLayout->addWidget(tabs_, 1);
	empty_ = new QLabel(QString::fromUtf8(obs_module_text(cef_ ? "Connections.Empty" : "Connections.NoBrowser")),
			    pagesPage_);
	empty_->setAlignment(Qt::AlignCenter);
	empty_->setWordWrap(true);
	pagesLayout->addWidget(empty_, 1);
	tabs_->hide();
	layout->addWidget(pagesPage_, 4);

	showPages(false);
}

void ConnectionsDock::setSummaryUrl(const std::string &url)
{
	if (url == summaryUrl_)
		return;
	summaryUrl_ = url;
	if (!cef_)
		return;
	if (!summaryView_) {
		summaryView_ = cef_->create_widget(summaryPage_, url, cookies_);
		summaryPage_->layout()->addWidget(summaryView_);
		summaryFallback_->hide();
		summaryView_->show();
	} else {
		summaryView_->setURL(url);
	}
}

void ConnectionsDock::showPages(bool pages)
{
	pagesShown_ = pages;
	pagesPage_->setVisible(pages);
	/* With the pages open the summary keeps a compact strip at the top. */
	summaryPage_->setMaximumHeight(pages ? 150 : QWIDGETSIZE_MAX);
	modeButton_->setText(
		QString::fromUtf8(obs_module_text(pages ? "Connections.ShowSummary" : "Connections.ShowPages")));
	reloadButton_->setVisible(pages);
}

ConnectionsDock::~ConnectionsDock()
{
	closeAll();
}

void ConnectionsDock::closeAll()
{
	if (summaryView_) {
		summaryView_->closeBrowser();
		summaryView_ = nullptr;
	}
	for (auto &kv : entries_) {
		if (kv.second.view)
			kv.second.view->closeBrowser();
		kv.second.view = nullptr;
		if (kv.second.page)
			delete kv.second.page;
	}
	entries_.clear();
}

QWidget *ConnectionsDock::makePage(Entry &e)
{
	auto *page = new QWidget();
	auto *layout = new QVBoxLayout(page);
	layout->setContentsMargins(0, 0, 0, 0);
	layout->setSpacing(2);

	QString info = QString::fromStdString(e.spec.url);
	if (e.spec.needs_login)
		info = QString::fromUtf8(obs_module_text("Connections.LoginNeeded")) + "  " + info;
	auto *label = new QLabel(info, page);
	label->setTextInteractionFlags(Qt::TextSelectableByMouse);
	label->setStyleSheet("font-size: 11px; color: palette(mid); padding: 2px 6px;");
	label->setWordWrap(true);
	layout->addWidget(label);

	if (!cef_ || e.spec.url.empty()) {
		auto *err = new QLabel(
			QString::fromUtf8(obs_module_text(cef_ ? "Connections.BadInput" : "Connections.NoBrowser")),
			page);
		err->setAlignment(Qt::AlignCenter);
		err->setWordWrap(true);
		layout->addWidget(err, 1);
		return page;
	}

	QCefWidget *view = cef_->create_widget(page, e.spec.url, cookies_);
	view->setStartupScript(e.spec.script);
	view->allowAllPopups(true); /* sign-in flows open popups */
	layout->addWidget(view, 1);
	e.view = view;

	auto *relay = new TitleRelay(e.spec.source.id, sink_, view);
	/* String-based connect: the signal's moc code lives in obs-browser, not in this plugin. */
	QObject::connect(view, SIGNAL(titleChanged(const QString &)), relay, SLOT(onTitle(const QString &)));
	return page;
}

void ConnectionsDock::setCollectors(const std::vector<CollectorSpec> &specs)
{
	std::map<std::string, const CollectorSpec *> wanted;
	for (const auto &s : specs)
		wanted[s.source.id] = &s;

	/* Remove tabs that disappeared or whose page/script changed. */
	for (auto it = entries_.begin(); it != entries_.end();) {
		auto w = wanted.find(it->first);
		bool keep = w != wanted.end() && w->second->url == it->second.spec.url &&
			    w->second->script == it->second.spec.script;
		if (keep) {
			it->second.spec.title = w->second->title;
			++it;
			continue;
		}
		if (it->second.view)
			it->second.view->closeBrowser();
		if (it->second.page)
			delete it->second.page;
		it = entries_.erase(it);
	}

	/* Rebuild tab order to match the settings order. */
	while (tabs_->count() > 0)
		tabs_->removeTab(0);
	for (const auto &s : specs) {
		auto it = entries_.find(s.source.id);
		if (it == entries_.end()) {
			Entry e;
			e.spec = s;
			it = entries_.emplace(s.source.id, std::move(e)).first;
			it->second.page = makePage(it->second);
		}
		tabs_->addTab(it->second.page, QString::fromStdString(s.title));
	}

	bool any = !entries_.empty();
	tabs_->setVisible(any);
	empty_->setVisible(!any);
	if (isVisible())
		primeCollectors();
}

int ConnectionsDock::indexOf(const std::string &source_id) const
{
	auto it = entries_.find(source_id);
	return it == entries_.end() || !it->second.page ? -1 : tabs_->indexOf(it->second.page);
}

void ConnectionsDock::focusSource(const std::string &source_id)
{
	showPages(true);
	int i = indexOf(source_id);
	if (i >= 0)
		tabs_->setCurrentIndex(i);
}

void ConnectionsDock::reloadSource(const std::string &source_id)
{
	auto it = entries_.find(source_id);
	if (it != entries_.end() && it->second.view)
		it->second.view->reloadPage();
}

void ConnectionsDock::pingAll()
{
	for (auto &kv : entries_)
		if (kv.second.view && kv.second.primed)
			kv.second.view->executeJavaScript("window.__OCU_PING && window.__OCU_PING();");
}

bool ConnectionsDock::hasUnprimed() const
{
	for (const auto &kv : entries_)
		if (kv.second.view && !kv.second.primed)
			return true;
	return false;
}

void ConnectionsDock::showEvent(QShowEvent *event)
{
	QWidget::showEvent(event);
	QTimer::singleShot(0, this, [this]() { primeCollectors(); });
}

void ConnectionsDock::primeCollectors(std::function<void()> done)
{
	if (priming_ || !isVisible()) {
		if (done)
			done();
		return;
	}
	std::vector<std::string> ids;
	for (int i = 0; i < tabs_->count(); i++) {
		for (auto &kv : entries_) {
			if (kv.second.page == tabs_->widget(i) && kv.second.view && !kv.second.primed)
				ids.push_back(kv.first);
		}
	}
	if (ids.empty()) {
		if (done)
			done();
		return;
	}
	priming_ = true;
	bool wasPages = pagesShown_;
	showPages(true);
	auto finish = [this, wasPages, done]() {
		if (!wasPages)
			showPages(false);
		if (done)
			done();
	};
	primeNext(ids, tabs_->currentIndex(), finish);
}

void ConnectionsDock::primeNext(std::vector<std::string> ids, int restore, std::function<void()> done)
{
	if (ids.empty() || !isVisible()) {
		priming_ = false;
		if (restore >= 0 && restore < tabs_->count())
			tabs_->setCurrentIndex(restore);
		if (done)
			done();
		return;
	}
	std::string id = ids.back();
	ids.pop_back();
	int i = indexOf(id);
	if (i >= 0) {
		tabs_->setCurrentIndex(i);
		entries_[id].primed = true;
	}
	/* Give obs-browser a moment to create the browser at the tab's real size. */
	QTimer::singleShot(350, this, [this, ids, restore, done]() { primeNext(ids, restore, done); });
}

} // namespace uc
