#include "core/json-lite.hpp"

#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace uc::json {

std::string escape(const std::string &s)
{
	std::string out;
	out.reserve(s.size() + 8);
	for (unsigned char c : s) {
		switch (c) {
		case '"':
			out += "\\\"";
			break;
		case '\\':
			out += "\\\\";
			break;
		case '\n':
			out += "\\n";
			break;
		case '\r':
			out += "\\r";
			break;
		case '\t':
			out += "\\t";
			break;
		default:
			if (c < 0x20) {
				char buf[8];
				snprintf(buf, sizeof(buf), "\\u%04x", c);
				out += buf;
			} else {
				out.push_back((char)c);
			}
		}
	}
	return out;
}

namespace {

void skip_ws(const std::string &s, size_t &i)
{
	while (i < s.size() && (s[i] == ' ' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t'))
		i++;
}

/* Advances i past one JSON value. Returns false on malformed input. */
bool skip_value(const std::string &s, size_t &i, int depth = 0)
{
	if (depth > 64)
		return false;
	skip_ws(s, i);
	if (i >= s.size())
		return false;
	char c = s[i];
	if (c == '"') {
		i++;
		while (i < s.size()) {
			if (s[i] == '\\') {
				i += 2;
				continue;
			}
			if (s[i] == '"') {
				i++;
				return true;
			}
			i++;
		}
		return false;
	}
	if (c == '{' || c == '[') {
		char close = c == '{' ? '}' : ']';
		i++;
		skip_ws(s, i);
		if (i < s.size() && s[i] == close) {
			i++;
			return true;
		}
		while (i < s.size()) {
			if (c == '{') {
				skip_ws(s, i);
				if (i >= s.size() || s[i] != '"' || !skip_value(s, i, depth + 1))
					return false;
				skip_ws(s, i);
				if (i >= s.size() || s[i] != ':')
					return false;
				i++;
			}
			if (!skip_value(s, i, depth + 1))
				return false;
			skip_ws(s, i);
			if (i >= s.size())
				return false;
			if (s[i] == ',') {
				i++;
				continue;
			}
			if (s[i] == close) {
				i++;
				return true;
			}
			return false;
		}
		return false;
	}
	/* number / true / false / null */
	size_t start = i;
	while (i < s.size() && s[i] != ',' && s[i] != '}' && s[i] != ']' && s[i] != ' ' && s[i] != '\n' &&
	       s[i] != '\r' && s[i] != '\t')
		i++;
	return i > start;
}

std::string decode_string(const std::string &raw)
{
	/* raw includes the surrounding quotes */
	std::string out;
	for (size_t i = 1; i + 1 < raw.size(); i++) {
		char c = raw[i];
		if (c != '\\') {
			out.push_back(c);
			continue;
		}
		if (++i >= raw.size() - 1)
			break;
		switch (raw[i]) {
		case 'n':
			out.push_back('\n');
			break;
		case 'r':
			out.push_back('\r');
			break;
		case 't':
			out.push_back('\t');
			break;
		case 'b':
			out.push_back('\b');
			break;
		case 'f':
			out.push_back('\f');
			break;
		case 'u': {
			if (i + 4 >= raw.size())
				return out;
			uint32_t cp = (uint32_t)strtoul(raw.substr(i + 1, 4).c_str(), nullptr, 16);
			i += 4;
			if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < raw.size() && raw[i + 1] == '\\' &&
			    raw[i + 2] == 'u') {
				uint32_t lo = (uint32_t)strtoul(raw.substr(i + 3, 4).c_str(), nullptr, 16);
				if (lo >= 0xDC00 && lo <= 0xDFFF) {
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					i += 6;
				}
			}
			if (cp < 0x80) {
				out.push_back((char)cp);
			} else if (cp < 0x800) {
				out.push_back((char)(0xC0 | (cp >> 6)));
				out.push_back((char)(0x80 | (cp & 0x3F)));
			} else if (cp < 0x10000) {
				out.push_back((char)(0xE0 | (cp >> 12)));
				out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back((char)(0x80 | (cp & 0x3F)));
			} else {
				out.push_back((char)(0xF0 | (cp >> 18)));
				out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
				out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back((char)(0x80 | (cp & 0x3F)));
			}
			break;
		}
		default:
			out.push_back(raw[i]);
		}
	}
	return out;
}

} // namespace

std::string get_raw(const std::string &json, const std::string &key)
{
	size_t i = 0;
	skip_ws(json, i);
	if (i >= json.size() || json[i] != '{')
		return {};
	i++;
	while (i < json.size()) {
		skip_ws(json, i);
		if (i < json.size() && json[i] == '}')
			return {};
		size_t key_start = i;
		if (!skip_value(json, i))
			return {};
		std::string k = decode_string(json.substr(key_start, i - key_start));
		skip_ws(json, i);
		if (i >= json.size() || json[i] != ':')
			return {};
		i++;
		skip_ws(json, i);
		size_t val_start = i;
		if (!skip_value(json, i))
			return {};
		if (k == key)
			return json.substr(val_start, i - val_start);
		skip_ws(json, i);
		if (i < json.size() && json[i] == ',')
			i++;
	}
	return {};
}

std::string get_string(const std::string &json, const std::string &key)
{
	std::string raw = get_raw(json, key);
	if (raw.size() < 2 || raw[0] != '"')
		return {};
	return decode_string(raw);
}

bool is_object(const std::string &json)
{
	size_t i = 0;
	skip_ws(json, i);
	if (i >= json.size() || json[i] != '{')
		return false;
	if (!skip_value(json, i))
		return false;
	skip_ws(json, i);
	return i == json.size();
}

} // namespace uc::json
