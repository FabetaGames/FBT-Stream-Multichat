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
	/* Overlay font sizes set from the panel; 0 = use each overlay's own size. */
	int font_bubble = 0;
	int font_clean = 0;
	int font_compact = 0;
	std::vector<SourceConfig> sources;
};

PluginSettings load_settings();
void save_settings(const PluginSettings &s);
std::string new_source_id();

} // namespace uc
