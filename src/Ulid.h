#pragma once

#include <string>

namespace rigkit {
namespace asset {

/**
 * @brief Time-sortable 26-char Crockford ULID. No extra dependency.
 */
std::string makeUlid();

} // namespace asset
} // namespace rigkit
