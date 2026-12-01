#include "ui/title-relay.hpp"
#include "core/sha1.hpp"

#include <cstdlib>

namespace uc {

namespace {
constexpr int kMaxParts = 256;
constexpr size_t kMaxPending = 32;
} // namespace

TitleRelay::TitleRelay(std::string source_id, Sink sink, QObject *parent)
	: QObject(parent),
	  source_id_(std::move(source_id)),
	  sink_(std::move(sink))
{
}

void TitleRelay::onTitle(const QString &title)
{
	feed(title.toStdString());
}

bool TitleRelay::feed(const std::string &title)
{
	if (title.rfind("OCU1|", 0) != 0)
		return false;

	/* OCU1|seq|part|total|data */
	size_t p1 = title.find('|', 5);
	size_t p2 = p1 == std::string::npos ? p1 : title.find('|', p1 + 1);
	size_t p3 = p2 == std::string::npos ? p2 : title.find('|', p2 + 1);
	if (p3 == std::string::npos)
		return true;

	long long seq = strtoll(title.substr(5, p1 - 5).c_str(), nullptr, 10);
	int part = atoi(title.substr(p1 + 1, p2 - p1 - 1).c_str());
	int total = atoi(title.substr(p2 + 1, p3 - p2 - 1).c_str());
	if (total < 1 || total > kMaxParts || part < 0 || part >= total)
		return true;

	Pending &pd = pending_[seq];
	if (pd.total == 0) {
		pd.total = total;
		pd.parts.resize((size_t)total);
	}
	if (pd.total != total || !pd.parts[(size_t)part].empty())
		return true;
	pd.parts[(size_t)part] = title.substr(p3 + 1);
	pd.received++;

	if (pd.received == pd.total) {
		std::string b64;
		for (auto &s : pd.parts)
			b64 += s;
		pending_.erase(seq);
		std::string json;
		if (base64_decode(b64, json) && sink_)
			sink_(source_id_, json);
	}

	/* Drop incomplete messages that will never finish (page reloaded mid-send). */
	while (pending_.size() > kMaxPending)
		pending_.erase(pending_.begin());
	return true;
}

} // namespace uc
