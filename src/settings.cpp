#include "settings.hpp"

#include <obs-module.h>
#include <util/platform.h>

#include <chrono>
#include <random>

namespace uc {

namespace {
const char *kFile = "settings.json";
}

std::string new_source_id()
{
	static std::mt19937_64 rng((uint64_t)std::chrono::steady_clock::now().time_since_epoch().count());
	static const char *hex = "0123456789abcdef";
	std::string id = "s";
	uint64_t v = rng();
	for (int i = 0; i < 10; i++, v >>= 4)
		id.push_back(hex[v & 0xF]);
	return id;
}

PluginSettings load_settings()
{
	PluginSettings s;
	char *path = obs_module_config_path(kFile);
	obs_data_t *data = path ? obs_data_create_from_json_file_safe(path, "bak") : nullptr;
	bfree(path);
	if (!data)
		return s;

	obs_data_set_default_int(data, "port", 8765);
	obs_data_set_default_int(data, "history", 150);
	s.port = (int)obs_data_get_int(data, "port");
	s.history = (int)obs_data_get_int(data, "history");
	s.font_bubble = (int)obs_data_get_int(data, "font_bubble");
	s.font_clean = (int)obs_data_get_int(data, "font_clean");
	s.font_compact = (int)obs_data_get_int(data, "font_compact");
	if (s.port < 1024 || s.port > 65535)
		s.port = 8765;

	obs_data_array_t *arr = obs_data_get_array(data, "sources");
	size_t n = arr ? obs_data_array_count(arr) : 0;
	for (size_t i = 0; i < n; i++) {
		obs_data_t *item = obs_data_array_item(arr, i);
		obs_data_set_default_bool(item, "enabled", true);
		SourceConfig c;
		c.id = obs_data_get_string(item, "id");
		c.platform = obs_data_get_string(item, "platform");
		c.target = obs_data_get_string(item, "target");
		c.label = obs_data_get_string(item, "label");
		c.enabled = obs_data_get_bool(item, "enabled");
		c.custom_row = obs_data_get_string(item, "custom_row");
		c.custom_name = obs_data_get_string(item, "custom_name");
		c.custom_text = obs_data_get_string(item, "custom_text");
		c.custom_avatar = obs_data_get_string(item, "custom_avatar");
		if (c.id.empty())
			c.id = new_source_id();
		if (!c.platform.empty())
			s.sources.push_back(c);
		obs_data_release(item);
	}
	obs_data_array_release(arr);
	obs_data_release(data);
	return s;
}

void save_settings(const PluginSettings &s)
{
	char *dir = obs_module_config_path("");
	if (dir) {
		os_mkdirs(dir);
		bfree(dir);
	}

	obs_data_t *data = obs_data_create();
	obs_data_set_int(data, "port", s.port);
	obs_data_set_int(data, "history", s.history);
	obs_data_set_int(data, "font_bubble", s.font_bubble);
	obs_data_set_int(data, "font_clean", s.font_clean);
	obs_data_set_int(data, "font_compact", s.font_compact);
	obs_data_array_t *arr = obs_data_array_create();
	for (const auto &c : s.sources) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, "id", c.id.c_str());
		obs_data_set_string(item, "platform", c.platform.c_str());
		obs_data_set_string(item, "target", c.target.c_str());
		obs_data_set_string(item, "label", c.label.c_str());
		obs_data_set_bool(item, "enabled", c.enabled);
		obs_data_set_string(item, "custom_row", c.custom_row.c_str());
		obs_data_set_string(item, "custom_name", c.custom_name.c_str());
		obs_data_set_string(item, "custom_text", c.custom_text.c_str());
		obs_data_set_string(item, "custom_avatar", c.custom_avatar.c_str());
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	obs_data_set_array(data, "sources", arr);
	obs_data_array_release(arr);

	char *path = obs_module_config_path(kFile);
	if (path)
		obs_data_save_json_safe(data, path, "tmp", "bak");
	bfree(path);
	obs_data_release(data);
}

} // namespace uc
