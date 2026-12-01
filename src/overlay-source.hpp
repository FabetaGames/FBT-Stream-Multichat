#pragma once

#include <string>

namespace uc {

void register_overlay_source();
/* Rebuilds the URL of every overlay source (e.g. after the port changed). */
void refresh_overlay_sources();

/* Implemented by the UI layer. */
int current_port();
std::string overlay_url(const std::string &query);

} // namespace uc
