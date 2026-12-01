#include "core/sha1.hpp"

namespace uc {

namespace {
inline uint32_t rol(uint32_t v, int bits)
{
	return (v << bits) | (v >> (32 - bits));
}
} // namespace

std::array<uint8_t, 20> sha1(const std::string &data)
{
	uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE, h3 = 0x10325476, h4 = 0xC3D2E1F0;

	std::string msg = data;
	uint64_t bit_len = (uint64_t)data.size() * 8;
	msg.push_back((char)0x80);
	while (msg.size() % 64 != 56)
		msg.push_back('\0');
	for (int i = 7; i >= 0; i--)
		msg.push_back((char)((bit_len >> (i * 8)) & 0xFF));

	for (size_t chunk = 0; chunk < msg.size(); chunk += 64) {
		uint32_t w[80];
		for (int i = 0; i < 16; i++) {
			const auto *p = (const uint8_t *)&msg[chunk + i * 4];
			w[i] = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
		}
		for (int i = 16; i < 80; i++)
			w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);

		uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
		for (int i = 0; i < 80; i++) {
			uint32_t f, k;
			if (i < 20) {
				f = (b & c) | (~b & d);
				k = 0x5A827999;
			} else if (i < 40) {
				f = b ^ c ^ d;
				k = 0x6ED9EBA1;
			} else if (i < 60) {
				f = (b & c) | (b & d) | (c & d);
				k = 0x8F1BBCDC;
			} else {
				f = b ^ c ^ d;
				k = 0xCA62C1D6;
			}
			uint32_t temp = rol(a, 5) + f + e + k + w[i];
			e = d;
			d = c;
			c = rol(b, 30);
			b = a;
			a = temp;
		}
		h0 += a;
		h1 += b;
		h2 += c;
		h3 += d;
		h4 += e;
	}

	std::array<uint8_t, 20> out{};
	uint32_t hs[5] = {h0, h1, h2, h3, h4};
	for (int i = 0; i < 5; i++) {
		out[i * 4] = (uint8_t)(hs[i] >> 24);
		out[i * 4 + 1] = (uint8_t)(hs[i] >> 16);
		out[i * 4 + 2] = (uint8_t)(hs[i] >> 8);
		out[i * 4 + 3] = (uint8_t)hs[i];
	}
	return out;
}

static const char *kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64_encode(const uint8_t *data, size_t len)
{
	std::string out;
	out.reserve((len + 2) / 3 * 4);
	for (size_t i = 0; i < len; i += 3) {
		uint32_t n = (uint32_t)data[i] << 16;
		if (i + 1 < len)
			n |= (uint32_t)data[i + 1] << 8;
		if (i + 2 < len)
			n |= data[i + 2];
		out.push_back(kB64[(n >> 18) & 63]);
		out.push_back(kB64[(n >> 12) & 63]);
		out.push_back(i + 1 < len ? kB64[(n >> 6) & 63] : '=');
		out.push_back(i + 2 < len ? kB64[n & 63] : '=');
	}
	return out;
}

bool base64_decode(const std::string &in, std::string &out)
{
	static int8_t table[256];
	static bool init = false;
	if (!init) {
		for (int i = 0; i < 256; i++)
			table[i] = -1;
		for (int i = 0; i < 64; i++)
			table[(uint8_t)kB64[i]] = (int8_t)i;
		init = true;
	}

	out.clear();
	out.reserve(in.size() / 4 * 3);
	uint32_t buf = 0;
	int bits = 0;
	for (char ch : in) {
		if (ch == '=')
			break;
		int8_t v = table[(uint8_t)ch];
		if (v < 0)
			return false;
		buf = (buf << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out.push_back((char)((buf >> bits) & 0xFF));
		}
	}
	return true;
}

} // namespace uc
