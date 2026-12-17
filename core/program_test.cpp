#include "sentinel/core/program.hpp"

#include <catch2/catch_test_macros.hpp>

namespace sentinel::core {
namespace {

constexpr std::size_t kLineLimit = 79;

TEST_CASE("G-code preparation preserves physical line numbers and wire text") {
    const auto result = parse_program(
        "\xEF\xBB\xBF; relief\r\n\r\n g21 (metric) g90\r\n g1 x3 ; move\n", kLineLimit);
    const auto program = std::get<Program>(result);
    REQUIRE(program.lines.size() == 2);
    CHECK(program.lines.at(0).source_line == 3);
    CHECK(program.lines.at(0).text == "G21G90");
    CHECK(program.lines.at(1).source_line == 4);
    CHECK(program.lines.at(1).text == "G1X3");
    CHECK(std::holds_alternative<Failure>(parse_program("G1 X1?\n", kLineLimit)));
    CHECK(std::holds_alternative<Failure>(parse_program("G1 (unterminated\n", kLineLimit)));
}

TEST_CASE("Program limits apply to sendable bytes after stripping comments") {
    constexpr std::size_t limit = 4;
    CHECK(std::holds_alternative<Failure>(parse_program("", limit)));
    CHECK(std::holds_alternative<Failure>(parse_program("\n; blank\n(skip)\n", limit)));
    const auto parsed = parse_program(";skip\n\n g1 (cut) x1 ; end", limit);
    const auto& lines = std::get<Program>(parsed).lines;
    REQUIRE(lines.size() == 1);
    CHECK(lines.front().source_line == 3);
    CHECK(lines.front().text == "G1X1");
    const auto rejected = parse_program(";skip\n\n g1 (cut) x12 ; end", limit);
    CHECK(std::get<Failure>(rejected).detail.starts_with("source line 3 "));
}

TEST_CASE("Signed machine and work frames agree in both directions only with verified evidence") {
    constexpr Coordinates machine{-19, 8, -3, {}};
    constexpr Coordinates offset{-23, 15, -9, {}};
    constexpr Coordinates work{4, -7, 6, {}};
    const auto forward = resolve_frames({machine, {}, offset, false}, true);
    REQUIRE(forward.verified);
    REQUIRE(forward.work);
    CHECK(forward.work.value_or(Coordinates{}).x_mm == work.x_mm);
    CHECK(forward.work.value_or(Coordinates{}).y_mm == work.y_mm);
    CHECK(forward.work.value_or(Coordinates{}).z_mm == work.z_mm);
    const auto reverse = resolve_frames({{}, work, offset, false}, true);
    REQUIRE(reverse.verified);
    REQUIRE(reverse.machine);
    CHECK(reverse.machine.value_or(Coordinates{}).x_mm == machine.x_mm);
    CHECK(reverse.machine.value_or(Coordinates{}).y_mm == machine.y_mm);
    CHECK(reverse.machine.value_or(Coordinates{}).z_mm == machine.z_mm);
    const Coordinates changed{-23, 15, -8, {}};
    CHECK_FALSE(resolve_frames({machine, work, changed, true}, true).verified);
    CHECK_FALSE(resolve_frames({machine, work, offset, true}, false).verified);
    CHECK_FALSE(resolve_frames({machine, work, {}, true}, true).verified);
}

TEST_CASE("Linear coordinates and feeds are normalized while rotary values are preserved") {
    constexpr auto kInchesInMillimeters = 25.4;
    constexpr auto kWorkAngle = 60.0;
    constexpr auto kFeedInMillimeters = 254.0;
    const auto machine = normalize_coordinates({2, 1, 0, 90}, Units::inch);
    const auto offset = normalize_coordinates({1, 1, 0, 30}, Units::inch);
    const auto frames = resolve_frames({machine, std::nullopt, offset, false}, true);
    CHECK(frames.verified);
    CHECK(frames.work.value_or(Coordinates{}).x_mm == kInchesInMillimeters);
    CHECK(frames.work.value_or(Coordinates{}).a == kWorkAngle);
    const auto unverified = resolve_frames({machine, std::nullopt, offset, false}, false);
    CHECK_FALSE(unverified.verified);
    CHECK_FALSE(unverified.work.has_value());
    CHECK_FALSE(resolve_frames({machine, std::nullopt, std::nullopt, false}, true).verified);

    ModalState modes;
    apply_program_modes(modes, "G20G90G17G94G54G01F10S12000M3");
    CHECK(modes.feed_mm_per_min == kFeedInMillimeters);
    CHECK(is_recovery_modal(modes));
    apply_program_modes(modes, "G1Z1A90");
    CHECK_FALSE(is_recovery_modal(modes));
}

}  // namespace
}  // namespace sentinel::core
