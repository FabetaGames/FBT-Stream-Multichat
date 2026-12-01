#pragma once

#include <string>

/*
 * Just enough JSON for routing: the hub never needs a full parse.
 * Values from browsers are forwarded as raw JSON text after the top-level
 * fields it routes on have been read.
 */
namespace uc::json {

std::string escape(const std::string &s);
inline std::string quote(const std::string &s)
{
	return "\"" + escape(s) + "\"";
}

/* Raw text of a top-level value ({...}, [...], "..." incl. quotes, number, literal). Empty if absent. */
std::string get_raw(const std::string &json, const std::string &key);
/* Decoded top-level string value. Empty if absent or not a string. */
std::string get_string(const std::string &json, const std::string &key);
/* True if text is a syntactically complete JSON object (no trailing garbage). */
bool is_object(const std::string &json);

} // namespace uc::json
