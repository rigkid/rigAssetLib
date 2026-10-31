#include "Ulid.h"

#include <chrono>
#include <cstdint>
#include <random>

namespace rigkit {
namespace asset {
namespace {

const char kCrockford[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

void encode(const std::uint8_t bytes[16], char out[26]) {
	int bit = 0;
	for (int i = 0; i < 26; ++i) {
		int value = 0;
		for (int b = 0; b < 5; ++b) {
			const int byteI = bit / 8;
			const int shift = 7 - (bit % 8);
			if (byteI < 16) {
				value = (value << 1) | ((bytes[byteI] >> shift) & 1);
			} else {
				value <<= 1;
			}
			++bit;
		}
		out[i] = kCrockford[value & 31];
	}
}

} // namespace

std::string makeUlid() {
	using clock = std::chrono::system_clock;
	const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
						clock::now().time_since_epoch())
						.count();
	const auto t = static_cast<std::uint64_t>(ms);
	std::uint8_t bytes[16] = {};
	bytes[0] = static_cast<std::uint8_t>((t >> 40) & 0xff);
	bytes[1] = static_cast<std::uint8_t>((t >> 32) & 0xff);
	bytes[2] = static_cast<std::uint8_t>((t >> 24) & 0xff);
	bytes[3] = static_cast<std::uint8_t>((t >> 16) & 0xff);
	bytes[4] = static_cast<std::uint8_t>((t >> 8) & 0xff);
	bytes[5] = static_cast<std::uint8_t>(t & 0xff);

	std::random_device rd;
	std::mt19937_64 gen((static_cast<std::uint64_t>(rd()) << 32) ^ static_cast<std::uint64_t>(rd()));
	const std::uint64_t hi = gen();
	const std::uint64_t lo = gen();
	bytes[6] = static_cast<std::uint8_t>((hi >> 24) & 0xff);
	bytes[7] = static_cast<std::uint8_t>((hi >> 16) & 0xff);
	bytes[8] = static_cast<std::uint8_t>((hi >> 8) & 0xff);
	bytes[9] = static_cast<std::uint8_t>(hi & 0xff);
	bytes[10] = static_cast<std::uint8_t>((lo >> 40) & 0xff);
	bytes[11] = static_cast<std::uint8_t>((lo >> 32) & 0xff);
	bytes[12] = static_cast<std::uint8_t>((lo >> 24) & 0xff);
	bytes[13] = static_cast<std::uint8_t>((lo >> 16) & 0xff);
	bytes[14] = static_cast<std::uint8_t>((lo >> 8) & 0xff);
	bytes[15] = static_cast<std::uint8_t>(lo & 0xff);

	char text[26];
	encode(bytes, text);
	return std::string(text, 26);
}

} // namespace asset
} // namespace rigkit
