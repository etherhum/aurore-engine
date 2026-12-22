// A stand-in for the editor's automation (0047:T014): a process with the real endpoint, JSON-RPC,
// command registry and frame thread, but no engine, window or scene. It answers its own commands
// only, so an editor command is unknown here and never reported as done.

#include <chrono>
#include <csignal>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

#include "../editor/automation_pipe.hpp"
#include "mcp_png.hpp"

namespace {

using aurore::editor::CommandResult;
using nlohmann::json;

volatile std::sig_atomic_t interrupted = 0;

CommandResult capture(const json& arguments) {
    const auto text = arguments.at("path").get<std::string>();
    std::ofstream file(std::filesystem::path(std::u8string(text.begin(), text.end())),
                       std::ios::binary);
    file << mcp_test::kPngBytes;
    file.close();
    return file ? CommandResult::success("Wrote the fixture's one-pixel image")
                : CommandResult::failed("Cannot write the image");
}

} // namespace

int main() {
    try {
        std::signal(SIGINT, [](int) { interrupted = 1; });
        std::signal(SIGTERM, [](int) { interrupted = 1; });

        bool quit = false;
        aurore::editor::CommandRegistry registry;
        aurore::editor::add_list_command(registry);
        registry.add({.spec = {.name = "editor.frame",
                               .label = "Frame",
                               .description = "Read the fixture's frame number.",
                               .arguments = {}},
                      .disabled_reason = {},
                      .execute = [](const json&) {
                          return CommandResult::success({}, {{"fixture", true}});
                      }});
        registry.add({.spec = {.name = "fixture.echo",
                               .label = "Echo",
                               .description = "Return the supplied text.",
                               .arguments = {{.name = "text",
                                              .type = aurore::editor::ArgumentType::String,
                                              .required = true,
                                              .description = "Text to return."}}},
                      .disabled_reason = {},
                      .execute = [](const json& arguments) {
                          return CommandResult::success({}, arguments);
                      }});
        registry.add({.spec = {.name = "capture_view",
                               .label = "Capture",
                               .description = "Write a fixed one-pixel PNG.",
                               .arguments = {{.name = "path",
                                              .type = aurore::editor::ArgumentType::Path,
                                              .required = true,
                                              .description = "File to write."}}},
                      .disabled_reason = {},
                      .execute = capture});
        registry.add({.spec = {.name = "fixture.quit",
                               .label = "Quit",
                               .description = "End the fixture.",
                               .arguments = {}},
                      .disabled_reason = {},
                      .execute = [&quit](const json&) {
                          quit = true;
                          return CommandResult::success("Quitting");
                      }});

        aurore::editor::AutomationPipe pipe;
        const std::string& name = pipe.name();
        const auto number = name.find_last_of('-') + 1;
        // One line that a test or a person reads for --pid.
        std::cout << json{{"pid", std::stoul(name.substr(number))}, {"endpoint", name}}.dump()
                  << std::endl;
        while (!quit && interrupted == 0) {
            pipe.drain([&registry](std::string_view method, const json& arguments) {
                return registry.run(method, arguments);
            });
            pipe.finish_frame(true);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
