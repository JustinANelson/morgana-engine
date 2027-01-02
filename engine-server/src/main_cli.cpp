#include "morgana/server/ContentTool.hpp"
#include "morgana/server/ServerStressTool.hpp"

#include <iostream>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    std::vector<std::string> args;
    args.reserve(argc > 1 ? static_cast<size_t>(argc - 1) : 0);
    for (int i = 1; i < argc; ++i) {
        args.emplace_back(argv[i]);
    }
    if (!args.empty() && args[0] == "stress") {
        std::vector<std::string> stressArgs(args.begin() + 1, args.end());
        return morgana::server::tools::runStressCli(stressArgs, std::cout);
    }
    return morgana::server::tools::runContentTool(args, std::cout, std::cerr);
}
