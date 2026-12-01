#pragma once

#include <string>
#include <vector>

namespace uc {

struct SourceConfig {
	std::string id;
	std::string platform;
	std::string target; /* channel, handle, id or URL */
	std::string label;  /* optional display name */
	bool enabled = true;
	/* "Personalizado" only: CSS selectors evaluated inside the chat page. */
	std::string custom_row;
	std::string custom_name;
	std::string custom_text;
	std::string custom_avatar;
};

struct PluginSettings {
	int port = 8765;
	int history = 150;
	std::vector<SourceConfig> sources;
};

PluginSettings load_settings();
void save_settings(const PluginSettings &s);
std::string new_source_id();

} // namespace uc
