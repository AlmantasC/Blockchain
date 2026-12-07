#pragma once

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <vector>

namespace blockchain {

struct CandidateSummary {
	std::size_t index;
	std::size_t transactionCount;
	std::string previousHash;
	std::uint64_t timestamp;
	unsigned difficulty;
	std::string transactionRoot;
	std::string hash;
	std::uint64_t nonce;
	std::uint64_t attempts;
	double miningMilliseconds;
	bool valid;
	bool winner;
	std::string validationMessage;
};

struct BlockSummary {
	std::size_t height;
	std::size_t transactionCount;
	std::string previousHash;
	std::string transactionRoot;
	std::string hash;
	std::uint64_t timestamp;
	std::uint64_t nonce;
	std::uint64_t attempts;
	unsigned difficulty;
	double miningMilliseconds;
	std::vector<CandidateSummary> candidates;
};

struct RunSummary {
	std::size_t userCount;
	std::size_t generatedTransactionCount;
	std::size_t acceptedTransactionCount;
	std::size_t rejectedTransactionCount;
	std::size_t remainingTransactionCount;
	std::int64_t initialSupply;
	std::int64_t finalSupply;
	double elapsedSeconds;
	std::vector<BlockSummary> blocks;
};

RunSummary runSimulation();
bool runSelfTests(std::ostream& output);
void printRunSummary(std::ostream& output, const RunSummary& summary);

}
