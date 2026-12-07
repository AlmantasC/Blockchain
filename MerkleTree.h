#pragma once

#include <string>
#include <vector>

namespace blockchain::detail {

bool calculateMerkleRoot(const std::vector<std::string>& transactionIds, std::string& root);

}
