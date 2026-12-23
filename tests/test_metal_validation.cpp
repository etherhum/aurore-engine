// How the Metal backend finds the reports of shader validation in the text of stderr. No GPU.

#include <aurore/rhi/device.hpp>

#include <catch2/catch_test_macros.hpp>
#include <string>

#include "log_capture.hpp"
#include "metal_validation.hpp"

using namespace aurore;

namespace {

const std::string kRule(65, '=');

} // namespace

TEST_CASE("a report of Metal's shader validation reaches the engine log once", "[rhi]") {
    const test::LogCapture log(rhi::kValidationLogCategory);
    rhi::MetalValidationReports reports;
    // As Metal writes it, but cut in the middle of a line.
    reports.write("unrelated\n\n" + kRule + "\nInvalid Metal usage: Invalid store in 'dev");
    CHECK(log.count("[error]") == 0);
    reports.write("ice' address space\nMTLBuffer: <no label>, length:256\n\nGPU stack trace:\n");
    CHECK(log.count("[error]") == 0);
    reports.write(kRule + "\nmore text\n");
    CHECK(log.count("[error]") == 1);
    CHECK(log.count("Invalid store in 'device' address space") == 1);
    CHECK(log.count("length:256") == 1);
    CHECK(log.count("unrelated") == 0);
    CHECK(log.count("more text") == 0);

    reports.write(kRule + "\nInvalid Metal usage: second\n" + kRule + "\n");
    CHECK(log.count("[error]") == 2);
}

TEST_CASE("text that is not from Metal does not reach the validation log", "[rhi]") {
    const test::LogCapture log(rhi::kValidationLogCategory);
    rhi::MetalValidationReports reports;
    // One line of '=' alone, then a report: the first must not hide it.
    reports.write("== short\n" + kRule + "\nsome other tool\n");
    reports.write(std::string(200'000, 'x') + "\n");
    CHECK(log.count("[error]") == 0);
    reports.write(kRule + "\nInvalid Metal usage: found\n" + kRule + "\n");
    CHECK(log.count("[error]") == 1);
    CHECK(log.count("some other tool") == 0);
}
