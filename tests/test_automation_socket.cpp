// The Unix socket between the editor and the CLI on macOS: framing, who is admitted, and teardown.

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

#include "../editor/automation_pipe.hpp"
#include "../editor/automation_rpc.hpp"
#include "../editor/automation_socket.hpp"
#include "../editor/automation_transport.hpp"
#include "../tools/aurore_cli/pipe_client_mac.hpp"

namespace {

using namespace aurore::editor;
using aurore::cli::connect_editor_socket;
using aurore::cli::PipeClient;
using Catch::Matchers::ContainsSubstring;
using nlohmann::json;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

// Short: a socket address holds 103 bytes, fewer than the scratch folder of the other tests.
struct Folder {
    fs::path path;
    Folder() {
        std::string name = "/tmp/aurore-XXXXXX";
        REQUIRE(mkdtemp(name.data()) != nullptr);
        path = name;
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
};

const auto kSelf = static_cast<std::uint32_t>(getpid());

SocketOptions in(const fs::path& directory, std::chrono::milliseconds timeout = 10s) {
    return {.directory = directory, .timeout = timeout};
}

FileDescriptor raw_client(const fs::path& directory) {
    auto socket = open_socket();
    REQUIRE(connect_socket(socket.get(), endpoint_path(directory, kSelf)) == 0);
    return socket;
}

void send_text(const FileDescriptor& socket, std::string_view text) {
    REQUIRE(send_all(socket.get(), text, SocketClock::now() + 5s));
}

// Whether the other end closed without sending anything.
bool closed(const FileDescriptor& socket) {
    std::array<char, 64> bytes{};
    return receive_some(socket.get(), bytes, SocketClock::now() + 5s) == 0U;
}

std::string call(int id, std::string_view method, json params = json::object()) {
    return json{{"jsonrpc", "2.0"}, {"id", id}, {"method", method}, {"params", std::move(params)}}
        .dump();
}

struct Frames {
    AutomationPipe pipe;
    std::vector<std::string> calls;
    bool finishing = false;
    bool captured = false;

    explicit Frames(SocketOptions options) : pipe(open_socket_transport(std::move(options))) {}

    void step(bool submitted = true) {
        pipe.drain([this](std::string_view name, const json& params) {
            calls.emplace_back(name);
            captured = finishing;
            return CommandResult::success("ran", params);
        });
        finishing = true;
        pipe.finish_frame(submitted);
        finishing = false;
    }

    json receive(const FileDescriptor& client, bool submitted = true) {
        const auto deadline = SocketClock::now() + 5s;
        std::string line;
        while (SocketClock::now() < deadline) {
            step(submitted);
            std::array<char, 4096> chunk{};
            const auto count = receive_some(client.get(), chunk, SocketClock::now() + 1ms);
            if (count) {
                REQUIRE(*count != 0);
                line.append(chunk.data(), *count);
                if (line.ends_with('\n')) {
                    return json::parse(line);
                }
            }
        }
        throw std::runtime_error("No complete response within five seconds");
    }

    // Runs frames on this thread while `work` uses the endpoint from another.
    template <typename Work> void during(Work work) {
        std::atomic_bool done = false;
        std::exception_ptr error;
        std::thread client([&] {
            try {
                work();
            } catch (...) {
                error = std::current_exception();
            }
            done = true;
        });
        while (!done) {
            step();
            std::this_thread::sleep_for(1ms);
        }
        client.join();
        if (error) {
            std::rethrow_exception(error);
        }
    }
};

// Another process with a listening endpoint in `directory`.
class OtherProcess {
public:
    explicit OtherProcess(const fs::path& directory) {
        std::array<int, 2> ready{};
        REQUIRE(pipe(ready.data()) == 0);
        pid_ = fork();
        REQUIRE(pid_ >= 0);
        if (pid_ == 0) {
            const int listener = socket(AF_UNIX, SOCK_STREAM, 0);
            const auto path = endpoint_path(directory, static_cast<std::uint32_t>(getpid()));
            const char ok = bind_socket(listener, path) == 0 && listen(listener, 4) == 0 ? 1 : 0;
            static_cast<void>(write(ready[1], &ok, 1));
            for (;;) {
                pause();
            }
        }
        char ok = 0;
        const auto count = read(ready[0], &ok, 1);
        close(ready[0]);
        close(ready[1]);
        REQUIRE(count == 1);
        REQUIRE(ok == 1);
    }
    OtherProcess(const OtherProcess&) = delete;
    OtherProcess& operator=(const OtherProcess&) = delete;
    ~OtherProcess() {
        end();
    }

    void end() {
        if (pid_ > 0) {
            kill(pid_, SIGKILL);
            waitpid(pid_, nullptr, 0);
            pid_ = 0;
        }
    }
    std::uint32_t pid() const {
        return static_cast<std::uint32_t>(pid_);
    }

private:
    pid_t pid_ = 0;
};

mode_t mode(const fs::path& path) {
    struct stat info{};
    REQUIRE(lstat(path.c_str(), &info) == 0);
    return info.st_mode & 0777;
}

} // namespace

TEST_CASE("The socket dispatches on frame drain and defers captures until frame completion",
          "[automation][socket]") {
    const Folder folder;
    Frames frames(in(folder.path));
    {
        const auto client = raw_client(folder.path);
        send_text(client, R"({"jsonrpc":"2.0","id":9,"method":"probe",)");
        std::this_thread::sleep_for(20ms);
        send_text(client, "\"params\":{\"x\":3}}\n");
        // Nothing runs outside a frame.
        std::array<char, 1> byte{};
        CHECK(receive_some(client.get(), byte, SocketClock::now() + 50ms).error() ==
              std::errc::timed_out);
        const auto reply = frames.receive(client);
        CHECK(frames.calls == std::vector<std::string>{"probe"});
        CHECK_FALSE(frames.captured);
        CHECK(reply.at("id") == 9);
        CHECK(reply.at("result").at("data").at("x") == 3);
        CHECK(reply.at("frame") > 0);
    }
    const auto next = raw_client(folder.path);
    send_text(next, call(1, "capture_view") + "\n");
    CHECK(frames.receive(next).at("result").at("status") == "ok");
    CHECK(frames.captured);
    send_text(next, call(2, "capture_view") + "\n");
    CHECK(frames.receive(next, false).at("result").at("status") == "failed");
    CHECK(frames.calls.size() == 2);
}

TEST_CASE("A malformed or oversized line leaves the socket usable without running anything",
          "[automation][socket]") {
    const Folder folder;
    Frames frames(in(folder.path));
    const auto client = raw_client(folder.path);
    send_text(client, "{\n");
    CHECK(frames.receive(client).at("error").at("code") == -32700);
    send_text(client, std::string(kAutomationLimit + 1, ' ') + "\n");
    CHECK(frames.receive(client).at("error").at("code") == -32000);
    CHECK(frames.calls.empty());

    // A response larger than the socket's buffers arrives whole.
    const std::string text(700'000, 'x');
    send_text(client, call(2, "probe", {{"text", text}}) + "\n");
    CHECK(frames.receive(client).at("result").at("data").at("text") == text);
}

TEST_CASE("The endpoint is private to the user and removed with its owner",
          "[automation][socket]") {
    const Folder folder;
    const auto directory = folder.path / "new";
    const auto endpoint = endpoint_path(directory, kSelf);
    {
        const Frames frames(in(directory));
        CHECK(frames.pipe.name() == endpoint.native());
        CHECK(mode(directory) == 0700);
        CHECK(mode(endpoint) == 0600);
        CHECK(fs::is_socket(endpoint));
    }
    CHECK_FALSE(fs::exists(endpoint));

    const auto standard = automation_directory();
    CHECK(standard.is_absolute());
    CHECK(endpoint_path(standard, 4'294'967'295U).native().size() < 104);
    CHECK_THROWS_AS(open_socket_transport(in(folder.path / std::string(100, 'x'))),
                    std::system_error);
}

TEST_CASE("Both ends refuse a folder that another user could have prepared",
          "[automation][socket]") {
    const Folder folder;
    const auto check_refused = [](const fs::path& directory) {
        CAPTURE(directory);
        CHECK_THROWS_AS(open_socket_transport(in(directory)), std::runtime_error);
        CHECK_THROWS_AS(connect_editor_socket(kSelf, in(directory), 0ms), std::runtime_error);
        CHECK_THROWS_AS(connect_editor_socket(std::nullopt, in(directory), 0ms),
                        std::runtime_error);
    };
    const auto shared = folder.path / "shared";
    fs::create_directory(shared);
    for (const mode_t open : {0701, 0710, 0740, 0777}) {
        REQUIRE(chmod(shared.c_str(), open) == 0);
        check_refused(shared);
        CHECK_THROWS_WITH(connect_editor_socket(kSelf, in(shared), 0ms),
                          ContainsSubstring("Unsafe"));
    }
    CHECK(fs::is_empty(shared));
    REQUIRE(chmod(shared.c_str(), 0700) == 0);

    const auto link = folder.path / "link";
    fs::create_directory_symlink(shared, link);
    check_refused(link);
    CHECK(fs::is_empty(shared));

    const auto file = folder.path / "file";
    std::ofstream(file) << "text";
    check_refused(file);
    check_refused("/usr"); // root's
}

TEST_CASE("A peer of another user is refused by both ends before any message",
          "[automation][socket]") {
    // Only the expected user changes: a second account is not available to a test.
    const Folder folder;
    const uid_t other = geteuid() + 1;
    SECTION("the editor drops the client and does not read its request") {
        auto options = in(folder.path);
        options.peer = other;
        Frames frames(options);
        const auto client = raw_client(folder.path);
        static_cast<void>(send_all(client.get(), call(1, "probe") + "\n", SocketClock::now() + 1s));
        CHECK(closed(client));
        for (int i = 0; i < 20; ++i) {
            frames.step();
            std::this_thread::sleep_for(1ms);
        }
        CHECK(frames.calls.empty());
    }
    SECTION("the client leaves without sending its request") {
        Frames frames(in(folder.path));
        auto options = in(folder.path);
        options.peer = other;
        CHECK_THROWS_WITH(connect_editor_socket(kSelf, options), ContainsSubstring("another user"));
        CHECK_THROWS_WITH(connect_editor_socket(std::nullopt, options),
                          ContainsSubstring("another user"));
        frames.during([&] {
            PipeClient client(connect_editor_socket(kSelf, in(folder.path)));
            static_cast<void>(client.exchange(call(1, "mine")));
        });
        CHECK(frames.calls == std::vector<std::string>{"mine"});
    }
}

TEST_CASE("An endpoint replaces only what a dead process left at its own name",
          "[automation][socket]") {
    const Folder folder;
    const auto endpoint = endpoint_path(folder.path, kSelf);
    SECTION("a stale socket") {
        {
            const auto dead = open_socket();
            REQUIRE(bind_socket(dead.get(), endpoint) == 0);
        }
        REQUIRE(fs::is_socket(endpoint));
        Frames frames(in(folder.path));
        frames.during([&] {
            PipeClient client(connect_editor_socket(kSelf, in(folder.path)));
            CHECK(json::parse(client.exchange(call(1, "probe"))).contains("result"));
        });
    }
    SECTION("a live endpoint is kept and still serves") {
        Frames frames(in(folder.path));
        CHECK_THROWS_AS(open_socket_transport(in(folder.path)), std::system_error);
        frames.during([&] {
            PipeClient client(connect_editor_socket(kSelf, in(folder.path)));
            CHECK(json::parse(client.exchange(call(1, "probe"))).contains("result"));
        });
    }
    SECTION("another file or a link is kept") {
        const auto target = folder.path / "target";
        std::ofstream(target) << "text";
        fs::create_symlink(target, endpoint);
        CHECK_THROWS_AS(open_socket_transport(in(folder.path)), std::system_error);
        CHECK(fs::is_symlink(endpoint));
        CHECK(fs::file_size(target) == 4);
    }
    SECTION("a file that took the name is not removed on teardown") {
        {
            const Frames frames(in(folder.path));
            fs::remove(endpoint);
            std::ofstream(endpoint) << "text";
        }
        CHECK(fs::exists(endpoint));
    }
}

TEST_CASE("Without a PID the client needs exactly one live endpoint", "[automation][socket]") {
    const Folder folder;
    CHECK_THROWS_WITH(connect_editor_socket(std::nullopt, in(folder.path)),
                      ContainsSubstring("No running editor"));
    CHECK_THROWS_WITH(connect_editor_socket(std::nullopt, in(folder.path / "missing")),
                      ContainsSubstring("No running editor"));
    CHECK_FALSE(fs::exists(folder.path / "missing"));

    OtherProcess other(folder.path);
    const auto stale = endpoint_path(folder.path, other.pid());
    CHECK(connect_editor_socket(std::nullopt, in(folder.path))->pid() == other.pid());
    std::ofstream(folder.path / "editor-x.sock") << "text";
    std::ofstream(folder.path / "editor-.sock") << "text";
    {
        const Frames frames(in(folder.path));
        CHECK_THROWS_WITH(connect_editor_socket(std::nullopt, in(folder.path)),
                          ContainsSubstring("Multiple editors"));
        CHECK(connect_editor_socket(other.pid(), in(folder.path))->pid() == other.pid());
        CHECK(connect_editor_socket(kSelf, in(folder.path))->pid() == kSelf);

        // Its owner died: the file refuses connections, is skipped and stays.
        other.end();
        CHECK(connect_editor_socket(std::nullopt, in(folder.path))->pid() == kSelf);
        CHECK_THROWS_WITH(connect_editor_socket(endpoint_pid(stale), in(folder.path), 50ms),
                          ContainsSubstring("unavailable"));
        CHECK(fs::exists(stale));
    }
    CHECK(fs::exists(stale));
}

TEST_CASE("An endpoint under the name of another process is refused", "[automation][socket]") {
    const Folder folder;
    const Frames frames(in(folder.path));
    const auto wrong = kSelf + 1;
    fs::create_hard_link(endpoint_path(folder.path, kSelf), endpoint_path(folder.path, wrong));
    CHECK_THROWS_WITH(connect_editor_socket(wrong, in(folder.path)),
                      ContainsSubstring("does not match"));
}

TEST_CASE("A client waits for an editor that is still starting", "[automation][socket]") {
    const Folder folder;
    std::unique_ptr<Frames> frames;
    std::unique_ptr<aurore::cli::Connection> connection;
    {
        const std::jthread client(
            [&] { connection = connect_editor_socket(kSelf, in(folder.path / "later"), 5s); });
        std::this_thread::sleep_for(60ms);
        frames = std::make_unique<Frames>(in(folder.path / "later"));
    }
    REQUIRE(connection);
    CHECK(connection->pid() == kSelf);
}

TEST_CASE("Silent and stuck clients are dropped after a bounded time", "[automation][socket]") {
    const Folder folder;
    const bool unread_response = GENERATE(false, true);
    CAPTURE(unread_response);
    // One limit covers a request and its response. A busy machine can need more than 100 ms to send
    // the long request, and must not be dropped before the response that nobody reads.
    Frames frames(in(folder.path, unread_response ? 2s : 100ms));
    FileDescriptor stuck;
    if (unread_response) {
        stuck = raw_client(folder.path);
        send_text(stuck, call(1, "probe", {{"text", std::string(700'000, 'x')}}) + "\n");
        const auto deadline = SocketClock::now() + 5s;
        while (frames.calls.empty() && SocketClock::now() < deadline) {
            frames.step();
            std::this_thread::sleep_for(1ms);
        }
        REQUIRE(frames.calls.size() == 1);
    } else {
        const auto silent = raw_client(folder.path);
        send_text(silent, R"({"jsonrpc")");
        CHECK(closed(silent));
        CHECK(frames.calls.empty());
    }
    frames.during([&] {
        PipeClient next(connect_editor_socket(kSelf, in(folder.path)));
        CHECK(json::parse(next.exchange(call(2, "next"))).contains("result"));
    });
    CHECK(frames.calls.back() == "next");
}

TEST_CASE("A client that stops waiting closes its session and its queued request never runs",
          "[automation][socket]") {
    const Folder folder;
    Frames frames(in(folder.path));
    // The first client holds the one slot, so the second one stays in the queue.
    auto busy = raw_client(folder.path);
    send_text(busy, call(1, "busy") + "\n");
    CHECK(frames.receive(busy).contains("result"));
    {
        PipeClient impatient(connect_editor_socket(kSelf, in(folder.path)), 50ms);
        CHECK_THROWS_WITH(impatient.exchange(call(2, "abandoned")), ContainsSubstring("timed out"));
        CHECK_THROWS_WITH(impatient.exchange(call(3, "again")), ContainsSubstring("closed"));
    }
    busy = {};
    frames.during([&] {
        PipeClient next(connect_editor_socket(kSelf, in(folder.path)));
        CHECK(json::parse(next.exchange(call(4, "next"))).contains("result"));
    });
    CHECK(frames.calls == std::vector<std::string>{"busy", "next"});

    // One that leaves while its command waits for a frame does not disturb the next.
    {
        const auto leaving = raw_client(folder.path);
        send_text(leaving, call(5, "leaving") + "\n");
        std::this_thread::sleep_for(20ms);
    }
    frames.during([&] {
        PipeClient next(connect_editor_socket(kSelf, in(folder.path)));
        CHECK(json::parse(next.exchange(call(6, "last"))).contains("result"));
    });
    CHECK(frames.calls.back() == "last");
}

TEST_CASE("The client refuses incomplete, excessive and trailing replies", "[automation][socket]") {
    const Folder folder;
    const auto listener = open_socket();
    REQUIRE(bind_socket(listener.get(), endpoint_path(folder.path, kSelf)) == 0);
    REQUIRE(listen(listener.get(), 1) == 0);
    const auto exchange = [&](const std::string& reply) {
        PipeClient client(connect_editor_socket(kSelf, in(folder.path)));
        std::thread editor([&] {
            const FileDescriptor accepted(accept(listener.get(), nullptr, nullptr));
            configure_socket(accepted.get());
            std::array<char, 256> request{};
            static_cast<void>(receive_some(accepted.get(), request, SocketClock::now() + 5s));
            static_cast<void>(send_all(accepted.get(), reply, SocketClock::now() + 5s));
        });
        struct Join {
            std::thread& thread;
            ~Join() {
                thread.join();
            }
        } const join{editor};
        return client.exchange("{}");
    };
    CHECK(exchange("{}\r\n") == "{}");
    CHECK_THROWS_WITH(exchange("{"), ContainsSubstring("disconnected"));
    CHECK_THROWS_WITH(exchange("{}\n{}\n"), ContainsSubstring("Unexpected bytes"));
    CHECK_THROWS_WITH(exchange(std::string(kAutomationLimit + 2, 'x')), ContainsSubstring("limit"));
    CHECK_THROWS(PipeClient(connect_editor_socket(kSelf, in(folder.path))).exchange("{}\n{}"));
}

TEST_CASE("Shutdown ends every wait at once and removes the endpoint", "[automation][socket]") {
    const Folder folder;
    auto frames = std::make_unique<Frames>(in(folder.path));
    std::vector<FileDescriptor> clients;
    SECTION("no client") {}
    SECTION("a partial request") {
        clients.push_back(raw_client(folder.path));
        send_text(clients.back(), "partial");
    }
    SECTION("a request that no frame ran") {
        clients.push_back(raw_client(folder.path));
        send_text(clients.back(), call(1, "probe") + "\n");
    }
    SECTION("a response that is not read, and others waiting") {
        clients.push_back(raw_client(folder.path));
        send_text(clients.back(), call(1, "probe", {{"text", std::string(700'000, 'x')}}) + "\n");
        const auto deadline = SocketClock::now() + 5s;
        while (frames->calls.empty() && SocketClock::now() < deadline) {
            frames->step();
        }
        for (int i = 0; i < 3; ++i) {
            clients.push_back(raw_client(folder.path));
        }
    }
    std::this_thread::sleep_for(20ms);
    const auto start = SocketClock::now();
    frames.reset();
    CHECK(SocketClock::now() - start < 2s);
    CHECK_FALSE(fs::exists(endpoint_path(folder.path, kSelf)));
}

TEST_CASE("The response to the last command survives an immediate shutdown",
          "[automation][socket]") {
    const Folder folder;
    for (int i = 0; i < 50; ++i) {
        auto frames = std::make_unique<Frames>(in(folder.path));
        const auto client = raw_client(folder.path);
        send_text(client, call(i, "file.quit") + "\n");
        while (frames->calls.empty()) {
            frames->step();
        }
        frames.reset();
        std::array<char, 1024> reply{};
        const auto count = receive_some(client.get(), reply, SocketClock::now() + 5s);
        REQUIRE(count.value_or(0) > 0);
        CHECK(json::parse(std::string_view(reply.data(), *count)).at("id") == i);
    }
}

TEST_CASE("Clients that connect during a shutdown fail or are served, and never hang",
          "[automation][socket]") {
    const Folder folder;
    for (int round = 0; round < 20; ++round) {
        auto frames = std::make_unique<Frames>(in(folder.path));
        std::atomic_int ended = 0;
        std::vector<std::jthread> clients;
        clients.reserve(4);
        for (int i = 0; i < 4; ++i) {
            clients.emplace_back([&] {
                try {
                    for (;;) {
                        PipeClient client(connect_editor_socket(kSelf, in(folder.path), 0ms), 5s);
                        static_cast<void>(client.exchange(call(1, "probe")));
                    }
                } catch (const std::runtime_error&) {
                    ++ended;
                }
            });
        }
        for (int i = 0; i < round; ++i) {
            frames->step();
            std::this_thread::sleep_for(200us);
        }
        const auto start = SocketClock::now();
        frames.reset();
        clients.clear();
        CHECK(ended == 4);
        CHECK(SocketClock::now() - start < 4s);
        CHECK(fs::is_empty(folder.path));
    }
}
