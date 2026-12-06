// Copyright 2026 Azahar Emulator Project
// Licensed under GPLv2 or any later version

#include <cstring>
#include <functional>
#include <vector>
#include <catch2/catch_test_macros.hpp>
#include "core/hle/service/cecd/cecd.h"

namespace {

using Service::CECD::CommitSprInboxUpdate;
using Service::CECD::CanAppendSprInboxMessage;
using Service::CECD::Module;

constexpr u32 TestTitleId = 0x00040000;
constexpr u32 TestBatchId = 0x12345678;
constexpr std::size_t MaxSprSlotSize = 0x20000;
constexpr std::size_t HmacSize = 0x20;

std::vector<u8> MakeMessage(u32 title_id, u32 batch_id, std::array<u8, 8> message_id,
                            std::size_t body_size = 16, u8 send_method = 0) {
    const std::size_t message_size = sizeof(Module::CecMessageHeader) + body_size + HmacSize;
    std::vector<u8> bytes(message_size);
    Module::CecMessageHeader header{};
    header.magic = 0x6060;
    header.message_size = static_cast<u32>(message_size);
    header.header_size = sizeof(header);
    header.body_size = static_cast<u32>(body_size);
    header.title_id = title_id;
    header.batch_id = batch_id;
    header.send_method = send_method;
    header.message_id = message_id;
    std::memcpy(bytes.data(), &header, sizeof(header));
    return bytes;
}

std::vector<u8> MakeSlot(const std::vector<std::vector<u8>>& messages, u32 title_id = TestTitleId,
                         u32 batch_id = TestBatchId) {
    std::size_t size = sizeof(Module::CecSprSlotHeader);
    for (const auto& message : messages) {
        size += message.size();
    }
    std::vector<u8> bytes(size);
    Module::CecSprSlotHeader header{};
    header.magic = 0x6161;
    header.size = static_cast<u32>(size);
    header.title_id = title_id;
    header.batch_id = batch_id;
    header.message_count = static_cast<u32>(messages.size());
    std::memcpy(bytes.data(), &header, sizeof(header));
    std::size_t offset = sizeof(header);
    for (const auto& message : messages) {
        std::memcpy(bytes.data() + offset, message.data(), message.size());
        offset += message.size();
    }
    return bytes;
}

bool Parse(std::span<const u8> slot, u32 title_id, u32 metadata_title_id, u32 metadata_size,
           Module::CecSprSlotHeader& header, std::vector<std::vector<u8>>& messages,
           u32 send_method = 0) {
    const Module::CecSprSlotMetadata metadata{send_method, metadata_title_id, metadata_size};
    return Module::ParseSprReceivedSlot(slot, title_id, metadata, header, messages);
}

} // namespace

TEST_CASE("CECD accepts slots only when data and registered metadata agree",
          "[core][service][cecd][spr]") {
    const auto message = MakeMessage(TestTitleId, TestBatchId, {1, 2, 3, 4, 5, 6, 7, 8});
    const auto valid_slot = MakeSlot({message});
    Module::CecSprSlotHeader parsed_header{};
    std::vector<std::vector<u8>> parsed_messages;

    SECTION("accepts an exact title, size, and slot boundary") {
        REQUIRE(Parse(valid_slot, TestTitleId, TestTitleId, static_cast<u32>(valid_slot.size()),
                      parsed_header, parsed_messages));
        REQUIRE(parsed_header.message_count == 1);
        REQUIRE(parsed_messages == std::vector<std::vector<u8>>{message});

        const std::size_t max_message_body = MaxSprSlotSize - sizeof(Module::CecSprSlotHeader) -
                                             sizeof(Module::CecMessageHeader) - HmacSize;
        const auto boundary_slot = MakeSlot(
            {MakeMessage(TestTitleId, TestBatchId, {8, 7, 6, 5, 4, 3, 2, 1}, max_message_body)});
        REQUIRE(boundary_slot.size() == MaxSprSlotSize);
        REQUIRE(Parse(boundary_slot, TestTitleId, TestTitleId,
                      static_cast<u32>(boundary_slot.size()), parsed_header, parsed_messages));
    }

    SECTION("rejects an invalid or mismatched title ID") {
        REQUIRE_FALSE(Parse(valid_slot, 0, TestTitleId, static_cast<u32>(valid_slot.size()),
                            parsed_header, parsed_messages));
        REQUIRE_FALSE(Parse(valid_slot, TestTitleId, TestTitleId + 1,
                            static_cast<u32>(valid_slot.size()), parsed_header, parsed_messages));
    }

    SECTION("rejects metadata size and send method that do not describe a receive slot") {
        REQUIRE_FALSE(Parse(valid_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(valid_slot.size() - 1), parsed_header,
                            parsed_messages));
        REQUIRE_FALSE(Parse(valid_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(valid_slot.size()), parsed_header, parsed_messages,
                            2));

        const auto mismatched_message = MakeMessage(
            TestTitleId, TestBatchId, {1, 2, 3, 4, 5, 6, 7, 8}, 16, 1);
        const auto mismatched_method_slot = MakeSlot({mismatched_message});
        REQUIRE_FALSE(Parse(mismatched_method_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(mismatched_method_slot.size()), parsed_header,
                            parsed_messages, 0));
    }

    SECTION("rejects a slot beyond the protocol size limit") {
        const auto oversized_message =
            MakeMessage(TestTitleId, TestBatchId, {9, 8, 7, 6, 5, 4, 3, 2},
                        MaxSprSlotSize - sizeof(Module::CecSprSlotHeader) -
                            sizeof(Module::CecMessageHeader) - HmacSize + 1);
        const auto oversized_slot = MakeSlot({oversized_message});
        REQUIRE(oversized_slot.size() == MaxSprSlotSize + 1);
        REQUIRE_FALSE(Parse(oversized_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(oversized_slot.size()), parsed_header,
                            parsed_messages));
    }

    SECTION("rejects malformed inner sizes and title IDs") {
        auto malformed_message = message;
        Module::CecMessageHeader malformed_header{};
        std::memcpy(&malformed_header, malformed_message.data(), sizeof(malformed_header));
        malformed_header.message_size++;
        std::memcpy(malformed_message.data(), &malformed_header, sizeof(malformed_header));
        const auto malformed_size_slot = MakeSlot({malformed_message});
        REQUIRE_FALSE(Parse(malformed_size_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(malformed_size_slot.size()), parsed_header,
                            parsed_messages));

        const auto wrong_title_slot =
            MakeSlot({MakeMessage(TestTitleId + 1, TestBatchId, {1, 2, 3, 4, 5, 6, 7, 8})});
        REQUIRE_FALSE(Parse(wrong_title_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(wrong_title_slot.size()), parsed_header,
                            parsed_messages));
    }

    SECTION("rejects duplicate message IDs within one slot") {
        const auto duplicate = MakeMessage(TestTitleId, TestBatchId, {1, 2, 3, 4, 5, 6, 7, 8});
        const auto duplicate_slot = MakeSlot({message, duplicate});
        REQUIRE_FALSE(Parse(duplicate_slot, TestTitleId, TestTitleId,
                            static_cast<u32>(duplicate_slot.size()), parsed_header,
                            parsed_messages));
    }
}

TEST_CASE("CECD rolls back a partially written Inbox update",
          "[core][service][cecd][spr][transaction]") {
    for (int failure_stage = 0; failure_stage < 3; ++failure_stage) {
        std::string message_file = "absent";
        std::string box_info = "old BoxInfo";
        std::string mailbox = "old mailbox flags";
        const auto write = [failure_stage](int stage, std::string& target,
                                           const std::string& value) {
            target = value; // Model a short write that changes data before reporting failure.
            return stage != failure_stage;
        };

        REQUIRE_FALSE(CommitSprInboxUpdate([&] { return write(0, message_file, "new message"); },
                                           [&] { return write(1, box_info, "new BoxInfo"); },
                                           [&] { return write(2, mailbox, "new mailbox flags"); },
                                           [&] {
                                               box_info = "old BoxInfo";
                                               return true;
                                           },
                                           [&] {
                                               mailbox = "old mailbox flags";
                                               return true;
                                           },
                                           [&] {
                                               message_file = "absent";
                                               return true;
                                           }));

        REQUIRE(message_file == "absent");
        REQUIRE(box_info == "old BoxInfo");
        REQUIRE(mailbox == "old mailbox flags");
    }
}

TEST_CASE("CECD validates registered receive slot limits and metadata",
          "[core][service][cecd][spr][metadata]") {
    std::vector<Module::CecSprSlotMetadata> slots;
    for (u32 index = 0; index < 24; ++index) {
        slots.push_back({0, TestTitleId + index, 0});
    }
    REQUIRE(Module::ValidateSprReceiveMetadata(slots));

    slots.push_back({0, TestTitleId + 24, 0});
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(slots));
    slots.pop_back();

    auto invalid = slots;
    invalid[0].title_id = 0;
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(invalid));
    invalid = slots;
    invalid[1].title_id = invalid[0].title_id;
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(invalid));
    invalid = slots;
    invalid[0].send_method = 3;
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(invalid));
    invalid = slots;
    invalid[0].size = sizeof(Module::CecSprSlotHeader);
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(invalid));
    invalid[0].size = 0x20001;
    REQUIRE_FALSE(Module::ValidateSprReceiveMetadata(invalid));
}

TEST_CASE("CECD Inbox size accounting rejects overflow and configured capacity overruns",
          "[core][service][cecd][spr][bounds]") {
    REQUIRE(CanAppendSprInboxMessage(100, 20, 120));
    REQUIRE(CanAppendSprInboxMessage(100, 20, 0));
    REQUIRE_FALSE(CanAppendSprInboxMessage(101, 20, 120));
    REQUIRE_FALSE(CanAppendSprInboxMessage(0xFFFFFFF0, 0x20, 0));
}
