#include "sentinel/io/local_ipc.hpp"

#include <array>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

#include <boost/asio/local/stream_protocol.hpp>
#include <boost/asio/write.hpp>
#include <catch2/catch_test_macros.hpp>

#include "temporary_directory.hpp"

namespace sentinel::tests {
namespace {

using namespace std::chrono_literals;
using Protocol = boost::asio::local::stream_protocol;
constexpr std::size_t kRequestBytes = 16384;
constexpr std::size_t kResponseBytes = 262144;

std::string respond(io::LocalServer::ClientId /*client*/, std::string request) {
    if (request == "large") {
        return std::string(kResponseBytes - 1, 'v');
    }
    if (request == "overflow") {
        return std::string(kResponseBytes, 'x');
    }
    return request;
}

TEST_CASE("Local exchanges count the delimiter in both request and response limits") {
    TemporaryDirectory directory;
    const auto endpoint = directory.path() / "control.sock";
    boost::asio::io_context loop;
    io::LocalServer server(loop, respond, [](auto) {});
    REQUIRE_FALSE(server.listen(endpoint));
    using Perms = std::filesystem::perms;
    CHECK((std::filesystem::status(endpoint).permissions() & Perms::all) ==
          (Perms::owner_read | Perms::owner_write));
    std::jthread worker([&loop](const std::stop_token& stop) {
        while (!stop.stop_requested()) {
            loop.run_for(10ms);
        }
    });
    io::LocalClient client(endpoint);
    const std::string maximum(kRequestBytes - 1, 'u');
    CHECK(std::holds_alternative<core::Failure>(client.exchange(maximum + "x")));
    CHECK(std::holds_alternative<core::Failure>(client.exchange("two\nlines")));
    CHECK(std::get<std::string>(client.exchange(maximum)) == maximum);
    CHECK(std::get<std::string>(client.exchange("large")) == std::string(kResponseBytes - 1, 'v'));
}

TEST_CASE("An oversized response closes the socket without sending a partial frame") {
    TemporaryDirectory directory;
    const auto endpoint = directory.path() / "control.sock";
    boost::asio::io_context loop;
    io::LocalServer server(loop, respond, [](auto) {});
    REQUIRE_FALSE(server.listen(endpoint));
    Protocol::socket socket(loop);
    socket.connect(Protocol::endpoint(endpoint.string()));
    boost::asio::write(socket, boost::asio::buffer(std::string{"overflow\n"}));
    std::array<char, 1> data{};
    bool observed = false;
    socket.async_read_some(boost::asio::buffer(data),
                           [&observed](boost::system::error_code error, std::size_t count) {
                               CHECK(error == boost::asio::error::eof);
                               CHECK(count == 0);
                               observed = true;
                           });
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!observed && loop.run_one_until(deadline) != 0) {
    }
    REQUIRE(observed);
}

TEST_CASE("The socket server dispatches complete lines in order and drops an oversized frame") {
    TemporaryDirectory directory;
    const auto endpoint = directory.path() / "control.sock";
    boost::asio::io_context loop;
    std::vector<std::string> received;
    bool disconnected = false;
    io::LocalServer server(
        loop,
        [&received](auto, const std::string& request) {
            received.push_back(request);
            return request;
        },
        [&disconnected](auto) { disconnected = true; });
    std::filesystem::permissions(directory.path(), std::filesystem::perms::group_read,
                                 std::filesystem::perm_options::add);
    REQUIRE(server.listen(endpoint));
    std::filesystem::permissions(directory.path(), std::filesystem::perms::owner_all);
    REQUIRE_FALSE(server.listen(endpoint));
    Protocol::socket socket(loop);
    socket.connect(Protocol::endpoint(endpoint.string()));
    boost::asio::write(socket, boost::asio::buffer(std::string{"fir"}));
    loop.poll();
    CHECK(received.empty());
    const std::string rest = "st\nsecond\n" + std::string(kRequestBytes, 'x') + "\n";
    boost::asio::write(socket, boost::asio::buffer(rest));
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!disconnected && loop.run_one_until(deadline) != 0) {
    }
    CHECK(disconnected);
    const std::vector<std::string> expected{"first", "second"};
    CHECK(received == expected);
}
}  // namespace
}  // namespace sentinel::tests
