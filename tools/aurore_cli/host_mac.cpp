#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#include <stdexcept>
#include <string_view>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <vector>

#include "host.hpp"

extern char** environ;

namespace aurore::cli {
namespace {

void check(int error) {
    if (error != 0) {
        throw std::runtime_error("cannot launch aurore_editor: " +
                                 std::generic_category().message(error));
    }
}

// The JSON of this tool is alone on stdout. What Metal says before it aborts stays on stderr.
struct SpawnFiles {
    posix_spawn_file_actions_t actions{};

    SpawnFiles() {
        check(posix_spawn_file_actions_init(&actions));
    }
    SpawnFiles(const SpawnFiles&) = delete;
    SpawnFiles& operator=(const SpawnFiles&) = delete;
    ~SpawnFiles() {
        posix_spawn_file_actions_destroy(&actions);
    }
};

} // namespace

std::filesystem::path editor_program() {
    namespace fs = std::filesystem;
    std::uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string module(size, '\0');
    if (_NSGetExecutablePath(module.data(), &size) != 0) {
        throw std::runtime_error("cannot locate aurore");
    }
    const auto dir = fs::canonical(module.c_str()).parent_path();
    for (const auto& editor :
         {dir / "aurore_editor", dir.parent_path().parent_path() / "editor" / "aurore_editor"}) {
        if (fs::is_regular_file(editor)) {
            return editor;
        }
    }
    throw std::runtime_error("cannot find aurore_editor beside aurore or in its build folder");
}

std::uint32_t launch_editor(std::span<const std::string> args) {
    const std::string editor = editor_program().native();
    std::vector<char*> argv{const_cast<char*>(editor.c_str())}; // posix_spawn writes to none
    for (const auto& argument : args) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }
    argv.push_back(nullptr);
#ifndef NDEBUG
    // The editor is of the same build, and Metal reads these before its main (ADR-0051).
    setenv("MTL_DEBUG_LAYER", "1", 0);
    setenv("MTL_SHADER_VALIDATION_REPORT_TO_STDERR", "1", 0);
#endif
    SpawnFiles files;
    check(posix_spawn_file_actions_addopen(&files.actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0));
    check(
        posix_spawn_file_actions_addopen(&files.actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0));
    pid_t pid = 0;
    check(posix_spawn(&pid, editor.c_str(), &files.actions, nullptr, argv.data(), environ));
    int status = 0;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno != EINTR) {
            throw std::runtime_error("cannot read editor exit status");
        }
    }
    if (WIFSIGNALED(status)) {
        throw std::runtime_error(std::string("aurore_editor crashed or was killed: ") +
                                 strsignal(WTERMSIG(status)));
    }
    return static_cast<std::uint32_t>(WEXITSTATUS(status));
}

GoldenSet golden_set() {
    // The rule of the Metal backend (metal_validation.cpp), which gives the editor its value.
    const char* const value = std::getenv("MTL_SHADER_VALIDATION");
    const bool instrumented = value != nullptr && *value != '\0' && std::string_view(value) != "0";
    return {.folder = "metal",
            .not_exact = instrumented ? "shader validation changes some pixels" : ""};
}

bool binary_stdio() {
    return true;
}

} // namespace aurore::cli
