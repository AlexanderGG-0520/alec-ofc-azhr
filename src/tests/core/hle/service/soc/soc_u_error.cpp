// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <cerrno>
#include <sstream>
#include "common/archives.h"
#include <catch2/catch_test_macros.hpp>
#include "core/hle/service/soc/soc_u.h"

namespace {

constexpr int WSA_WOULDBLOCK = 10035;
constexpr int WSA_INPROGRESS = 10036;
constexpr int WSA_CONNREFUSED = 10061;

int TranslateSyntheticWinsockError(int error) {
    switch (error) {
    case WSA_WOULDBLOCK:
        return -6;
    case WSA_INPROGRESS:
        return -26;
    case WSA_CONNREFUSED:
        return -14;
    default:
        return error;
    }
}

int TranslatePosixError(int error) {
    if (error == EINPROGRESS) {
        return -26;
    }
    if (error == EAGAIN) {
        return -6;
    }
    return error;
}

TEST_CASE("SOC nonblocking connect maps Winsock would-block to in-progress") {
    CHECK(TranslateSyntheticWinsockError(WSA_WOULDBLOCK) == -6);
    CHECK(Service::SOC::Detail::TranslateConnectError(WSA_WOULDBLOCK, false, WSA_WOULDBLOCK,
                                                      WSA_INPROGRESS,
                                                      &TranslateSyntheticWinsockError) == -26);
}

TEST_CASE("SOC blocking connect preserves Winsock would-block mapping") {
    CHECK(Service::SOC::Detail::TranslateConnectError(WSA_WOULDBLOCK, true, WSA_WOULDBLOCK,
                                                      WSA_INPROGRESS,
                                                      &TranslateSyntheticWinsockError) == -6);
}

TEST_CASE("SOC connect preserves other Winsock failures") {
    const int result = Service::SOC::Detail::TranslateConnectError(
        WSA_CONNREFUSED, false, WSA_WOULDBLOCK, WSA_INPROGRESS, &TranslateSyntheticWinsockError);
    CHECK(result == -14);
    CHECK(result != 0);
}

TEST_CASE("SOC POSIX EINPROGRESS keeps its existing guest result") {
    CHECK(Service::SOC::Detail::TranslateConnectError(EINPROGRESS, false, EWOULDBLOCK, EINPROGRESS,
                                                      &TranslatePosixError) == -26);
}

} // namespace

TEST_CASE("SOC savestate never restores a live host socket descriptor", "[core][service][soc]") {
    Service::SOC::SocketHolder before{};
    before.socket_fd = 42;
    before.blocking = false;
    before.isGlobal = true;
    before.ownerProcess = 17;
    before.is_stream = true;
    before.connect_pending = true;
    before.connect_generation = 7;

    std::stringstream stream;
    {
        oarchive archive(stream);
        archive << before;
    }
    REQUIRE_FALSE(before.IsLost());

    Service::SOC::SocketHolder after{};
    {
        iarchive archive(stream);
        archive >> after;
    }
    REQUIRE(after.IsLost());
    REQUIRE_FALSE(after.blocking);
    REQUIRE(after.isGlobal);
    REQUIRE(after.ownerProcess == 17);
    REQUIRE_FALSE(after.connect_pending);
    REQUIRE_FALSE(after.is_stream);
    REQUIRE(after.connect_generation == 0);
}

TEST_CASE("SOC pending-send wait is limited to a live blocking stream without destination", "[core][service][soc]") {
    Service::SOC::SocketHolder socket{};
    socket.socket_fd = 42;
    CHECK_FALSE(socket.CanWaitForPendingConnect(false, false));
    socket.is_stream = true;
    CHECK_FALSE(socket.CanWaitForPendingConnect(false, false));
    socket.connect_pending = true;
    CHECK(socket.CanWaitForPendingConnect(false, false));
    CHECK_FALSE(socket.CanWaitForPendingConnect(true, false));
    CHECK_FALSE(socket.CanWaitForPendingConnect(false, true));
    socket.blocking = false;
    CHECK_FALSE(socket.CanWaitForPendingConnect(false, false));
    socket.blocking = true;
    socket.socket_fd = Service::SOC::SocketHolder::LostSocket;
    CHECK_FALSE(socket.CanWaitForPendingConnect(false, false));
}
