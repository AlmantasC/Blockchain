# Simplified Blockchain - v0.1

Repository: <https://github.com/AlmantasC/Blockchain>

This repository implements the first milestone (v0.1) of the simplified blockchain assignment. It is a deterministic, single-process teaching simulation, not Bitcoin or a networked cryptocurrency. Merkle trees, competing miners, transaction fees/rewards, UTXO, signatures, and peer-to-peer networking are outside this version's scope.

## Build and run

Open `Blockchain.slnx` in Visual Studio, select **Debug | x64**, then build and run the `Blockchain` project. From the repository root, run:

```powershell
.\x64\Debug\Blockchain.exe
```

Run the built-in checks with:

```powershell
.\x64\Debug\Blockchain.exe --self-test
```

The default run prints each accepted block's height, transaction count, previous hash, transaction root, block hash, difficulty, nonce, attempts, and mining time, followed by totals. `--help` lists the supported command-line options.

## v0.1 model

- A fixed generator seed (`0x5EED0F1A5C0DE001`) creates 1,000 users with simulated public-key identifiers and initial integer balances from 100 through 1,000,000.
- It creates 10,000 positive transfers between distinct users. Each transaction has `sender`, `receiver`, `amount`, a globally unique `sequence`, and a `transaction_id`. The ID is the custom hash of the UTF-8 bytes for `sender|receiver|amount|sequence`; the ID itself is not included in that input.
- The ledger is an account-balance model. Candidate transfers are checked and applied in order to a temporary balance map. A block is accepted only after its transaction IDs, balances, transaction root, previous-block reference, header, and proof of work have been independently verified. Confirmed balances change only after the whole block passes.
- Each block contains at most 100 transfers. The v0.1 `tx_root` is the hash of the concatenated, fixed-length transaction IDs in block order. The block header is serialized as `version|prev_hash|timestamp|tx_root|nonce|difficulty`.
- A fixed empty genesis block starts the chain and is explicitly exempt from proof of work. Mined blocks use difficulty 3: their recalculated 64-character hexadecimal header hash must begin with `000`. Nonces are tried sequentially from zero.
- Timestamps advance deterministically by 60 seconds per block, so the same seed produces the same transactions and block hashes. Mining durations are measured at runtime and therefore vary.
- There are no fees or mining rewards. Every transfer conserves the total supply; the final chain is replayed and checked before its results are reported.

## Hash function

`mylib.cpp` contains the project's own deterministic, fixed-length 64-hex-character hash function (`hash`, version 1.0). Its parameters are initialized from a fixed seed, making results reproducible. It is a lightweight educational hash, **not a cryptographic hash**; the simulated public keys, transaction IDs, and proof of work must not be used to protect real funds or data.

## Reproducible example

A default run with the committed seed reports:

```text
Users: 1000
Generated transactions: 10000
Accepted transactions: 10000
Rejected transactions: 0
Remaining transactions: 0
Initial total balance: 510248929
Final total balance: 510248929
```

The first mined block begins with this deterministic header summary (the displayed mining time is intentionally omitted because it varies):

```text
Block 1 | transactions=100 | prev_hash=a2b6c4c312c913705df77218394b53414ddd44d1e56df52f7a962d02a77a3e3d | tx_root=29d50ec79fa4a228b884dbaa3f8470a1b42b449c291ae48fd55d0054b94d8ba9 | hash=0009311e232aae1242cd8fc6960d5e69907588dc615dd342c1389da478859fff | difficulty=3 | nonce=261 | attempts=262
```

## Checks

`--self-test` checks deterministic hash output and length, canonical transaction serialization, valid balance transfers, rejection of overspending and tampered transactions, proof-of-work validation, and the complete 1,000-user/10,000-transaction simulation. It verifies all 100 blocks and checks that the initial and final total balances match.

## Version and contribution notes

This snapshot is v0.1 only; later assignment milestones (including Merkle roots and competing block candidates) are not implemented here. GitHub Copilot assisted with implementation, documentation, and verification. Before course submission, the repository owner should add the actual contributor names and their individual contributions, as required by the course.