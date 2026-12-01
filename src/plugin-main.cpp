/*
FBT Stream Multichat for OBS Studio
Copyright (C) 2026 FBT Stream Multichat contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program. If not, see <https://www.gnu.org/licenses/>.
*/

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <plugin-support.h>

#include "core/log.hpp"
#include "core/net.hpp"
#include "overlay-source.hpp"
#include "ui/plugin-ui.hpp"

OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE(PLUGIN_NAME, "en-US")

MODULE_EXPORT const char *obs_module_description(void)
{
	return obs_module_text("Plugin.Description");
}

static void obs_log_sink(uc::LogLevel level, const char *message)
{
	int obs_level = LOG_INFO;
	switch (level) {
	case uc::LogLevel::Error:
		obs_level = LOG_ERROR;
		break;
	case uc::LogLevel::Warning:
		obs_level = LOG_WARNING;
		break;
	case uc::LogLevel::Debug:
		obs_level = LOG_DEBUG;
		break;
	default:
		break;
	}
	obs_log(obs_level, "%s", message);
}

static void on_frontend_event(enum obs_frontend_event event, void *)
{
	switch (event) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		uc::Controller::instance().start();
		break;
	case OBS_FRONTEND_EVENT_EXIT:
		uc::Controller::instance().shutdown();
		break;
	default:
		break;
	}
}

static void on_tools_menu(void *)
{
	uc::Controller::instance().openSettings();
}

bool obs_module_load(void)
{
	uc::set_log_sink(obs_log_sink);
	uc::net::startup();

	uc::register_overlay_source();
	/* The server must be up before scenes load, or overlay sources would fetch a dead URL. */
	uc::Controller::instance().startCore();
	uc::Controller::instance().createDocks();
	obs_frontend_add_event_callback(on_frontend_event, nullptr);
	obs_frontend_add_tools_menu_item(obs_module_text("Menu.Settings"), on_tools_menu, nullptr);

	obs_log(LOG_INFO, "plugin loaded (version %s)", PLUGIN_VERSION);
	return true;
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(on_frontend_event, nullptr);
	uc::Controller::instance().shutdown();
	uc::net::cleanup();
	obs_log(LOG_INFO, "plugin unloaded");
}
