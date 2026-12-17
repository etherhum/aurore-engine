#include "aurore/assets/project.hpp"

#include <aurore/core/utf8.hpp>

#include <fstream>
#include <nlohmann/json.hpp>
#include <system_error>

namespace aurore::assets {

namespace {

std::unexpected<core::Error> fail(const std::filesystem::path& root, const std::string& cause,
                                  core::ErrorCode code = core::ErrorCode::Io) {
    return std::unexpected(core::Error{
        .code = code, .message = "load_project: " + core::to_utf8(root) + ": " + cause});
}

} // namespace

std::expected<Project, core::Error> load_project(const std::filesystem::path& root) {
    std::error_code ec;
    Project project;
    project.root = std::filesystem::absolute(root, ec).lexically_normal();
    if (ec) {
        return fail(root, "cannot resolve the project folder path: " + ec.message());
    }
    // A trailing separator leaves an empty filename component; drop it so root / "Assets" and
    // equality comparisons behave the same with and without it.
    if (!project.root.has_filename()) {
        project.root = project.root.parent_path();
    }

    if (!std::filesystem::is_directory(project.root, ec)) {
        return fail(project.root, "project folder does not exist");
    }

    const std::filesystem::path descriptor_path = project.root / kProjectDescriptorName;
    if (!std::filesystem::is_regular_file(descriptor_path, ec)) {
        return fail(project.root, std::string("missing ") + kProjectDescriptorName +
                                      " (this folder is not an Aurore project)");
    }

    nlohmann::json descriptor;
    {
        std::ifstream file(descriptor_path);
        if (!file.is_open()) {
            return fail(project.root, std::string("cannot open ") + kProjectDescriptorName);
        }
        // The handler only records the message: throwing a new exception (with temporaries) from
        // inside a catch block crashed under clang-cl + ASan on Windows (found by 0020:T001).
        std::string parse_error;
        try {
            descriptor = nlohmann::json::parse(file);
        } catch (const nlohmann::json::exception& e) {
            parse_error = e.what();
        }
        if (!parse_error.empty()) {
            return fail(project.root,
                        std::string(kProjectDescriptorName) + " is not valid JSON: " + parse_error,
                        core::ErrorCode::Parse);
        }
    }

    if (!descriptor.is_object()) {
        return fail(project.root, std::string(kProjectDescriptorName) + " must be a JSON object",
                    core::ErrorCode::Parse);
    }
    const auto version = descriptor.find("format_version");
    if (version == descriptor.end() || !version->is_number_integer()) {
        return fail(project.root, "format_version must be an integer", core::ErrorCode::Invalid);
    }
    if (version->get<long long>() != kProjectFormatVersion) {
        return fail(project.root,
                    "unsupported project format_version " +
                        std::to_string(version->get<long long>()) + " (this build reads " +
                        std::to_string(kProjectFormatVersion) + ")",
                    core::ErrorCode::Unsupported);
    }
    const auto name = descriptor.find("name");
    if (name == descriptor.end() || !name->is_string()) {
        return fail(project.root, "name must be a string", core::ErrorCode::Invalid);
    }
    project.name = name->get<std::string>();

    if (!std::filesystem::is_directory(project.assets_dir(), ec)) {
        return fail(project.root, std::string("missing ") + kProjectAssetsDirName + "/ directory");
    }
    return project;
}

} // namespace aurore::assets
