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

/* One content-script rule from Social Stream Ninja's manifest (data/scrapers/ssn/sites.json). */
struct SiteRule {
	std::vector<std::string> matches;
	std::vector<std::string> exclude;
	std::vector<std::string> scripts;
};

/* Reads data/scrapers/ssn/sites.txt ("m <pattern>", "x <pattern>", "j <script>", "--" between rules). */
std::vector<SiteRule> parse_site_rules(const std::string &text);

// Chrome extension match pattern, e.g. "*://*.example.com/chat/*", against a URL.
bool url_matches_pattern(const std::string &url, const std::string &pattern);

/*
 * Readers for a pasted chat link ("Personalizado"): a platform from the menu
 * when the link is one of theirs, else every matching SSN rule, else the
 * generic reader (custom.js).
 */
std::vector<std::string> scripts_for_custom_url(const std::string &url, const std::vector<SiteRule> &rules);

} // namespace uc
