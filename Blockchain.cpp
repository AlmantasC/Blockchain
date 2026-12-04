#include "BlockchainModel.h"

#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

int main(int argc, char* argv[])
{
    try {
        if (argc == 2 && std::string(argv[1]) == "--self-test") {
            return blockchain::runSelfTests(std::cout) ? EXIT_SUCCESS : EXIT_FAILURE;
        }
        if (argc == 2 && std::string(argv[1]) == "--help") {
            std::cout << "Usage: Blockchain [--self-test|--help]\n"
                         "Run the deterministic v0.1 blockchain simulation by default.\n";
            return EXIT_SUCCESS;
        }
        if (argc != 1) {
            std::cerr << "Unknown argument. Use --help for usage.\n";
            return EXIT_FAILURE;
        }

        const blockchain::RunSummary summary = blockchain::runSimulation();
        blockchain::printRunSummary(std::cout, summary);
        return EXIT_SUCCESS;
    }
    catch (const std::exception& error) {
        std::cerr << "Simulation failed: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}