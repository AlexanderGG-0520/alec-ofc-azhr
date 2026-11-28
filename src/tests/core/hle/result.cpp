// Copyright 2026 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv3 or any later version
// Refer to the LICENSE file included.

#include <memory>
#include <type_traits>
#include <utility>
#include "core/hle/result.h"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("ResultVal dereference preserves value category", "[core][result]") {
    using Value = ResultVal<int>;
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<Value&>()), int&>);
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<const Value&>()), const int&>);
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<Value&&>()), int&&>);
    STATIC_REQUIRE(std::is_same_v<decltype(*std::declval<const Value&&>()), const int&&>);

    Value value{42};
    const Value const_value{43};
    REQUIRE(value.Succeeded());
    REQUIRE(const_value.Succeeded());
    REQUIRE(*value == 42);
    REQUIRE(*const_value == 43);
    REQUIRE(*std::move(value) == 42);
    REQUIRE(*std::move(const_value) == 43);
    REQUIRE(*Value{44} == 44);

    ResultVal<std::unique_ptr<int>> owned{std::make_unique<int>(45)};
    REQUIRE(owned.Succeeded());
    auto moved = *std::move(owned);
    REQUIRE(moved != nullptr);
    REQUIRE(*moved == 45);
    REQUIRE(*owned == nullptr);
}
