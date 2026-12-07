#include "BlockchainModel.h"

#include "mylib.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <future>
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
constexpr std::size_t CANDIDATE_COUNT = 5;
constexpr unsigned DIFFICULTY = 3;
constexpr std::uint32_t BLOCK_VERSION = 3;
constexpr std::uint64_t GENERATION_SEED = 0x5EED0F1A5C0DE001ULL;
constexpr std::uint64_t FIRST_TIMESTAMP = 1800000000ULL;
constexpr std::int64_t MAX_GENERATED_AMOUNT = 1000;

struct User {
	std::string name;
	std::string publicKey;
	std::int64_t initialBalance;
};

struct TransactionInput {
	std::string transactionId;
	std::uint32_t outputIndex;
};

struct TransactionOutput {
	std::string recipient;
	std::int64_t amount;

	bool operator==(const TransactionOutput& other) const
	{
		return recipient == other.recipient && amount == other.amount;
	}
};

struct Transaction {
	std::string sender;
	std::uint64_t sequence;
	std::vector<TransactionInput> inputs;
	std::vector<TransactionOutput> outputs;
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

struct Outpoint {
	std::string transactionId;
	std::uint32_t outputIndex;

	bool operator<(const Outpoint& other) const
	{
		return transactionId < other.transactionId ||
			(transactionId == other.transactionId && outputIndex < other.outputIndex);
	}

	bool operator==(const Outpoint& other) const
	{
		return transactionId == other.transactionId && outputIndex == other.outputIndex;
	}
};

using UtxoSet = std::map<Outpoint, TransactionOutput>;

std::string serializeTransaction(const std::string& sender,
								 const std::vector<TransactionInput>& inputs,
								 const std::vector<TransactionOutput>& outputs,
								 std::uint64_t sequence)
{
	std::string serialized = sender + "|" + std::to_string(sequence) + "|" +
		std::to_string(inputs.size());
	for (const TransactionInput& input : inputs) {
		serialized += "|" + input.transactionId + ":" + std::to_string(input.outputIndex);
	}
	serialized += "|" + std::to_string(outputs.size());
	for (const TransactionOutput& output : outputs) {
		serialized += "|" + output.recipient + ":" + std::to_string(output.amount);
	}
	return serialized;
}

Transaction makeTransaction(const std::string& sender,
								 std::vector<TransactionInput> inputs,
								 std::vector<TransactionOutput> outputs,
								 std::uint64_t sequence)
{
	Transaction transaction{ sender, sequence, std::move(inputs), std::move(outputs), {} };
	transaction.id = hash(serializeTransaction(sender, transaction.inputs,
		transaction.outputs, sequence));
	return transaction;
}

std::string genesisTransactionId(const std::string& publicKey)
{
	return hash("genesis-utxo|" + std::to_string(GENERATION_SEED) + "|" + publicKey);
}

UtxoSet initialUtxoSet(const std::vector<User>& users)
{
	UtxoSet utxos;
	for (const User& user : users) {
		const Outpoint outpoint{ genesisTransactionId(user.publicKey), 0 };
		if (!utxos.emplace(outpoint, TransactionOutput{ user.publicKey, user.initialBalance }).second) {
			throw std::runtime_error("Generated duplicate genesis UTXO.");
		}
	}
	return utxos;
}

Balances balancesFromUtxos(const UtxoSet& utxos)
{
	Balances balances;
	for (const auto& entry : utxos) {
		std::int64_t& balance = balances[entry.second.recipient];
		if (entry.second.amount < 0 ||
			balance > std::numeric_limits<std::int64_t>::max() - entry.second.amount) {
			throw std::runtime_error("UTXO balance is negative or exceeds the supported range.");
		}
		balance += entry.second.amount;
	}
	return balances;
}

std::int64_t sumUtxos(const UtxoSet& utxos)
{
	std::int64_t total = 0;
	for (const auto& entry : utxos) {
		if (entry.second.amount < 0 || total > std::numeric_limits<std::int64_t>::max() - entry.second.amount) {
			throw std::runtime_error("UTXO total is negative or exceeds the supported range.");
		}
		total += entry.second.amount;
	}
	return total;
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

enum class TransactionApplyResult {
	applied,
	deferred,
	invalid
};

TransactionApplyResult applyTransaction(const Transaction& transaction,
										const std::set<std::string>& knownUsers,
										UtxoSet& utxos,
										std::set<std::string>& transactionIds,
										std::set<std::uint64_t>& sequences,
										std::string& reason)
{
	if (transaction.sender.empty() || knownUsers.count(transaction.sender) == 0 ||
		transaction.inputs.empty() || transaction.outputs.empty()) {
		reason = "transaction has an unknown sender or empty inputs/outputs";
		return TransactionApplyResult::invalid;
	}
	if (transaction.id != hash(serializeTransaction(transaction.sender, transaction.inputs,
		transaction.outputs, transaction.sequence))) {
		reason = "transaction ID does not match its fields";
		return TransactionApplyResult::invalid;
	}
	if (transactionIds.count(transaction.id) != 0 || sequences.count(transaction.sequence) != 0) {
		reason = "duplicate transaction ID or sequence";
		return TransactionApplyResult::invalid;
	}

	std::set<Outpoint> uniqueInputs;
	std::vector<UtxoSet::const_iterator> spentOutputs;
	spentOutputs.reserve(transaction.inputs.size());
	std::int64_t inputTotal = 0;
	for (const TransactionInput& input : transaction.inputs) {
		const Outpoint outpoint{ input.transactionId, input.outputIndex };
		if (!uniqueInputs.insert(outpoint).second) {
			reason = "transaction spends the same outpoint more than once";
			return TransactionApplyResult::invalid;
		}
		const auto found = utxos.find(outpoint);
		if (found == utxos.end()) {
			reason = "transaction input is not currently unspent";
			return TransactionApplyResult::deferred;
		}
		if (found->second.recipient != transaction.sender || found->second.amount <= 0 ||
			inputTotal > std::numeric_limits<std::int64_t>::max() - found->second.amount) {
			reason = "transaction input is not owned by its sender or exceeds the supported range";
			return TransactionApplyResult::invalid;
		}
		inputTotal += found->second.amount;
		spentOutputs.push_back(found);
	}

	std::int64_t outputTotal = 0;
	std::size_t paymentOutputs = 0;
	std::size_t changeOutputs = 0;
	for (const TransactionOutput& output : transaction.outputs) {
		if (output.amount <= 0 || knownUsers.count(output.recipient) == 0 ||
			outputTotal > std::numeric_limits<std::int64_t>::max() - output.amount) {
			reason = "transaction has an invalid recipient or output amount";
			return TransactionApplyResult::invalid;
		}
		outputTotal += output.amount;
		if (output.recipient == transaction.sender) {
			++changeOutputs;
		}
		else {
			++paymentOutputs;
		}
	}
	if (inputTotal != outputTotal || paymentOutputs != 1 || changeOutputs > 1) {
		reason = "transaction inputs and outputs do not balance or transfer exactly once";
		return TransactionApplyResult::invalid;
	}

	for (std::size_t index = 0; index < transaction.outputs.size(); ++index) {
		const Outpoint outpoint{ transaction.id, static_cast<std::uint32_t>(index) };
		if (utxos.count(outpoint) != 0) {
			reason = "transaction creates an outpoint that already exists";
			return TransactionApplyResult::invalid;
		}
	}
	for (const auto& spentOutput : spentOutputs) {
		utxos.erase(spentOutput->first);
	}
	for (std::size_t index = 0; index < transaction.outputs.size(); ++index) {
		const Outpoint outpoint{ transaction.id, static_cast<std::uint32_t>(index) };
		utxos.emplace(outpoint, transaction.outputs[index]);
	}
	transactionIds.insert(transaction.id);
	sequences.insert(transaction.sequence);
	return TransactionApplyResult::applied;
}

bool applyTransactions(const std::vector<Transaction>& transactions,
					   const std::set<std::string>& knownUsers,
					   const UtxoSet& confirmedUtxos,
					   const std::set<std::string>& confirmedTransactionIds,
					   const std::set<std::uint64_t>& confirmedSequences,
				   UtxoSet& resultingUtxos,
				   std::set<std::string>& resultingTransactionIds,
				   std::set<std::uint64_t>& resultingSequences,
				   std::string& reason)
{
	UtxoSet candidateUtxos = confirmedUtxos;
	std::set<std::string> candidateTransactionIds = confirmedTransactionIds;
	std::set<std::uint64_t> candidateSequences = confirmedSequences;
	for (const Transaction& transaction : transactions) {
		const std::int64_t beforeSupply = sumUtxos(candidateUtxos);
		const TransactionApplyResult result = applyTransaction(transaction, knownUsers,
			candidateUtxos, candidateTransactionIds, candidateSequences, reason);
		if (result != TransactionApplyResult::applied) {
			if (result == TransactionApplyResult::deferred) {
				reason = "block contains a missing or already-spent transaction input";
			}
			return false;
		}
		if (sumUtxos(candidateUtxos) != beforeSupply) {
			reason = "transaction changed the total UTXO supply";
			return false;
		}
	}
	resultingUtxos = std::move(candidateUtxos);
	resultingTransactionIds = std::move(candidateTransactionIds);
	resultingSequences = std::move(candidateSequences);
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
												  const UtxoSet& initialUtxos)
{
	std::vector<Transaction> transactions;
	transactions.reserve(TRANSACTION_COUNT);
	Balances generationBalances = balancesFromUtxos(initialUtxos);
	UtxoSet generationUtxos = initialUtxos;
	std::map<std::string, std::vector<Outpoint>> outputsByOwner;
	std::vector<std::string> publicKeys;
	publicKeys.reserve(users.size());
	for (const User& user : users) {
		publicKeys.push_back(user.publicKey);
		outputsByOwner[user.publicKey].push_back({ genesisTransactionId(user.publicKey), 0 });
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
		const std::string& sender = publicKeys[senderIndex];
		const std::string& receiver = publicKeys[receiverIndex];

		std::vector<TransactionInput> inputs;
		std::int64_t inputTotal = 0;
		for (const Outpoint& outpoint : outputsByOwner.at(sender)) {
			const auto unspent = generationUtxos.find(outpoint);
			if (unspent == generationUtxos.end()) {
				continue;
			}
			inputs.push_back({ outpoint.transactionId, outpoint.outputIndex });
			inputTotal += unspent->second.amount;
			if (inputTotal >= amount) {
				break;
			}
		}
		if (inputTotal < amount) {
			throw std::runtime_error("Generated sender balance has no matching spendable UTXOs.");
		}

		std::vector<TransactionOutput> outputs{ { receiver, amount } };
		const std::int64_t change = inputTotal - amount;
		if (change > 0) {
			outputs.push_back({ sender, change });
		}
		Transaction transaction = makeTransaction(sender, std::move(inputs), std::move(outputs), sequence);
		for (const TransactionInput& input : transaction.inputs) {
			generationUtxos.erase({ input.transactionId, input.outputIndex });
		}
		for (std::size_t outputIndex = 0; outputIndex < transaction.outputs.size(); ++outputIndex) {
			const Outpoint outpoint{ transaction.id, static_cast<std::uint32_t>(outputIndex) };
			if (!generationUtxos.emplace(outpoint, transaction.outputs[outputIndex]).second) {
				throw std::runtime_error("Generated duplicate transaction output.");
			}
			outputsByOwner[transaction.outputs[outputIndex].recipient].push_back(outpoint);
		}
		generationBalances[sender] -= amount;
		generationBalances[receiver] += amount;
		transactions.push_back(std::move(transaction));
	}
	if (sumUtxos(generationUtxos) != sumUtxos(initialUtxos)) {
		throw std::runtime_error("Transaction generation changed the total UTXO supply.");
	}
	return transactions;
}

std::vector<Transaction> selectCandidateTransactions(
	const std::vector<Transaction>& pool,
	const std::set<std::string>& knownUsers,
	const UtxoSet& confirmedUtxos,
	const std::set<std::string>& confirmedTransactionIds,
	const std::set<std::uint64_t>& confirmedSequences,
	std::mt19937_64& generator)
{
	std::vector<std::size_t> order(pool.size());
	for (std::size_t index = 0; index < order.size(); ++index) {
		order[index] = index;
	}
	std::shuffle(order.begin(), order.end(), generator);

	UtxoSet candidateUtxos = confirmedUtxos;
	std::set<std::string> candidateIds = confirmedTransactionIds;
	std::set<std::uint64_t> candidateSequences = confirmedSequences;
	std::vector<bool> processed(pool.size(), false);
	std::vector<Transaction> selected;
	selected.reserve(std::min(pool.size(), MAX_TRANSACTIONS_PER_BLOCK));

	bool madeProgress = true;
	while (madeProgress && selected.size() < MAX_TRANSACTIONS_PER_BLOCK) {
		madeProgress = false;
		for (const std::size_t index : order) {
			if (processed[index] || selected.size() == MAX_TRANSACTIONS_PER_BLOCK) {
				continue;
			}
			std::string reason;
			const TransactionApplyResult result = applyTransaction(pool[index], knownUsers,
				candidateUtxos, candidateIds, candidateSequences, reason);
			if (result == TransactionApplyResult::invalid) {
				throw std::runtime_error("Transaction pool contains an invalid transaction: " + reason);
			}
			if (result == TransactionApplyResult::deferred) {
				continue;
			}
			processed[index] = true;
			selected.push_back(pool[index]);
			madeProgress = true;
		}
	}
	return selected;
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

Block prepareCandidateBlock(std::vector<Transaction> transactions,
								const std::string& previousHash,
								std::size_t height)
{
	Block candidate{ BLOCK_VERSION, previousHash,
		FIRST_TIMESTAMP + static_cast<std::uint64_t>(height) * 60,
		{}, 0, DIFFICULTY, {}, std::move(transactions), 0, 0.0 };
	if (!calculateTransactionRoot(candidate.transactions, candidate.transactionRoot)) {
		throw std::runtime_error("Candidate transaction has an invalid ID encoding.");
	}
	return candidate;
}

Block makeCandidateBlock(std::vector<Transaction> transactions,
							 const std::string& previousHash,
							 std::size_t height)
{
	Block candidate = prepareCandidateBlock(std::move(transactions), previousHash, height);
	mine(candidate);
	return candidate;
}

void mineCandidates(std::vector<Block>& candidates)
{
	std::vector<std::future<void>> workers;
	workers.reserve(candidates.size());
	for (std::size_t index = 0; index < candidates.size(); ++index) {
		Block* candidate = &candidates[index];
		workers.push_back(std::async(std::launch::async, [candidate] { mine(*candidate); }));
	}
	for (std::future<void>& worker : workers) {
		worker.get();
	}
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
				 const UtxoSet& confirmedUtxos,
				 const std::set<std::string>& confirmedTransactionIds,
				 const std::set<std::uint64_t>& confirmedSequences,
				 UtxoSet& resultingUtxos,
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

	UtxoSet candidateUtxos;
	std::set<std::string> candidateTransactionIds;
	std::set<std::uint64_t> candidateSequences;
	if (!applyTransactions(block.transactions, knownUsers, confirmedUtxos,
						   confirmedTransactionIds, confirmedSequences,
						   candidateUtxos, candidateTransactionIds, candidateSequences, reason)) {
		return false;
	}
	if (sumUtxos(candidateUtxos) != sumUtxos(confirmedUtxos)) {
		reason = "block changed the total UTXO supply";
		return false;
	}

	resultingUtxos = std::move(candidateUtxos);
	resultingTransactionIds = std::move(candidateTransactionIds);
	resultingSequences = std::move(candidateSequences);
	return true;
}

bool verifyChain(const std::vector<Block>& chain,
				 const std::vector<User>& users,
				 UtxoSet& resultingUtxos,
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
	UtxoSet utxos = initialUtxoSet(users);
	std::set<std::string> transactionIds;
	std::set<std::uint64_t> sequences;

	for (std::size_t index = 1; index < chain.size(); ++index) {
		UtxoSet updatedUtxos;
		std::set<std::string> updatedTransactionIds;
		std::set<std::uint64_t> updatedSequences;
		if (!verifyBlock(chain[index], chain[index - 1], index, knownUsers,
						 utxos, transactionIds, sequences, updatedUtxos,
						 updatedTransactionIds, updatedSequences, reason)) {
			return false;
		}
		utxos = std::move(updatedUtxos);
		transactionIds = std::move(updatedTransactionIds);
		sequences = std::move(updatedSequences);
	}

	resultingUtxos = std::move(utxos);
	return true;
}

std::vector<BlockSummary> summarizeBlocks(
	const std::vector<Block>& chain,
	const std::vector<std::vector<CandidateSummary>>& candidatesByBlock)
{
	std::vector<BlockSummary> summaries;
	summaries.reserve(chain.size() - 1);
	for (std::size_t index = 1; index < chain.size(); ++index) {
		const Block& block = chain[index];
		const std::vector<CandidateSummary>& candidates = candidatesByBlock[index - 1];
		double totalMiningMilliseconds = 0.0;
		for (const CandidateSummary& candidate : candidates) {
			totalMiningMilliseconds += candidate.miningMilliseconds;
		}
		summaries.push_back({ index, block.transactions.size(), block.previousHash,
							  block.transactionRoot, block.hash, block.timestamp, block.nonce,
							  block.attempts, block.difficulty, totalMiningMilliseconds, candidates });
	}
	return summaries;
}

}

RunSummary runSimulation()
{
	const auto start = std::chrono::steady_clock::now();
	std::mt19937_64 generator(GENERATION_SEED);
	const std::vector<User> users = generateUsers(generator);
	const UtxoSet initialUtxos = initialUtxoSet(users);
	const std::int64_t initialSupply = sumUtxos(initialUtxos);
	const std::vector<Transaction> transactions = generateTransactions(generator, users, initialUtxos);
	const std::set<std::string> knownUsers = userKeysFor(users);

	std::vector<Block> chain;
	chain.push_back(makeGenesisBlock());
	UtxoSet confirmedUtxos = initialUtxos;
	std::set<std::string> confirmedTransactionIds;
	std::set<std::uint64_t> confirmedSequences;
	std::vector<Transaction> pool = transactions;
	std::vector<std::vector<CandidateSummary>> candidatesByBlock;

	while (!pool.empty()) {
		std::vector<Block> candidates;
		candidates.reserve(CANDIDATE_COUNT);
		std::vector<std::size_t> candidateSummaryIndexes;
		candidateSummaryIndexes.reserve(CANDIDATE_COUNT);
		std::vector<CandidateSummary> candidateSummaries;
		candidateSummaries.reserve(CANDIDATE_COUNT);

		for (std::size_t index = 0; index < CANDIDATE_COUNT; ++index) {
			std::vector<Transaction> selected = selectCandidateTransactions(
				pool, knownUsers, confirmedUtxos, confirmedTransactionIds,
				confirmedSequences, generator);
			if (selected.empty()) {
				candidateSummaries.push_back({ index + 1, 0, chain.back().hash,
					FIRST_TIMESTAMP + static_cast<std::uint64_t>(chain.size()) * 60,
					DIFFICULTY, {}, {}, 0, 0, 0.0, false, false,
					"no currently spendable transactions" });
				continue;
			}

			Block candidate = prepareCandidateBlock(std::move(selected), chain.back().hash, chain.size());
			candidateSummaryIndexes.push_back(candidateSummaries.size());
			candidateSummaries.push_back({ index + 1, candidate.transactions.size(),
				candidate.previousHash, candidate.timestamp, candidate.difficulty,
				candidate.transactionRoot, {}, 0, 0, 0.0, false, false, "mining pending" });
			candidates.push_back(std::move(candidate));
		}

		mineCandidates(candidates);
		for (std::size_t index = 0; index < candidates.size(); ++index) {
			const Block& candidate = candidates[index];
			UtxoSet candidateUtxos;
			std::set<std::string> candidateTransactionIds;
			std::set<std::uint64_t> candidateSequences;
			std::string reason;
			if (!verifyBlock(candidate, chain.back(), chain.size(), knownUsers,
							 confirmedUtxos, confirmedTransactionIds, confirmedSequences,
							 candidateUtxos, candidateTransactionIds, candidateSequences, reason)) {
				throw std::runtime_error("Candidate block failed validation: " + reason);
			}
			CandidateSummary& summary = candidateSummaries[candidateSummaryIndexes[index]];
			summary.hash = candidate.hash;
			summary.nonce = candidate.nonce;
			summary.attempts = candidate.attempts;
			summary.miningMilliseconds = candidate.miningMilliseconds;
			summary.valid = true;
			summary.validationMessage.clear();
		}

		std::size_t winningCandidate = candidates.size();
		for (std::size_t index = 0; index < candidates.size(); ++index) {
			if (winningCandidate == candidates.size() ||
				candidates[index].hash < candidates[winningCandidate].hash) {
				winningCandidate = index;
			}
		}
		if (winningCandidate == candidates.size()) {
			break;
		}

		const Block& winner = candidates[winningCandidate];
		UtxoSet updatedUtxos;
		std::set<std::string> updatedTransactionIds;
		std::set<std::uint64_t> updatedSequences;
		std::string reason;
		if (!verifyBlock(winner, chain.back(), chain.size(), knownUsers,
						 confirmedUtxos, confirmedTransactionIds, confirmedSequences,
						 updatedUtxos, updatedTransactionIds, updatedSequences, reason)) {
			throw std::runtime_error("Winning candidate failed final validation: " + reason);
		}

		candidateSummaries[candidateSummaryIndexes[winningCandidate]].winner = true;
		std::set<std::string> includedTransactionIds;
		for (const Transaction& transaction : winner.transactions) {
			includedTransactionIds.insert(transaction.id);
		}
		pool.erase(std::remove_if(pool.begin(), pool.end(), [&includedTransactionIds](const Transaction& transaction) {
			return includedTransactionIds.count(transaction.id) != 0;
		}), pool.end());

		confirmedUtxos = std::move(updatedUtxos);
		confirmedTransactionIds = std::move(updatedTransactionIds);
		confirmedSequences = std::move(updatedSequences);
		chain.push_back(std::move(candidates[winningCandidate]));
		candidatesByBlock.push_back(std::move(candidateSummaries));
	}

	UtxoSet verifiedUtxos;
	std::string reason;
	if (!verifyChain(chain, users, verifiedUtxos, reason)) {
		throw std::runtime_error("Final chain validation failed: " + reason);
	}
	const std::int64_t finalSupply = sumUtxos(verifiedUtxos);
	if (initialSupply != finalSupply || confirmedUtxos != verifiedUtxos) {
		throw std::runtime_error("Final UTXO state does not match the independently verified chain.");
	}

	const auto stop = std::chrono::steady_clock::now();
	return { users.size(), transactions.size(), confirmedTransactionIds.size(), 0,
			 pool.size(), initialSupply, finalSupply,
			 std::chrono::duration<double>(stop - start).count(), summarizeBlocks(chain, candidatesByBlock) };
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
	check(serializeTransaction("a12f", { { "b34e", 2 } }, { { "c56d", 100 } }, 5) ==
		  "a12f|5|1|b34e:2|1|c56d:100",
		  "transaction serialization uses the documented UTXO field order");

	const auto makeMerkleLeaf = [](const std::string& sender, const std::string& receiver,
								   std::uint64_t sequence) {
		return makeTransaction(sender, { { "fixture-" + std::to_string(sequence), 0 } },
			{ { receiver, 1 } }, sequence);
	};
	const std::vector<Transaction> merkleLeaves{
		makeMerkleLeaf("alice", "bob", 101),
		makeMerkleLeaf("alice", "carol", 102),
		makeMerkleLeaf("bob", "alice", 103),
		makeMerkleLeaf("carol", "bob", 104),
		makeMerkleLeaf("bob", "carol", 105)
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
	const UtxoSet initial{
		{ { "genesis-alice", 0 }, { "alice", 100 } },
		{ { "genesis-bob", 0 }, { "bob", 10 } },
		{ { "genesis-carol", 0 }, { "carol", 0 } }
	};
	const std::set<std::string> emptyIds;
	const std::set<std::uint64_t> emptySequences;
	UtxoSet updated;
	std::set<std::string> updatedIds;
	std::set<std::uint64_t> updatedSequences;
	std::string reason;
	const Transaction valid = makeTransaction("alice", { { "genesis-alice", 0 } },
		{ { "bob", 70 }, { "alice", 30 } }, 1);
	check(applyTransactions({ valid }, users, initial, emptyIds, emptySequences,
							updated, updatedIds, updatedSequences, reason) &&
		  updated.count({ valid.id, 0 }) == 1 && updated.count({ valid.id, 1 }) == 1 &&
		  balancesFromUtxos(updated).at("alice") == 30 &&
		  balancesFromUtxos(updated).at("bob") == 80 && sumUtxos(updated) == 110,
		  "valid UTXO transfer updates outputs without changing supply");

	const Transaction secondSpend = makeTransaction("alice", { { "genesis-alice", 0 } },
		{ { "carol", 70 }, { "alice", 30 } }, 2);
	check(!applyTransactions({ valid, secondSpend }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason) &&
		  initial.count({ "genesis-alice", 0 }) == 1 && sumUtxos(initial) == 110,
		  "a double-spend within one block is rejected without changing confirmed UTXOs");

	const Transaction duplicateInput = makeTransaction("alice",
		{ { "genesis-alice", 0 }, { "genesis-alice", 0 } }, { { "bob", 200 } }, 3);
	check(!applyTransactions({ duplicateInput }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason),
		  "duplicate inputs are rejected");
	const Transaction wrongOwner = makeTransaction("alice", { { "genesis-bob", 0 } },
		{ { "carol", 10 } }, 4);
	check(!applyTransactions({ wrongOwner }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason),
		  "spending an output owned by another user is rejected");
	const Transaction unbalanced = makeTransaction("alice", { { "genesis-alice", 0 } },
		{ { "bob", 99 } }, 5);
	check(!applyTransactions({ unbalanced }, users, initial, emptyIds, emptySequences,
							 updated, updatedIds, updatedSequences, reason),
		  "transactions that create or destroy value are rejected");

	const Transaction parent = valid;
	const Transaction child = makeTransaction("bob", { { parent.id, 0 } },
		{ { "carol", 50 }, { "bob", 20 } }, 6);
	UtxoSet dependencyUtxos = initial;
	std::set<std::string> dependencyIds;
	std::set<std::uint64_t> dependencySequences;
	check(applyTransaction(child, users, dependencyUtxos, dependencyIds,
						   dependencySequences, reason) == TransactionApplyResult::deferred &&
		  applyTransaction(parent, users, dependencyUtxos, dependencyIds,
						   dependencySequences, reason) == TransactionApplyResult::applied &&
		  applyTransaction(child, users, dependencyUtxos, dependencyIds,
						   dependencySequences, reason) == TransactionApplyResult::applied &&
		  sumUtxos(dependencyUtxos) == 110,
		  "dependent transactions defer until their parent output is available");
	std::mt19937_64 dependencyGenerator(17);
	const std::vector<Transaction> selectedDependencies = selectCandidateTransactions(
		{ child, parent }, users, initial, emptyIds, emptySequences, dependencyGenerator);
	check(selectedDependencies.size() == 2 && selectedDependencies[0].id == parent.id &&
		  selectedDependencies[1].id == child.id,
		  "candidate selection retries deferred transactions after selecting their parent");

	const Block genesis = makeGenesisBlock();
	std::vector<Block> sequentialCandidates;
	std::vector<Block> parallelCandidates;
	for (const Transaction& transaction : merkleLeaves) {
		sequentialCandidates.push_back(prepareCandidateBlock({ transaction }, genesis.hash, 1));
		parallelCandidates.push_back(prepareCandidateBlock({ transaction }, genesis.hash, 1));
	}
	for (Block& candidate : sequentialCandidates) {
		mine(candidate);
	}
	mineCandidates(parallelCandidates);
	bool parallelMiningIsDeterministic = sequentialCandidates.size() == parallelCandidates.size();
	for (std::size_t index = 0; index < sequentialCandidates.size(); ++index) {
		parallelMiningIsDeterministic = parallelMiningIsDeterministic &&
			sequentialCandidates[index].hash == parallelCandidates[index].hash &&
			sequentialCandidates[index].nonce == parallelCandidates[index].nonce &&
			sequentialCandidates[index].attempts == parallelCandidates[index].attempts;
	}
	check(parallelMiningIsDeterministic,
		  "parallel candidate mining matches sequential proof-of-work results");

	const Block candidateA = makeCandidateBlock({ valid }, genesis.hash, 1);
	const Block candidateB = makeCandidateBlock({ secondSpend }, genesis.hash, 1);
	UtxoSet candidateAUtxos;
	UtxoSet candidateBUtxos;
	std::set<std::string> candidateAIds;
	std::set<std::string> candidateBIds;
	std::set<std::uint64_t> candidateASequences;
	std::set<std::uint64_t> candidateBSequences;
	const bool candidateAValid = verifyBlock(candidateA, genesis, 1, users, initial,
		emptyIds, emptySequences, candidateAUtxos, candidateAIds, candidateASequences, reason);
	const bool candidateBValid = verifyBlock(candidateB, genesis, 1, users, initial,
		emptyIds, emptySequences, candidateBUtxos, candidateBIds, candidateBSequences, reason);
	check(candidateAValid && candidateBValid && candidateA.previousHash == candidateB.previousHash &&
		candidateA.timestamp == candidateB.timestamp && initial.count({ "genesis-alice", 0 }) == 1 &&
		candidateAIds != candidateBIds,
		"competing candidates validate from the same confirmed UTXO state");

	Block tamperedBlock = candidateA;
	++tamperedBlock.transactions.front().outputs.front().amount;
	UtxoSet rejectedUtxos;
	std::set<std::string> rejectedIds;
	std::set<std::uint64_t> rejectedSequences;
	check(!verifyBlock(tamperedBlock, genesis, 1, users, initial, emptyIds, emptySequences,
		rejectedUtxos, rejectedIds, rejectedSequences, reason),
		"block transaction tampering is rejected when its Merkle root no longer matches");
	Block incorrectLink = candidateA;
	incorrectLink.previousHash = hash("unrelated previous block");
	check(!verifyBlock(incorrectLink, genesis, 1, users, initial, emptyIds, emptySequences,
		rejectedUtxos, rejectedIds, rejectedSequences, reason),
		"a candidate with an incorrect previous-block link is rejected");

	Block duplicateBlock = makeCandidateBlock({ valid, valid }, genesis.hash, 1);
	check(!verifyBlock(duplicateBlock, genesis, 1, users, initial, emptyIds, emptySequences,
		rejectedUtxos, rejectedIds, rejectedSequences, reason),
		"duplicate transactions in a candidate block are rejected");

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
	check(summary.blocks.size() >= TRANSACTION_COUNT / MAX_TRANSACTIONS_PER_BLOCK &&
		summary.acceptedTransactionCount == TRANSACTION_COUNT &&
		summary.rejectedTransactionCount == 0 && summary.remainingTransactionCount == 0,
		"five-candidate simulation eventually accepts every valid transaction");
	bool allBlocksHaveFiveCandidates = !summary.blocks.empty();
	for (const BlockSummary& block : summary.blocks) {
		std::size_t winners = 0;
		std::string lowestCandidateHash;
		for (const CandidateSummary& candidate : block.candidates) {
			winners += candidate.winner ? 1U : 0U;
			allBlocksHaveFiveCandidates = allBlocksHaveFiveCandidates && candidate.valid &&
				candidate.transactionCount > 0 && candidate.transactionCount <= MAX_TRANSACTIONS_PER_BLOCK &&
				candidate.previousHash == block.previousHash && candidate.timestamp == block.timestamp &&
				candidate.difficulty == block.difficulty && hasLeadingZeroes(candidate.hash, DIFFICULTY);
			if (lowestCandidateHash.empty() || candidate.hash < lowestCandidateHash) {
				lowestCandidateHash = candidate.hash;
			}
		}
		const auto winningSummary = std::find_if(block.candidates.begin(), block.candidates.end(),
			[](const CandidateSummary& candidate) { return candidate.winner; });
		allBlocksHaveFiveCandidates = allBlocksHaveFiveCandidates &&
			block.candidates.size() == CANDIDATE_COUNT && winners == 1 &&
			winningSummary != block.candidates.end() && winningSummary->hash == lowestCandidateHash &&
			winningSummary->hash == block.hash;
	}
	check(allBlocksHaveFiveCandidates, "each accepted block validates five candidates and selects one winner");
	check(summary.initialSupply == summary.finalSupply,
		"full-chain validation preserves the initial UTXO supply");

	output << (failures == 0 ? "All self-tests passed.\n" :
			   std::to_string(failures) + " self-test(s) failed.\n");
	return failures == 0;
}

void printRunSummary(std::ostream& output, const RunSummary& summary)
{
	output << "Simplified blockchain v0.21\n"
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
