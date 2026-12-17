#include <array>
#include <string>
#include <string_view>
#include <variant>

#include <catch2/catch_test_macros.hpp>

#include "machine_service.hpp"

namespace sentinel::service {
namespace {

struct Example {
    Command command;
    std::string_view name;
    std::string_view payload = "{}";
    bool needs_ids = true;
};

constexpr std::array kRequests{
    Example{Command::discover, "discover", "{}", false},
    Example{Command::status, "status", "{}", false},
    Example{Command::operation, "operation", R"({"operation_id":"op-2"})", false},
    Example{Command::events, "events", R"({"after":7})", false},
    Example{Command::settings, "settings"},
    Example{Command::settings_write, "settings-write", R"({"setting_id":130,"value":-3.75})"},
    Example{Command::checkpoints, "checkpoints", R"({"run_id":"job_1","before_sequence":9})"},
    Example{Command::home, "home"},
    Example{Command::unlock, "unlock"},
    Example{Command::jog, "jog", R"({"axis":"y","distance_mm":-1.25,"feed_mm_per_min":25})"},
    Example{Command::jog_cancel, "jog-cancel"},
    Example{Command::zero, "zero", R"({"axis":"all"})"},
    Example{Command::work_xy, "work-xy", R"({"x_mm":3,"y_mm":-7,"restore":true})"},
    Example{Command::probe_z, "probe-z",
            R"({"travel_mm":5,"feed_mm_per_min":10,"plate_offset_mm":0.5})"},
    Example{Command::run, "run",
            R"({"file":"/a","managed":"marker","entry_x_mm":2,"entry_y_mm":3,"retract_z_mm":1})"},
    Example{Command::hold, "hold"},
    Example{Command::resume, "resume"},
    Example{Command::stop, "stop"},
    Example{Command::abort, "abort"},
    Example{Command::recover_plan, "recover-plan", R"({"run_id":"r","soft":false,"checkpoint":0})"},
    Example{Command::recover_setup, "recover-setup", R"({"plan_id":"p_1"})"},
    Example{Command::recover, "recover", R"({"plan_id":"p_2"})"},
    Example{Command::recover_spindle, "recover-spindle", R"({"plan_id":"p_3"})"},
};

Json envelope(std::string_view name) {
    return {{"command", name}, {"schema_version", 1}, {"request_id", "r-1"}, {"service_id", "S_2"}};
}

void rejects(std::string_view bytes, const std::string& reason) {
    CAPTURE(bytes);
    const auto result = parse_request(bytes);
    const auto* failure = std::get_if<core::Failure>(&result);
    REQUIRE(failure != nullptr);
    CHECK(failure->detail.find(reason) != std::string::npos);
}

void accepts(const Example& example, const Json& input) {
    const auto result = parse_request(input.dump());
    const auto* request = std::get_if<Request>(&result);
    REQUIRE(request != nullptr);
    REQUIRE(request->spec != nullptr);
    CHECK(request->spec->command == example.command);
    CHECK(request->spec->name == example.name);
    CHECK(request->arguments.dump() == Json::parse(example.payload).dump());
    const auto* expected_id = example.needs_ids ? "r-1" : "";
    const auto* expected_service = example.needs_ids ? "S_2" : "";
    CHECK(request->id == expected_id);
    CHECK(request->service_id == expected_service);
}

TEST_CASE("Every command preserves its payload and uses only the required request identities") {
    REQUIRE(core::kCommands.size() == kRequests.size());
    for (const auto& example : kRequests) {
        CAPTURE(example.name);
        auto input = envelope(example.name);
        input["arguments"] = Json::parse(example.payload);
        accepts(example, input);
        input["arguments"]["unexpected"] = 1;
        rejects(input.dump(), "invalid arguments for " + std::string(example.name));
        input["arguments"].erase("unexpected");
        for (const auto* key : {"request_id", "service_id"}) {
            auto omitted = input;
            omitted.erase(key);
            if (example.needs_ids) {
                rejects(omitted.dump(), "request_id and service_id");
            } else {
                accepts(example, omitted);
            }
        }
    }
}

TEST_CASE("Invalid envelopes and malformed command fields are rejected before admission") {
    for (const auto* bytes :
         {"{", "null", "[]", "{}", R"({"command":"status"})", R"({"schema_version":1})",
          R"({"schema_version":2,"command":"status"})",
          R"({"schema_version":"1","command":"status"})",
          R"({"schema_version":1,"command":false})"}) {
        rejects(bytes, "schema version 1");
    }
    rejects(R"({"schema_version":1,"command":"Status"})", "unknown command");
    rejects(R"({"schema_version":1,"command":"status","arguments":[]})",
            "invalid arguments for status");
    struct Invalid {
        std::string_view name;
        std::string_view arguments;
    };
    constexpr std::array invalid{
        Invalid{"settings-write", R"({"setting_id":1})"},
        Invalid{"settings-write", R"({"setting_id":1,"amount":1})"},
        Invalid{"settings-write", R"({"setting_id":1,"value":"2"})"},
        Invalid{"settings-write", R"({"setting_id":1.0,"value":0})"},
        Invalid{"settings-write", R"({"setting_id":-1,"value":0})"},
        Invalid{"settings-write", R"({"setting_id":4294967296,"value":0})"},
        Invalid{"operation", R"({"operation_id":"op 1"})"},
        Invalid{"events", R"({"after":-1})"},
        Invalid{"checkpoints", R"({"run_id":"r","before_sequence":false})"},
        Invalid{"jog", R"({"axis":"all","distance_mm":1})"},
        Invalid{"jog", R"({"axis":"x","distance_mm":1,"feed_mm_per_min":null})"},
        Invalid{"zero", R"({"axis":"a"})"},
        Invalid{"work-xy", R"({"x_mm":1})"},
        Invalid{"probe-z", R"({"travel_mm":1,"feed_mm_per_min":2,"plate_offset_mm":true})"},
        Invalid{"run", R"({"file":"relative"})"},
        Invalid{"run", R"({"file":"/a","managed":"carve","entry_x_mm":2})"},
        Invalid{"recover-plan", R"({"run_id":"x","soft":1})"},
        Invalid{"recover-setup", R"({"plan_id":null})"},
        Invalid{"recover", R"({"plan_id":""})"},
        Invalid{"recover-spindle", R"({"plan_id":"p."})"},
    };
    for (const auto& row : invalid) {
        auto input = envelope(row.name);
        input["arguments"] = Json::parse(row.arguments);
        rejects(input.dump(), "invalid arguments for " + std::string(row.name));
    }
}

TEST_CASE("Version one decoding distinguishes optional fields and unsigned setting numbers") {
    accepts({Command::status, "status", "{}", false},
            Json::parse(R"({"command":"status","schema_version":1.0,"extra":true})"));
    accepts({Command::settings, "settings"}, envelope("settings"));
    for (const auto* payload :
         {R"({"setting_id":0,"value":0})", R"({"setting_id":4294967295,"value":1.5})"}) {
        auto input = envelope("settings-write");
        input["arguments"] = Json::parse(payload);
        accepts({Command::settings_write, "settings-write", payload}, input);
    }
}

void check_identity(std::string_view key, const Json& input, std::string_view expected) {
    const auto result = parse_request(input.dump());
    const auto* request = std::get_if<Request>(&result);
    REQUIRE(request != nullptr);
    const auto& actual = key == "request_id" ? request->id : request->service_id;
    CHECK(actual == expected);
}

TEST_CASE("Both request identifiers accept the last legal byte and reject invalid characters") {
    constexpr std::size_t limit = 128;
    for (const auto* key : {"request_id", "service_id"}) {
        CAPTURE(key);
        auto input = envelope("settings");
        for (const auto length : {limit - 1, limit}) {
            const std::string expected(length, 'x');
            input[key] = expected;
            check_identity(key, input, expected);
        }
        for (const auto& value : Json::array(
                 {"", false, 0, nullptr, "x.", "x y", "x/y", std::string(limit + 1, 'x')})) {
            input[key] = value;
            rejects(input.dump(), "request_id and service_id");
        }
    }
}
}  // namespace
}  // namespace sentinel::service
