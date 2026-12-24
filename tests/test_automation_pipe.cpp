#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "../editor/automation_pipe.hpp"
#include "../editor/automation_rpc.hpp"

namespace {

using aurore::editor::AutomationPipe;
using aurore::editor::CommandResult;
using aurore::editor::kAutomationLimit;
using nlohmann::json;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

struct Close {
    void operator()(HANDLE handle) const {
        CloseHandle(handle);
    }
};
using Handle = std::unique_ptr<void, Close>;

HANDLE open_client(const std::string& name) {
    return CreateFileA(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                       FILE_FLAG_OVERLAPPED, nullptr);
}

Handle connect_client(const AutomationPipe& pipe) {
    const auto deadline = Clock::now() + 5s;
    do {
        const auto client = open_client(pipe.name());
        if (client != INVALID_HANDLE_VALUE) {
            return Handle(client);
        }
        const auto error = GetLastError();
        REQUIRE(error == ERROR_PIPE_BUSY);
        std::this_thread::sleep_for(1ms);
    } while (Clock::now() < deadline);
    throw std::runtime_error("Timed out connecting to the editor pipe");
}

// Keep the event, OVERLAPPED and caller's buffer alive through cancellation.
DWORD complete(HANDLE client, OVERLAPPED& op, BOOL immediate) {
    DWORD bytes = 0;
    if (!immediate) {
        const auto error = GetLastError();
        REQUIRE(error == ERROR_IO_PENDING);
        if (WaitForSingleObject(op.hEvent, 5000) != WAIT_OBJECT_0) {
            CancelIoEx(client, &op);
            GetOverlappedResult(client, &op, &bytes, TRUE);
            FAIL("Timed out waiting for pipe I/O");
        }
    }
    REQUIRE(GetOverlappedResult(client, &op, &bytes, FALSE));
    return bytes;
}

void send_line(HANDLE client, const std::string& text) {
    const Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    REQUIRE(event);
    OVERLAPPED op{};
    op.hEvent = event.get();
    const auto sent = WriteFile(client, text.data(), static_cast<DWORD>(text.size()), nullptr, &op);
    const auto count = complete(client, op, sent);
    REQUIRE(count == text.size());
}

DWORD available(HANDLE client) {
    DWORD bytes = 0;
    REQUIRE(PeekNamedPipe(client, nullptr, 0, nullptr, &bytes, nullptr));
    return bytes;
}

struct Frames {
    AutomationPipe pipe;
    std::uint64_t frame = 0;
    std::uint64_t dispatched = 0;
    bool finishing = false;
    bool captured = false;
    std::vector<std::string> calls;

    json receive(HANDLE client, bool submitted = true) {
        const Handle event(CreateEventW(nullptr, TRUE, FALSE, nullptr));
        REQUIRE(event);
        const auto deadline = Clock::now() + 5s;
        std::string line;
        while (Clock::now() < deadline) {
            ++frame;
            pipe.drain([this](std::string_view name, const json& params) {
                dispatched = frame;
                calls.emplace_back(name);
                captured = finishing;
                return CommandResult::success("ran", params);
            });
            finishing = true;
            pipe.finish_frame(submitted);
            finishing = false;
            const auto ready = available(client);
            if (ready != 0) {
                REQUIRE(line.size() + ready <= kAutomationLimit + 1);
                OVERLAPPED op{};
                op.hEvent = event.get();
                std::string chunk(ready, '\0');
                const auto read = ReadFile(client, chunk.data(), ready, nullptr, &op);
                chunk.resize(complete(client, op, read));
                line += chunk;
                if (line.ends_with('\n')) {
                    return json::parse(line);
                }
            }
            std::this_thread::sleep_for(1ms);
        }
        throw std::runtime_error("No complete response within five seconds");
    }
};

} // namespace

TEST_CASE("The pipe dispatches on frame drain and defers captures until frame completion",
          "[editor][automation][pipe]") {
    Frames frames;
    {
        const auto client = connect_client(frames.pipe);
        send_line(client.get(), R"({"jsonrpc":"2.0","id":9,"method":"probe",)");
        send_line(client.get(), "\"params\":{\"x\":3}}\n");
        CHECK(available(client.get()) == 0);
        const auto reply = frames.receive(client.get());
        REQUIRE(frames.calls == std::vector<std::string>{"probe"});
        CHECK_FALSE(frames.captured);
        CHECK(reply.at("id") == 9);
        CHECK(reply.at("result").at("data").at("x") == 3);
        CHECK(reply.at("frame") == frames.dispatched);
        CHECK(frames.dispatched > 0);
    }
    const auto next = connect_client(frames.pipe);
    send_line(next.get(), R"({"jsonrpc":"2.0","id":"shot","method":"capture_view"})"
                          "\n");
    const auto capture = frames.receive(next.get());
    REQUIRE(frames.calls == std::vector<std::string>{"probe", "capture_view"});
    CHECK(frames.captured);
    CHECK(capture.at("id") == "shot");
    CHECK(capture.at("frame") == frames.dispatched);

    // The whole window waits for the frame like the view, and fails when the frame was skipped.
    send_line(next.get(), R"({"jsonrpc":"2.0","id":10,"method":"editor.capture"})"
                          "\n");
    const auto skipped = frames.receive(next.get(), false);
    CHECK(skipped.at("result").at("status") == "failed");
    CHECK(frames.calls.size() == 2);
}

TEST_CASE("A bad or oversized line leaves the connection usable without dispatching it",
          "[editor][automation][pipe]") {
    Frames frames;
    const auto client = connect_client(frames.pipe);
    send_line(client.get(), "{\n");
    const auto bad = frames.receive(client.get());
    CHECK(bad.at("error").at("code") == -32700);
    CHECK(bad.contains("frame"));
    send_line(client.get(), std::string(kAutomationLimit + 1, ' ') + "\n");
    const auto oversized = frames.receive(client.get());
    CHECK(oversized.at("error").at("code") == -32000);
    CHECK(frames.calls.empty());
    send_line(client.get(), R"({"jsonrpc":"2.0","id":2,"method":"probe"})"
                            "\n");
    const auto valid = frames.receive(client.get());
    CHECK(valid.at("id") == 2);
    CHECK(frames.calls.size() == 1);
}

TEST_CASE("The live pipe grants only the current user access and denies an anonymous client",
          "[editor][automation][pipe]") {
    const AutomationPipe pipe;
    REQUIRE(WaitNamedPipeA(pipe.name().c_str(), 5000));
    REQUIRE(ImpersonateAnonymousToken(GetCurrentThread()));
    const auto denied = open_client(pipe.name());
    const auto error = GetLastError();
    const auto restored = RevertToSelf();
    if (denied != INVALID_HANDLE_VALUE) {
        CloseHandle(denied);
    }
    REQUIRE(restored);
    REQUIRE(denied == INVALID_HANDLE_VALUE);
    CHECK(error == ERROR_ACCESS_DENIED);

    const auto client = connect_client(pipe);
    DWORD needed = 0;
    GetKernelObjectSecurity(client.get(), DACL_SECURITY_INFORMATION, nullptr, 0, &needed);
    REQUIRE(needed != 0);
    std::vector<std::byte> descriptor(needed);
    REQUIRE(GetKernelObjectSecurity(client.get(), DACL_SECURITY_INFORMATION, descriptor.data(),
                                    needed, &needed));
    BOOL present = FALSE;
    BOOL defaulted = FALSE;
    PACL acl = nullptr;
    REQUIRE(GetSecurityDescriptorDacl(descriptor.data(), &present, &acl, &defaulted));
    REQUIRE(present);
    REQUIRE(acl != nullptr);
    REQUIRE(acl->AceCount == 1);
    void* raw = nullptr;
    REQUIRE(GetAce(acl, 0, &raw));
    const auto ace = static_cast<ACCESS_ALLOWED_ACE*>(raw);
    REQUIRE(ace->Header.AceType == ACCESS_ALLOWED_ACE_TYPE);
    HANDLE token = nullptr;
    REQUIRE(OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token));
    const Handle process_token(token);
    alignas(TOKEN_USER) std::array<std::byte, sizeof(TOKEN_USER) + SECURITY_MAX_SID_SIZE> user{};
    REQUIRE(GetTokenInformation(process_token.get(), TokenUser, user.data(),
                                static_cast<DWORD>(user.size()), &needed));
    CHECK(EqualSid(&ace->SidStart, reinterpret_cast<TOKEN_USER*>(user.data())->User.Sid));
}

TEST_CASE("Shutdown cancels an outstanding read from an idle automation client",
          "[editor][automation][pipe]") {
    auto pipe = std::make_unique<AutomationPipe>();
    const auto client = connect_client(*pipe);
    send_line(client.get(), "partial");
    const auto start = Clock::now();
    pipe.reset();
    CHECK(Clock::now() - start < 5s);
}

#endif
