#include "MerkleTree.h"

#include "mylib.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace blockchain::detail {
namespace {

int hexDigit(char value)
{
	if (value >= '0' && value <= '9') {
		return value - '0';
	}
	if (value >= 'a' && value <= 'f') {
		return value - 'a' + 10;
	}
	return -1;
}

bool decodeDigest(const std::string& digest, std::string& bytes)
{
	if (digest.size() != 64) {
		return false;
	}
	bytes.clear();
	bytes.reserve(32);
	for (std::size_t index = 0; index < digest.size(); index += 2) {
		const int high = hexDigit(digest[index]);
		const int low = hexDigit(digest[index + 1]);
		if (high < 0 || low < 0) {
			return false;
		}
		bytes.push_back(static_cast<char>((high << 4) | low));
	}
	return true;
}

std::string encodeDigest(const std::string& bytes)
{
	static constexpr char HEX[] = "0123456789abcdef";
	std::string digest;
	digest.reserve(bytes.size() * 2);
	for (const unsigned char value : bytes) {
		digest.push_back(HEX[value >> 4]);
		digest.push_back(HEX[value & 0x0F]);
	}
	return digest;
}

}

bool calculateMerkleRoot(const std::vector<std::string>& transactionIds, std::string& root)
{
	if (transactionIds.empty()) {
		root = hash("");
		return true;
	}

	std::vector<std::string> level;
	level.reserve(transactionIds.size());
	for (const std::string& transactionId : transactionIds) {
		std::string digestBytes;
		if (!decodeDigest(transactionId, digestBytes)) {
			return false;
		}
		level.push_back(std::move(digestBytes));
	}

	while (level.size() > 1) {
		std::vector<std::string> parents;
		parents.reserve((level.size() + 1) / 2);
		for (std::size_t index = 0; index < level.size(); index += 2) {
			const std::size_t rightIndex = std::min(index + 1, level.size() - 1);
			const std::string parentHex = hash(level[index] + level[rightIndex]);
			std::string parentBytes;
			if (!decodeDigest(parentHex, parentBytes)) {
				return false;
			}
			parents.push_back(std::move(parentBytes));
		}
		level = std::move(parents);
	}

	root = encodeDigest(level.front());
	return true;
}

}
