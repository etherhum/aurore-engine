#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "dispatch.hpp"

int main(int argc, char** argv) {
    const std::vector<std::string> arguments(argv + 1, argv + argc);
    try {
        // The system passes any bytes. The wire takes only UTF-8.
        static_cast<void>(nlohmann::json(arguments).dump());
    } catch (const nlohmann::json::type_error&) {
        std::cout
            << R"({"jsonrpc":"2.0","id":null,"error":{"code":-32602,"message":"Invalid Unicode argument"}})"
            << '\n';
        return 2;
    }
    return aurore::cli::dispatch(arguments, std::cin, std::cout);
}
