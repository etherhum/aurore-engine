#include <aurore/core/utf8.hpp>

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <spawn.h>
#include <stdexcept>
#include <sys/wait.h>
#include <system_error>
#include <unistd.h>
#include <vector>

#include "host_process.hpp"

extern char** environ;

namespace aurore::shader_system {

namespace {

constexpr int kSignalExitBase = 128; // the shells' convention
constexpr mode_t kLogMode = 0644;

void check(int error, const std::string& what) {
    if (error != 0) {
        throw std::runtime_error("aurore::shader_system: failed to start " + what + ": " +
                                 std::generic_category().message(error));
    }
}

// The process gets only its three standard streams, default signals, and a group of its own so
// that a stop also reaches what it started.
struct SpawnOptions {
    posix_spawn_file_actions_t files{};
    posix_spawnattr_t attributes{};

    SpawnOptions() {
        check(posix_spawn_file_actions_init(&files), "a process");
        const int error = posix_spawnattr_init(&attributes);
        if (error != 0) {
            posix_spawn_file_actions_destroy(&files);
        }
        check(error, "a process");
    }
    SpawnOptions(const SpawnOptions&) = delete;
    SpawnOptions& operator=(const SpawnOptions&) = delete;
    SpawnOptions(SpawnOptions&&) = delete;
    SpawnOptions& operator=(SpawnOptions&&) = delete;
    ~SpawnOptions() {
        posix_spawnattr_destroy(&attributes);
        posix_spawn_file_actions_destroy(&files);
    }
};

} // namespace

std::optional<int> run_process(std::span<const std::string> arguments,
                               const std::filesystem::path& log_path, const std::stop_token& stop) {
    std::vector<char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const std::string& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str())); // posix_spawn does not write to it
    }
    argv.push_back(nullptr);

    pid_t pid = 0;
    {
        SpawnOptions options;
        sigset_t none{};
        sigset_t all{};
        sigemptyset(&none);
        sigfillset(&all);
        check(posix_spawn_file_actions_addopen(&options.files, STDIN_FILENO, "/dev/null", O_RDONLY,
                                               0),
              arguments[0]);
        // A file rather than a pipe: nothing has to drain it while the process runs.
        check(posix_spawn_file_actions_addopen(&options.files, STDOUT_FILENO, log_path.c_str(),
                                               O_WRONLY | O_CREAT | O_TRUNC, kLogMode),
              arguments[0]);
        check(posix_spawn_file_actions_adddup2(&options.files, STDOUT_FILENO, STDERR_FILENO),
              arguments[0]);
        short flags = POSIX_SPAWN_SETPGROUP | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF;
#ifdef __APPLE__
        flags |= POSIX_SPAWN_CLOEXEC_DEFAULT;
#endif
        check(posix_spawnattr_setflags(&options.attributes, flags), arguments[0]);
        check(posix_spawnattr_setpgroup(&options.attributes, 0), arguments[0]);
        check(posix_spawnattr_setsigmask(&options.attributes, &none), arguments[0]);
        check(posix_spawnattr_setsigdefault(&options.attributes, &all), arguments[0]);
        check(
            posix_spawnp(&pid, argv[0], &options.files, &options.attributes, argv.data(), environ),
            arguments[0] + " with its log in " + core::to_utf8(log_path));
    }

    {
        // Runs at once when the stop came first.
        const std::stop_callback terminate(stop, [pid] { kill(-pid, SIGKILL); });
        // Leaves the ended process unreaped: its number stays taken until the callback is gone.
        siginfo_t ended{};
        while (waitid(P_PID, static_cast<id_t>(pid), &ended, WEXITED | WNOWAIT) != 0 &&
               errno == EINTR) {
        }
    }
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    if (stop.stop_requested()) {
        return std::nullopt;
    }
    return WIFSIGNALED(status) ? kSignalExitBase + WTERMSIG(status) : WEXITSTATUS(status);
}

} // namespace aurore::shader_system
