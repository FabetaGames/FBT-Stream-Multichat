#pragma once

#include <QObject>
#include <QString>

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace uc {

/*
 * Receives collector payloads through the page title.
 *
 * Injected scripts cannot always open a WebSocket to 127.0.0.1 (strict CSP on
 * X, Facebook...). Setting document.title always works and obs-browser
 * forwards every change as QCefWidget::titleChanged, so the bridge script
 * encodes each payload as:  "OCU1|<seq>|<part>|<total>|<base64 chunk>"
 */
class TitleRelay : public QObject {
	Q_OBJECT

public:
	using Sink = std::function<void(const std::string &source_id, const std::string &json)>;

	TitleRelay(std::string source_id, Sink sink, QObject *parent = nullptr);

	/* Exposed for tests. Returns true if the title was a relay frame. */
	bool feed(const std::string &title);

public slots:
	void onTitle(const QString &title);

private:
	struct Pending {
		int total = 0;
		int received = 0;
		std::vector<std::string> parts;
	};
	std::string source_id_;
	Sink sink_;
	std::map<long long, Pending> pending_;
};

} // namespace uc
