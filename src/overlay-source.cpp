#include "overlay-source.hpp"

#include <obs-module.h>

#include <cstring>
#include <string>

namespace uc {

namespace {

constexpr const char *kId = "unified_chat_overlay";

struct OverlaySource {
	obs_source_t *self = nullptr;
	obs_source_t *browser = nullptr;
	uint32_t width = 500;
	uint32_t height = 800;
};

std::string build_query(obs_data_t *s)
{
	std::string q = "style=" + std::string(obs_data_get_string(s, "style"));
	q += "&font=" + std::to_string(obs_data_get_int(s, "font_size"));
	q += "&max=" + std::to_string(obs_data_get_int(s, "max_messages"));
	q += "&fade=" + std::to_string(obs_data_get_int(s, "fade_seconds"));
	q += "&avatars=" + std::string(obs_data_get_bool(s, "avatars") ? "1" : "0");
	q += "&icons=" + std::string(obs_data_get_bool(s, "icons") ? "1" : "0");
	q += "&badges=" + std::string(obs_data_get_bool(s, "badges") ? "1" : "0");
	q += "&events=" + std::string(obs_data_get_bool(s, "events") ? "1" : "0");
	q += "&align=" + std::string(obs_data_get_string(s, "align"));
	q += "&anim=" + std::string(obs_data_get_bool(s, "animate") ? "1" : "0");
	q += "&only=" + std::string(obs_data_get_string(s, "content"));
	return q;
}

void apply(OverlaySource *ctx, obs_data_t *settings)
{
	ctx->width = (uint32_t)obs_data_get_int(settings, "width");
	ctx->height = (uint32_t)obs_data_get_int(settings, "height");

	obs_data_t *bs = obs_data_create();
	obs_data_set_bool(bs, "is_local_file", false);
	obs_data_set_string(bs, "url", overlay_url(build_query(settings)).c_str());
	obs_data_set_int(bs, "width", ctx->width);
	obs_data_set_int(bs, "height", ctx->height);
	obs_data_set_int(bs, "fps", 30);
	obs_data_set_bool(bs, "fps_custom", false);
	obs_data_set_bool(bs, "shutdown", false);
	obs_data_set_bool(bs, "restart_when_active", false);
	obs_data_set_bool(bs, "reroute_audio", false);
	obs_data_set_string(bs, "css",
			    "body { background-color: rgba(0, 0, 0, 0); margin: 0px auto; overflow: hidden; }");

	if (!ctx->browser) {
		ctx->browser = obs_source_create_private("browser_source", "unified-chat-overlay-browser", bs);
		if (ctx->browser) {
			if (obs_source_active(ctx->self))
				obs_source_inc_active(ctx->browser);
			if (obs_source_showing(ctx->self))
				obs_source_inc_showing(ctx->browser);
		} else {
			blog(LOG_WARNING, "[unified-chat] browser_source unavailable; overlay will be empty");
		}
	} else {
		obs_source_update(ctx->browser, bs);
	}
	obs_data_release(bs);
}

const char *get_name(void *)
{
	return obs_module_text("Overlay.Name");
}

void *create(obs_data_t *settings, obs_source_t *source)
{
	auto *ctx = new OverlaySource();
	ctx->self = source;
	apply(ctx, settings);
	return ctx;
}

void destroy(void *data)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_release(ctx->browser);
	delete ctx;
}

void update(void *data, obs_data_t *settings)
{
	apply(static_cast<OverlaySource *>(data), settings);
}

void get_defaults(obs_data_t *s)
{
	obs_data_set_default_string(s, "style", "bubble");
	obs_data_set_default_string(s, "content", "all");
	obs_data_set_default_int(s, "font_size", 20);
	obs_data_set_default_int(s, "max_messages", 30);
	obs_data_set_default_int(s, "fade_seconds", 0);
	obs_data_set_default_bool(s, "avatars", true);
	obs_data_set_default_bool(s, "icons", true);
	obs_data_set_default_bool(s, "badges", true);
	obs_data_set_default_bool(s, "events", true);
	obs_data_set_default_bool(s, "animate", true);
	obs_data_set_default_string(s, "align", "bottom");
	obs_data_set_default_int(s, "width", 500);
	obs_data_set_default_int(s, "height", 800);
}

obs_properties_t *get_properties(void *)
{
	obs_properties_t *p = obs_properties_create();

	obs_property_t *style = obs_properties_add_list(p, "style", obs_module_text("Overlay.Style"),
							OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(style, obs_module_text("Overlay.Style.Bubble"), "bubble");
	obs_property_list_add_string(style, obs_module_text("Overlay.Style.Clean"), "clean");
	obs_property_list_add_string(style, obs_module_text("Overlay.Style.Compact"), "compact");

	obs_property_t *content = obs_properties_add_list(p, "content", obs_module_text("Overlay.Content"),
							  OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(content, obs_module_text("Overlay.Content.All"), "all");
	obs_property_list_add_string(content, obs_module_text("Overlay.Content.Chat"), "chat");
	obs_property_list_add_string(content, obs_module_text("Overlay.Content.Activity"), "activity");

	obs_property_t *align = obs_properties_add_list(p, "align", obs_module_text("Overlay.Align"),
							OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_STRING);
	obs_property_list_add_string(align, obs_module_text("Overlay.Align.Bottom"), "bottom");
	obs_property_list_add_string(align, obs_module_text("Overlay.Align.Top"), "top");

	obs_properties_add_int_slider(p, "font_size", obs_module_text("Overlay.FontSize"), 10, 60, 1);
	obs_properties_add_int(p, "max_messages", obs_module_text("Overlay.MaxMessages"), 1, 200, 1);
	obs_property_t *fade = obs_properties_add_int(p, "fade_seconds", obs_module_text("Overlay.Fade"), 0, 600, 1);
	obs_property_int_set_suffix(fade, " s");
	obs_properties_add_bool(p, "avatars", obs_module_text("Overlay.Avatars"));
	obs_properties_add_bool(p, "icons", obs_module_text("Overlay.Icons"));
	obs_properties_add_bool(p, "badges", obs_module_text("Overlay.Badges"));
	obs_properties_add_bool(p, "events", obs_module_text("Overlay.Events"));
	obs_properties_add_bool(p, "animate", obs_module_text("Overlay.Animate"));
	obs_properties_add_int(p, "width", obs_module_text("Overlay.Width"), 100, 3840, 1);
	obs_properties_add_int(p, "height", obs_module_text("Overlay.Height"), 100, 2160, 1);
	return p;
}

uint32_t get_width(void *data)
{
	return static_cast<OverlaySource *>(data)->width;
}

uint32_t get_height(void *data)
{
	return static_cast<OverlaySource *>(data)->height;
}

void video_render(void *data, gs_effect_t *)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_video_render(ctx->browser);
}

void activate(void *data)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_inc_active(ctx->browser);
}

void deactivate(void *data)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_dec_active(ctx->browser);
}

void show(void *data)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_inc_showing(ctx->browser);
}

void hide(void *data)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		obs_source_dec_showing(ctx->browser);
}

void enum_sources(void *data, obs_source_enum_proc_t cb, void *param)
{
	auto *ctx = static_cast<OverlaySource *>(data);
	if (ctx->browser)
		cb(ctx->self, ctx->browser, param);
}

} // namespace

void register_overlay_source()
{
	obs_source_info info = {};
	info.id = kId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_DO_NOT_DUPLICATE;
	info.icon_type = OBS_ICON_TYPE_TEXT;
	info.get_name = get_name;
	info.create = create;
	info.destroy = destroy;
	info.update = update;
	info.get_defaults = get_defaults;
	info.get_properties = get_properties;
	info.get_width = get_width;
	info.get_height = get_height;
	info.video_render = video_render;
	info.activate = activate;
	info.deactivate = deactivate;
	info.show = show;
	info.hide = hide;
	info.enum_active_sources = enum_sources;
	info.enum_all_sources = enum_sources;
	obs_register_source(&info);
}

void refresh_overlay_sources()
{
	obs_enum_sources(
		[](void *, obs_source_t *src) {
			const char *id = obs_source_get_unversioned_id(src);
			if (id && strcmp(id, kId) == 0) {
				obs_data_t *empty = obs_data_create();
				obs_source_update(src, empty);
				obs_data_release(empty);
			}
			return true;
		},
		nullptr);
}

} // namespace uc
