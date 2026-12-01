#pragma once

#include <string>
#include <vector>

namespace uc {

struct PlatformInfo {
	std::string id;
	std::string name;
	bool native = false;              /* connected directly from C++, no browser */
	bool needs_login = false;         /* user must sign in inside the Connections dock */
	std::string hint;                 /* what to type in the channel field */
	std::vector<std::string> scripts; /* files under data/scrapers, injected in order */
};

const std::vector<PlatformInfo> &platforms();
const PlatformInfo *find_platform(const std::string &id);

/* Page the collector opens for this platform + user input (channel, @handle, id or full URL). */
std::string collector_url(const std::string &platform_id, const std::string &input);

} // namespace uc
