#include "BlockchainModel.h"

#include <cstdint>
#include <iomanip>
#include <ostream>

namespace blockchain {
namespace {

constexpr std::uint64_t GENERATION_SEED = 0x5EED0F1A5C0DE001ULL;

}

void printRunSummary(std::ostream& output, const RunSummary& summary)
{
	output << "Simplified blockchain v0.3\n"
		   << "Seed: 0x" << std::hex << GENERATION_SEED << std::dec << '\n'
		   << "Users: " << summary.userCount << '\n'
		   << "Generated transactions: " << summary.generatedTransactionCount << '\n'
		   << "Accepted transactions: " << summary.acceptedTransactionCount << '\n'
		   << "Rejected transactions: " << summary.rejectedTransactionCount << '\n'
		   << "Remaining transactions: " << summary.remainingTransactionCount << '\n'
		   << "Initial total supply: " << summary.initialSupply << '\n'
		   << "Final total supply: " << summary.finalSupply << '\n'
		   << "Genesis: fixed, empty, and exempt from proof of work\n\n";

	for (const BlockSummary& block : summary.blocks) {
		output << "Block " << block.height
			   << " | transactions=" << block.transactionCount
			   << " | prev_hash=" << block.previousHash
			   << " | tx_root=" << block.transactionRoot
			   << " | hash=" << block.hash
			   << " | difficulty=" << block.difficulty
			   << " | nonce=" << block.nonce
			   << " | attempts=" << block.attempts
			   << " | total_candidate_mining_ms=" << std::fixed << std::setprecision(3)
			   << block.miningMilliseconds << '\n';
		for (const CandidateSummary& candidate : block.candidates) {
			output << "  Candidate " << candidate.index
				   << " | transactions=" << candidate.transactionCount
				   << " | prev_hash=" << candidate.previousHash
				   << " | timestamp=" << candidate.timestamp
				   << " | difficulty=" << candidate.difficulty
				   << " | tx_root=" << candidate.transactionRoot
				   << " | hash=" << candidate.hash
				   << " | nonce=" << candidate.nonce
				   << " | attempts=" << candidate.attempts
				   << " | mining_ms=" << std::fixed << std::setprecision(3)
				   << candidate.miningMilliseconds
				   << " | valid=" << (candidate.valid ? "yes" : "no")
				   << " | winner=" << (candidate.winner ? "yes" : "no");
			if (!candidate.validationMessage.empty()) {
				output << " | " << candidate.validationMessage;
			}
			output << '\n';
		}
	}

	output << "\nAccepted blocks: " << summary.blocks.size()
		   << "\nElapsed seconds: " << std::fixed << std::setprecision(3)
		   << summary.elapsedSeconds << '\n';
}

}
