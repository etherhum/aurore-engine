#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <iostream>
#include <string>
#include <utility>
#include <vector>

#include "dispatch.hpp"

// Read the wide command line directly so paths and JSON survive a non-UTF-8
// Windows ANSI code page. The wire and redirected stdout are always UTF-8.
int wmain(int argc, wchar_t** argv) {
    std::vector<std::string> arguments;
    for (int i = 1; i < argc; ++i) {
        const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1, nullptr,
                                               0, nullptr, nullptr);
        std::string text(static_cast<std::size_t>(length), '\0');
        if (length <= 0 || !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1,
                                                text.data(), length, nullptr, nullptr)) {
            std::cout
                << R"({"jsonrpc":"2.0","id":null,"error":{"code":-32602,"message":"Invalid Unicode argument"}})"
                << '\n';
            return 2;
        }
        text.pop_back();
        arguments.push_back(std::move(text));
    }
    return aurore::cli::dispatch(arguments, std::cin, std::cout);
}
