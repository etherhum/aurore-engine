#include "dispatch.hpp"

#include <chrono>
#include <istream>
#include <nlohmann/json.hpp>
#include <ostream>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "cli.hpp"
#include "golden.hpp"
#include "host.hpp"
#include "mcp_stdio.hpp"
#include "mcp_tools.hpp"
#include "pipe_client.hpp"

namespace aurore::cli {
namespace {

int scenario_run(std::span<const std::string> args, std::ostream& out) {
    using Json = nlohmann::json;
    try {
        if (args.size() < 3 || args[1] != "run" || args.size() % 2 == 0) {
            throw std::invalid_argument("usage: aurore scenario run <file> [--out <dir>] "
                                        "[--project <dir>] [--scene <file>]");
        }
        std::vector<std::string> options{"--scenario", args[2]};
        std::string folder = args[2] + ".out";
        bool explicit_out = false;
        for (std::size_t i = 3; i < args.size(); i += 2) {
            const std::string& flag = args[i];
            if (flag == "--out") {
                explicit_out = true;
                folder = args[i + 1];
            } else if (flag != "--project" && flag != "--scene" && flag != "--fixed-step" &&
                       flag != "--render-size" && flag != "--transient-memory" &&
                       flag != "--async-compute") {
                throw std::invalid_argument("unknown scenario option");
            }
            options.push_back(flag);
            options.push_back(args[i + 1]);
        }
        if (!explicit_out) {
            options.insert(options.end(), {"--out", folder});
        }
        const auto code = launch_editor(options);
        out << Json{{"out", folder}, {"exit_code", code}}.dump() << '\n';
        return code == 0 ? 0 : 1;
    } catch (const std::exception& ex) {
        out << Json{{"error", ex.what()}}.dump() << '\n';
        return 2;
    }
}

} // namespace

int bridge(std::optional<std::uint32_t> pid, std::istream& in, std::ostream& out) {
    McpTools tools;
    return serve_mcp(in, out, [&](std::string_view method, const nlohmann::json& params) {
        // Release the editor's one client slot between calls, but keep the
        // session bound to the first editor even if another starts later.
        std::optional<PipeClient> client;
        // Stdio requests are serialized. Stop issuing new frame probes
        // after this budget so a long wait cannot monopolize the session.
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
        return tools.handle(method, params,
                            [&](std::optional<std::uint32_t>, std::string_view request) {
                                if (std::chrono::steady_clock::now() >= deadline) {
                                    throw std::runtime_error("MCP editor wait timed out");
                                }
                                if (!client) {
                                    pid = client.emplace(pid).pid();
                                }
                                return client->exchange(request);
                            });
    });
}

int dispatch(std::span<const std::string> args, std::istream& in, std::ostream& out) {
    if (!args.empty() && args.front() == "golden") {
        return golden(args, out);
    }
    if (!args.empty() && args.front() == "scenario") {
        return scenario_run(args, out);
    }
    if (args.size() == 1 && args.front() == "mcp") {
        return binary_stdio() ? bridge(std::nullopt, in, out) : 3;
    }
    if (args.size() == 3 && args.front() == "--pid" && args.back() == "mcp") {
        std::optional<std::uint32_t> pid;
        try {
            pid = parse_pid(args[1]);
        } catch (const std::invalid_argument&) {
            // Use the ordinary CLI usage error below.
        }
        if (pid) {
            return binary_stdio() ? bridge(pid, in, out) : 3;
        }
    }
    std::optional<PipeClient> client;
    return run(
        args,
        [&client](std::optional<std::uint32_t> pid, std::string_view request) {
            if (!client) {
                client.emplace(pid);
            }
            return client->exchange(request);
        },
        out);
}

} // namespace aurore::cli
