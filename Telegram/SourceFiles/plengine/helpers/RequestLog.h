#pragma once

#include <cstdint>
#include <string>

namespace PLE {

[[nodiscard]] inline std::string FormatRequestMetadata(
		std::uint64_t msgId,
		std::uint32_t seqNo) {
	// Preserve the empty second field for clients parsing the legacy format.
	return "REQ;;" + std::to_string(msgId) + ";" + std::to_string(seqNo);
}

} // namespace PLE
