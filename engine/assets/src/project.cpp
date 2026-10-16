#include "aurore/assets/project.hpp"

#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <system_error>

namespace aurore::assets {

namespace {

[[noreturn]] void fail(const std::filesystem::path& root, const std::string& cause) {
    throw std::runtime_error("load_project: " + root.string() + ": " + cause);
}

} // namespace

Project load_project(const std::filesystem::path& root) {
    std::error_code ec;
    Project project;
    project.root = std::filesystem::absolute(root, ec).lexically_normal();
    if (ec) {
        fail(root, "cannot resolve the project folder path: " + ec.message());
    }
    // A trailing separator leaves an empty filename component; drop it so root / "Assets" and
    // equality comparisons behave the same with and without it.
    if (!project.root.has_filename()) {
        project.root = project.root.parent_path();
    }

    if (!std::filesystem::is_directory(project.root, ec)) {
        fail(project.root, "project folder does not exist");
    }

    const std::filesystem::path descriptor_path = project.root / kProjectDescriptorName;
    if (!std::filesystem::is_regular_file(descriptor_path, ec)) {
        fail(project.root, std::string("missing ") + kProjectDescriptorName +
                               " (this folder is not an Aurore project)");
    }

    nlohmann::json descriptor;
    {
        std::ifstream file(descriptor_path);
        if (!file.is_open()) {
            fail(project.root, std::string("cannot open ") + kProjectDescriptorName);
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
            fail(project.root,
                 std::string(kProjectDescriptorName) + " is not valid JSON: " + parse_error);
        }
    }

    if (!descriptor.is_object()) {
        fail(project.root, std::string(kProjectDescriptorName) + " must be a JSON object");
    }
    const auto version = descriptor.find("format_version");
    if (version == descriptor.end() || !version->is_number_integer()) {
        fail(project.root, "format_version must be an integer");
    }
    if (version->get<long long>() != kProjectFormatVersion) {
        fail(project.root, "unsupported project format_version " +
                               std::to_string(version->get<long long>()) + " (this build reads " +
                               std::to_string(kProjectFormatVersion) + ")");
    }
    const auto name = descriptor.find("name");
    if (name == descriptor.end() || !name->is_string()) {
        fail(project.root, "name must be a string");
    }
    project.name = name->get<std::string>();

    if (!std::filesystem::is_directory(project.assets_dir(), ec)) {
        fail(project.root, std::string("missing ") + kProjectAssetsDirName + "/ directory");
    }
    return project;
}

} // namespace aurore::assets
