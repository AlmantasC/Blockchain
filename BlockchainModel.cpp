#include "BlockchainModel.h"

#include "mylib.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <map>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace blockchain {
namespace {

constexpr std::size_t USER_COUNT = 1000;
constexpr std::size_t TRANSACTION_COUNT = 10000;
constexpr std::size_t MAX_TRANSACTIONS_PER_BLOCK = 100;
constexpr unsigned DIFFICULTY = 3;
constexpr std::uint32_t BLOCK_VERSION = 1;
constexpr std::uint64_t GENERATION_SEED = 0x5EED0F1A5C0DE001ULL;
constexpr std::uint64_t FIRST_TIMESTAMP = 1800000000ULL;
constexpr std::int64_t MAX_GENERATED_AMOUNT = 1000;

struct User {
	std::string name;
	std::string publicKey;
	std::int64_t initialBalance;
};

struct Transaction {
	std::string sender;
	std::string receiver;
	std::int64_t amount;
	std::uint64_t sequence;
	std::string id;
};

struct Block {
	std::uint32_t version;
	std::string previousHash;
	std::uint64_t timestamp;
	std::string transactionRoot;
	std::uint64_t nonce;
	unsigned difficulty;
	std::string hash;
	std::vector<Transaction> transactions;
	std::uint64_t attempts;
	double miningMilliseconds;
};

using Balances = std::map<std::string, std::int64_t>;

std::string serializeTransaction(const std::string& sender,
								 const std::string& receiver,
								 std::int64_t amount,
								 std::uint64_t sequence)
{
	return sender + "|" + receiver + "|" + std::to_string(amount) + "|" + std::to_string(sequence);
}

Transaction makeTransaction(const std::string& sender,
								 const std::string& receiver,
								 std::int64_t amount,
								 std::uint64_t sequence)
{
	Transaction transaction{ sender, receiver, amount, sequence, {} };
	transaction.id = hash(serializeTransaction(sender, receiver, amount, sequence));
	return transaction;
}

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

std::string serializeHeader(const Block& block)
{
	return std::to_string(block.version) + "|" + block.previousHash + "|" +
		std::to_string(block.timestamp) + "|" + block.transactionRoot + "|" +
		std::to_string(block.nonce) + "|" + std::to_string(block.difficulty);
}

bool calculateTransactionRoot(const std::vector<Transaction>& transactions, std::string& root)
{
	if (transactions.empty()) {
		root = hash("");
		return true;
	}

	std::vector<std::string> level;
	level.reserve(transactions.size());
	for (const Transaction& transaction : transactions) {
		std::string leafBytes;
		if (!decodeDigest(transaction.id, leafBytes)) {
			return false;
		}
		level.push_back(transaction.id);
	}

	while (level.size() > 1) {
		std::vector<std::string> parents;
		parents.reserve((level.size() + 1) / 2);
		for (std::size_t index = 0; index < level.size(); index += 2) {
			const std::size_t rightIndex = std::min(index + 1, level.size() - 1);
			std::string leftBytes;
			std::string rightBytes;
			if (!decodeDigest(level[index], leftBytes) ||
				!decodeDigest(level[rightIndex], rightBytes)) {
				return false;
			}
			parents.push_back(hash(leftBytes + rightBytes));
		}
		level = std::move(parents);
	}

	root = level.front();
	return true;
}

bool hasLeadingZeroes(const std::string& value, unsigned count)
{
	return value.size() == 64 && count <= value.size() &&
		value.compare(0, count, std::string(count, '0')) == 0;
}

bool verifyProof(const Block& block)
{
	if (block.difficulty > 64) {
		return false;
	}
	return hash(serializeHeader(block)) == block.hash &&
		hasLeadingZeroes(block.hash, block.difficulty);
}

std::int64_t sumBalances(const Balances& balances)
{
	std::int64_t total = 0;
	for (const auto& entry : balances) {
		if (entry.second < 0 || total > std::numeric_limits<std::int64_t>::max() - entry.second) {
			throw std::runtime_error("Balance total is negative or exceeds the supported range.");
		}
		total += entry.second;
	}
	return total;
}

bool applyTransactions(const std::vector<Transaction>& transactions,
					   const std::set<std::string>& knownUsers,
					   const Balances& confirmedBalances,
					   const std::set<std::string>& confirmedTransactionIds,
					   const std::set<std::uint64_t>& confirmedSequences,
					   Balances& resultingBalances,
					   std::set<std::string>& resultingTransactionIds,
					   std::set<std::uint64_t>& resultingSequences,
					   std::string& reason)
{
	resultingBalances = confirmedBalances;
	resultingTransactionIds = confirmedTransactionIds;
	resultingSequences = confirmedSequences;

	for (const Transaction& transaction : transactions) {
		if (transaction.sender == transaction.receiver || transaction.amount <= 0 ||
			knownUsers.count(transaction.sender) == 0 || knownUsers.count(transaction.receiver) == 0) {
			reason = "invalid sender, receiver, or amount";
			return false;
		}
		if (transaction.id != hash(serializeTransaction(transaction.sender,
														transaction.receiver,
														transaction.amount,
														transaction.sequence))) {
			reason = "transaction ID does not match its fields";
			return false;
		}
		if (resultingTransactionIds.count(transaction.id) != 0 ||
			resultingSequences.count(transaction.sequence) != 0) {
			reason = "duplicate transaction ID or sequence";
			return false;
		}

		auto sender = resultingBalances.find(transaction.sender);
		auto receiver = resultingBalances.find(transaction.receiver);
		if (sender == resultingBalances.end() || receiver == resultingBalances.end() ||
			sender->second < transaction.amount ||
			receiver->second > std::numeric_limits<std::int64_t>::max() - transaction.amount) {
			reason = "unknown balance, insufficient funds, or balance overflow";
			return false;
		}

		sender->second -= transaction.amount;
		receiver->second += transaction.amount;
		resultingTransactionIds.insert(transaction.id);
		resultingSequences.insert(transaction.sequence);
	}
	return true;
}

std::vector<User> generateUsers(std::mt19937_64& generator)
{
	std::uniform_int_distribution<std::int64_t> initialBalance(100, 1000000);
	std::vector<User> users;
	users.reserve(USER_COUNT);
	for (std::size_t index = 0; index < USER_COUNT; ++index) {
		const std::string sequence = std::to_string(index + 1);
		users.push_back({ "User-" + sequence,
						  hash("public-key|" + std::to_string(GENERATION_SEED) + "|" + sequence),
						  initialBalance(generator) });
	}
	return users;
}

Balances balancesFor(const std::vector<User>& users)
{
	Balances balances;
	for (const User& user : users) {
		if (!balances.emplace(user.publicKey, user.initialBalance).second) {
			throw std::runtime_error("Generated duplicate public key.");
		}
	}
	return balances;
}

std::set<std::string> userKeysFor(const std::vector<User>& users)
{
	std::set<std::string> keys;
	for (const User& user : users) {
		keys.insert(user.publicKey);
	}
	return keys;
}

std::vector<Transaction> generateTransactions(std::mt19937_64& generator,
											  const std::vector<User>& users,
											  const Balances& initialBalances)
{
	std::vector<Transaction> transactions;
	transactions.reserve(TRANSACTION_COUNT);
	Balances generationBalances = initialBalances;
	std::vector<std::string> publicKeys;
	publicKeys.reserve(users.size());
	for (const User& user : users) {
		publicKeys.push_back(user.publicKey);
	}

	for (std::size_t index = 0; index < TRANSACTION_COUNT; ++index) {
		std::uniform_int_distribution<std::size_t> chooseUser(0, publicKeys.size() - 1);
		std::size_t senderIndex = chooseUser(generator);
		while (generationBalances.at(publicKeys[senderIndex]) == 0) {
			senderIndex = chooseUser(generator);
		}

		std::size_t receiverIndex = chooseUser(generator);
		while (receiverIndex == senderIndex) {
			receiverIndex = chooseUser(generator);
		}

		const std::int64_t maximumAmount = std::min(generationBalances.at(publicKeys[senderIndex]),
													 MAX_GENERATED_AMOUNT);
		std::uniform_int_distribution<std::int64_t> chooseAmount(1, maximumAmount);
		const std::int64_t amount = chooseAmount(generator);
		const std::uint64_t sequence = static_cast<std::uint64_t>(index + 1);
		Transaction transaction = makeTransaction(publicKeys[senderIndex],
												  publicKeys[receiverIndex],
												  amount,
												  sequence);
		generationBalances[transaction.sender] -= amount;
		generationBalances[transaction.receiver] += amount;
		transactions.push_back(std::move(transaction));
	}
	if (sumBalances(generationBalances) != sumBalances(initialBalances)) {
		throw std::runtime_error("Transaction generation changed the total balance.");
	}
	return transactions;
}

std::string mine(Block& block)
{
	if (block.difficulty > 64) {
		throw std::runtime_error("Difficulty must not exceed the hash length.");
	}

	const auto start = std::chrono::steady_clock::now();
	block.nonce = 0;
	block.attempts = 0;
	while (true) {
		block.hash = hash(serializeHeader(block));
		++block.attempts;
		if (hasLeadingZeroes(block.hash, block.difficulty)) {
			break;
		}
		if (block.nonce == std::numeric_limits<std::uint64_t>::max()) {
			throw std::runtime_error("Nonce space exhausted before finding a valid proof.");
		}
		++block.nonce;
	}
	const auto stop = std::chrono::steady_clock::now();
	block.miningMilliseconds = std::chrono::duration<double, std::milli>(stop - start).count();
	return block.hash;
}

Block makeGenesisBlock()
{
	Block genesis{ BLOCK_VERSION, std::string(64, '0'), FIRST_TIMESTAMP,
				   hash(""), 0, DIFFICULTY, {}, {}, 0, 0.0 };
	genesis.hash = hash(serializeHeader(genesis));
	return genesis;
}

bool verifyBlock(const Block& block,
				 const Block& previousBlock,
				 std::size_t height,
				 const std::set<std::string>& knownUsers,
				 const Balances& confirmedBalances,
				 const std::set<std::string>& confirmedTransactionIds,
				 const std::set<std::uint64_t>& confirmedSequences,
				 Balances& resultingBalances,
				 std::set<std::string>& resultingTransactionIds,
				 std::set<std::uint64_t>& resultingSequences,
				 std::string& reason)
{
	if (block.version != BLOCK_VERSION || block.difficulty != DIFFICULTY ||
		block.previousHash != previousBlock.hash ||
		block.timestamp != FIRST_TIMESTAMP + static_cast<std::uint64_t>(height) * 60 ||
		block.transactions.empty() || block.transactions.size() > MAX_TRANSACTIONS_PER_BLOCK) {
		reason = "invalid block header or transaction count";
		return false;
	}
	std::string calculatedRoot;
	if (!calculateTransactionRoot(block.transactions, calculatedRoot) ||
		block.transactionRoot != calculatedRoot) {
		reason = "transaction root does not match block contents";
		return false;
	}
	if (!verifyProof(block)) {
		reason = "proof of work is invalid";
		return false;
	}

	Balances candidateBalances;
	std::set<std::string> candidateTransactionIds;
	std::set<std::uint64_t> candidateSequences;
	if (!applyTransactions(block.transactions, knownUsers, confirmedBalances,
						   confirmedTransactionIds, confirmedSequences,
						   candidateBalances, candidateTransactionIds, candidateSequences, reason)) {
		return false;
	}
	if (sumBalances(candidateBalances) != sumBalances(confirmedBalances)) {
		reason = "block changed the total balance";
		return false;
	}

	resultingBalances = std::move(candidateBalances);
	resultingTransactionIds = std::move(candidateTransactionIds);
	resultingSequences = std::move(candidateSequences);
	return true;
}

bool verifyChain(const std::vector<Block>& chain,
				 const std::vector<User>& users,
				 Balances& resultingBalances,
				 std::string& reason)
{
	if (chain.empty()) {
		reason = "chain has no genesis block";
		return false;
	}

	const Block expectedGenesis = makeGenesisBlock();
	const Block& genesis = chain.front();
	if (genesis.version != expectedGenesis.version ||
		genesis.previousHash != expectedGenesis.previousHash ||
		genesis.timestamp != expectedGenesis.timestamp ||
		genesis.transactionRoot != expectedGenesis.transactionRoot ||
		genesis.nonce != expectedGenesis.nonce ||
		genesis.difficulty != expectedGenesis.difficulty ||
		genesis.hash != expectedGenesis.hash || !genesis.transactions.empty()) {
		reason = "genesis block does not match the fixed definition";
		return false;
	}

	const std::set<std::string> knownUsers = userKeysFor(users);
	const Balances initialBalances = balancesFor(users);
	Balances balances = initialBalances;
	std::set<std::string> transactionIds;
	std::set<std::uint64_t> sequences;

	for (std::size_t index = 1; index < chain.size(); ++index) {
		Balances updatedBalances;
		std::set<std::string> updatedTransactionIds;
		std::set<std::uint64_t> updatedSequences;
		if (!verifyBlock(chain[index], chain[index - 1], index, knownUsers,
						 balances, transactionIds, sequences, updatedBalances,
						 updatedTransactionIds, updatedSequences, reason)) {
			return false;
		}
		balances = std::move(updatedBalances);
		transactionIds = std::move(updatedTransactionIds);
		sequences = std::move(updatedSequences);
	}

	resultingBalances = std::move(balances);
	return true;
}

std::vector<BlockSummary> summarizeBlocks(const std::vector<Block>& chain)
{
	std::vector<BlockSummary> summaries;
	summaries.reserve(chain.size() - 1);
	for (std::size_t index = 1; index < chain.size(); ++index) {
		const Block& block = chain[index];
		summaries.push_back({ index, block.transactions.size(), block.previousHash,
							  block.transactionRoot, block.hash, block.timestamp, block.nonce,
							  block.attempts, block.difficulty, block.miningMilliseconds });
	}
	return summaries;
}

}

RunSummary runSimulation()
{
	const auto start = std::chrono::steady_clock::now();
	std::mt19937_64 generator(GENERATION_SEED);
	const std::vector<User> users = generateUsers(generator);
	const Balances initialBalances = balancesFor(users);
	const std::int64_t initialSupply = sumBalances(initialBalances);
	const std::vector<Transaction> transactions = generateTransactions(generator, users, initialBalances);
	const std::set<std::string> knownUsers = userKeysFor(users);

	std::vector<Block> chain;
	chain.push_back(makeGenesisBlock());
	Balances confirmedBalances = initialBalances;
	std::set<std::string> confirmedTransactionIds;
	std::set<std::uint64_t> confirmedSequences;
	std::size_t nextTransaction = 0;

	while (nextTransaction < transactions.size()) {
		const std::size_t count = std::min(MAX_TRANSACTIONS_PER_BLOCK,
										   transactions.size() - nextTransaction);
		std::vector<Transaction> candidateTransactions(
			transactions.begin() + static_cast<std::ptrdiff_t>(nextTransaction),
			transactions.begin() + static_cast<std::ptrdiff_t>(nextTransaction + count));

		Block candidate{ BLOCK_VERSION, chain.back().hash,
						 FIRST_TIMESTAMP + static_cast<std::uint64_t>(chain.size()) * 60,
						 {}, 0, DIFFICULTY, {}, std::move(candidateTransactions), 0, 0.0 };
		if (!calculateTransactionRoot(candidate.transactions, candidate.transactionRoot)) {
			throw std::runtime_error("Generated transaction has an invalid ID encoding.");
		}
		mine(candidate);

		Balances updatedBalances;
		std::set<std::string> updatedTransactionIds;
		std::set<std::uint64_t> updatedSequences;
		std::string reason;
		if (!verifyBlock(candidate, chain.back(), chain.size(), knownUsers,
						 confirmedBalances, confirmedTransactionIds, confirmedSequences,
						 updatedBalances, updatedTransactionIds, updatedSequences, reason)) {
			throw std::runtime_error("Mined block failed validation: " + reason);
		}

		confirmedBalances = std::move(updatedBalances);
		confirmedTransactionIds = std::move(updatedTransactionIds);
		confirmedSequences = std::move(updatedSequences);
		chain.push_back(std::move(candidate));
		nextTransaction += count;
	}

	Balances verifiedBalances;
	std::string reason;
	if (!verifyChain(chain, users, verifiedBalances, reason)) {
		throw std::runtime_error("Final chain validation failed: " + reason);
	}
	const std::int64_t finalSupply = sumBalances(verifiedBalances);
	if (initialSupply != finalSupply || confirmedBalances != verifiedBalances) {
		throw std::runtime_error("Final balances do not match the independently verified chain.");
	}

	const auto stop = std::chrono::steady_clock::now();
	return { users.size(), transactions.size(), confirmedTransactionIds.size(), 0,
			 transactions.size() - confirmedTransactionIds.size(), initialSupply, finalSupply,
			 std::chrono::duration<double>(stop - start).count(), summarizeBlocks(chain) };
}

bool runSelfTests(std::ostream& output)
{
	std::size_t failures = 0;
	const auto check = [&output, &failures](bool passed, const char* description) {
		output << (passed ? "[PASS] " : "[FAIL] ") << description << '\n';
		if (!passed) {
			++failures;
		}
	};

	const std::string digest = hash("v1 deterministic hash test");
	check(digest.size() == 64 && digest == hash("v1 deterministic hash test"),
		  "hash output has fixed length and is deterministic");
	check(digest != hash("v1 deterministic hash test!"), "different inputs produce different test hashes");
	check(serializeTransaction("a12f", "b34e", 100, 5) == "a12f|b34e|100|5",
		  "transaction serialization uses the documented field order");

	const std::vector<Transaction> merkleLeaves{
		makeTransaction("alice", "bob", 1, 101),
		makeTransaction("alice", "carol", 2, 102),
		makeTransaction("bob", "alice", 3, 103),
		makeTransaction("carol", "bob", 4, 104),
		makeTransaction("bob", "carol", 5, 105)
	};
	const auto expectedMerkleRoot = [&merkleLeaves](std::size_t count) {
		std::vector<std::string> level;
		for (std::size_t index = 0; index < count; ++index) {
			level.push_back(merkleLeaves[index].id);
		}
		while (level.size() > 1) {
			std::vector<std::string> parents;
			for (std::size_t index = 0; index < level.size(); index += 2) {
				std::string left;
				std::string right;
				decodeDigest(level[index], left);
				decodeDigest(level[std::min(index + 1, level.size() - 1)], right);
				parents.push_back(hash(left + right));
			}
			level = std::move(parents);
		}
		return level.front();
	};
	for (const std::size_t count : { 1U, 2U, 3U, 5U }) {
		std::string root;
		check(calculateTransactionRoot(std::vector<Transaction>(merkleLeaves.begin(),
			merkleLeaves.begin() + static_cast<std::ptrdiff_t>(count)), root) &&
			root == expectedMerkleRoot(count), "Merkle root matches the documented odd-leaf rule");
	}
	std::string originalRoot;
	std::string reorderedRoot;
	calculateTransactionRoot({ merkleLeaves[0], merkleLeaves[1], merkleLeaves[2] }, originalRoot);
	calculateTransactionRoot({ merkleLeaves[1], merkleLeaves[0], merkleLeaves[2] }, reorderedRoot);
	check(originalRoot != reorderedRoot, "Merkle root changes when transaction order changes");
	Transaction invalidLeaf = merkleLeaves[0];
	invalidLeaf.id = "not-a-hex-digest";
	std::string invalidRoot;
	check(!calculateTransactionRoot({ invalidLeaf }, invalidRoot), "Merkle tree rejects malformed transaction IDs");

	const std::set<std::string> users{ "alice", "bob", "carol" };
	const Balances initial{ { "alice", 100 }, { "bob", 10 }, { "carol", 0 } };
	const std::set<std::string> emptyIds;
	const std::set<std::uint64_t> emptySequences;
	Balances updated;
	std::set<std::string> updatedIds;
	std::set<std::uint64_t> updatedSequences;
	std::string reason;
	const Transaction valid = makeTransaction("alice", "bob", 70, 1);
	check(applyTransactions({ valid }, users, initial, emptyIds, emptySequences,
							updated, updatedIds, updatedSequences, reason) &&
		  updated.at("alice") == 30 && updated.at("bob") == 80 && sumBalances(updated) == 110,
		  "valid transfer updates balances without changing supply");

	const Transaction secondSpend = makeTransaction("alice", "carol", 70, 2);
	check(!applyTransactions({ valid, secondSpend }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason) &&
		  initial.at("alice") == 100 && initial.at("bob") == 10,
		  "overspending within one block is rejected without changing confirmed balances");

	Transaction tampered = valid;
	++tampered.amount;
	check(!applyTransactions({ tampered }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason),
		  "transaction field tampering is rejected by the transaction ID check");

	Block proof{ BLOCK_VERSION, std::string(64, '0'), FIRST_TIMESTAMP + 60,
				 hash(""), 0, 1, {}, {}, 0, 0.0 };
	mine(proof);
	check(verifyProof(proof), "proof of work is recalculated from the serialized header");
	Block changedProof = proof;
	++changedProof.timestamp;
	if (verifyProof(changedProof)) {
		++changedProof.timestamp;
	}
	check(!verifyProof(changedProof), "header modification invalidates the proof of work");

	const RunSummary summary = runSimulation();
	check(summary.userCount == USER_COUNT && summary.generatedTransactionCount == TRANSACTION_COUNT,
		  "simulation generates the specified user and transaction counts");
	check(summary.blocks.size() == TRANSACTION_COUNT / MAX_TRANSACTIONS_PER_BLOCK &&
		  summary.acceptedTransactionCount == TRANSACTION_COUNT &&
		  summary.rejectedTransactionCount == 0 && summary.remainingTransactionCount == 0,
		  "simulation accepts all valid transactions into complete blocks");
	check(summary.initialSupply == summary.finalSupply,
		  "full-chain validation preserves the initial total balance");

	output << (failures == 0 ? "All self-tests passed.\n" :
			   std::to_string(failures) + " self-test(s) failed.\n");
	return failures == 0;
}

void printRunSummary(std::ostream& output, const RunSummary& summary)
{
	output << "Simplified blockchain v0.1\n"
		   << "Seed: 0x" << std::hex << GENERATION_SEED << std::dec << '\n'
		   << "Users: " << summary.userCount << '\n'
		   << "Generated transactions: " << summary.generatedTransactionCount << '\n'
		   << "Accepted transactions: " << summary.acceptedTransactionCount << '\n'
		   << "Rejected transactions: " << summary.rejectedTransactionCount << '\n'
		   << "Remaining transactions: " << summary.remainingTransactionCount << '\n'
		   << "Initial total balance: " << summary.initialSupply << '\n'
		   << "Final total balance: " << summary.finalSupply << '\n'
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
			   << " | mining_ms=" << std::fixed << std::setprecision(3)
			   << block.miningMilliseconds << '\n';
	}

	output << "\nAccepted blocks: " << summary.blocks.size()
		   << "\nElapsed seconds: " << std::fixed << std::setprecision(3)
		   << summary.elapsedSeconds << '\n';
}

}
