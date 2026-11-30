// Copyright 2016-2025 Citra Emulator Project / Azahar Emulator Project
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

#include <array>
#include <cstdlib>
#include <optional>
#include <string_view>
#include "common/archives.h"
#include "common/file_util.h"
#include "core/core.h"
#include "core/hle/ipc_helpers.h"
#include "core/hle/kernel/event.h"
#include "core/hle/service/nfc/nfc.h"
#include "core/hle/service/nfc/nfc_m.h"
#include "core/hle/service/nfc/nfc_u.h"
#include "core/hle/service/nfc/raw_tag.h"
#include "core/hle/service/nfc/yw3_crypto.h"

SERVICE_CONSTRUCT_IMPL(Service::NFC::Module)
SERIALIZE_EXPORT_IMPL(Service::NFC::Module)

namespace Service::NFC {

std::optional<RawTagMemory> MakeDiagnosticRawTag(std::string_view profile) {
    const u8 aura = profile == "yw3-aura-tenkuu" ? 82 : profile == "yw3-aura-daichi" ? 84
                                                     : profile == "yw3-aura-bouken"   ? 67
                                                                                    : 0;
    if (profile != "1" && profile != "yc-header" && profile != "yw3-derived" &&
        profile != "yw3-zero" && profile != "yw3-id-probe" && aura == 0) {
        return std::nullopt;
    }
    RawTagMemory data{};
    data[0] = 0x04;
    data[1] = 0x12;
    data[2] = 0x34;
    data[3] = 0x88 ^ data[0] ^ data[1] ^ data[2];
    data[4] = 0x56;
    data[5] = 0x78;
    data[6] = 0x9a;
    data[7] = 0xbc;
    data[8] = data[4] ^ data[5] ^ data[6] ^ data[7];
    data[9] = 0x48;
    data[12] = 0xe1;
    data[13] = 0x10;
    data[14] = 0x12;
    data[16] = 0xfe;
    data[0x29 * raw_page_size + 3] = 0xff;
    if (profile == "yc-header" || profile == "yw3-derived" || profile == "yw3-zero" ||
        profile == "yw3-id-probe" || aura != 0) {
        constexpr std::array<u8, 12> header{0xf5, 0x10, 0x12, 0x00, 0x42, 0x41,
                                            0x42, 0x4f, 0x00, 0x01, 0x00, 0x01};
        std::copy(header.begin(), header.end(), data.begin() + 12);
    }
    if (profile == "yw3-derived" || profile == "yw3-zero" || profile == "yw3-id-probe" ||
        aura != 0) {
        // Synthetic protection settings; the remaining payload is not a real medal.
        data[0x29 * raw_page_size + 3] = 6;
        data[0x2a * raw_page_size] = 0x80;
    }
    if (profile == "yw3-zero" || profile == "yw3-id-probe" || aura != 0) {
        const std::array<u8, 7> uid{data[0], data[1], data[2], data[4], data[5], data[6], data[7]};
        std::array<u8, 48> plaintext{};
        if (profile == "yw3-id-probe" || aura != 0) {
            // Synthetic parser input; no claim of corresponding to any real medal.
            plaintext[4] = '0';
            plaintext[5] = '0';
            plaintext[6] = '1';
            plaintext[15] = static_cast<u8>(plaintext[4] + plaintext[5] + plaintext[6]);
            plaintext[0x1d] = aura;
            plaintext[0x2d] = aura;
            plaintext[0x1f] = aura;
            plaintext[0x2f] = aura;
        }
        const auto ciphertext = Yw3Crypt(DeriveYw3Keys(uid), plaintext);
        std::copy(ciphertext.begin(), ciphertext.end(), data.begin() + 6 * raw_page_size);
    }
    return data;
}

std::optional<RawTagMemory> MakeVirtualYcTag(u16 aura, const std::array<u8, 7>& uid) {
    auto data = MakeDiagnosticRawTag("yw3-id-probe");
    if (!data || uid[0] != 0x04) return std::nullopt;
    const std::array<u8, 7> old_uid{(*data)[0], (*data)[1], (*data)[2], (*data)[4],
                                    (*data)[5], (*data)[6], (*data)[7]};
    std::array<u8, 48> encrypted{};
    std::copy_n(data->begin() + 24, encrypted.size(), encrypted.begin());
    auto plain = Yw3Crypt(DeriveYw3Keys(old_uid), encrypted);
    for (const auto offset : {0x1cU, 0x2cU}) {
        plain[offset] = static_cast<u8>(aura >> 8);
        plain[offset + 1] = static_cast<u8>(aura);
        plain[offset + 3] = static_cast<u8>(plain[offset] + plain[offset + 1]);
    }
    (*data)[0] = uid[0]; (*data)[1] = uid[1]; (*data)[2] = uid[2];
    (*data)[3] = 0x88 ^ uid[0] ^ uid[1] ^ uid[2];
    std::copy(uid.begin() + 3, uid.end(), data->begin() + 4);
    (*data)[8] = uid[3] ^ uid[4] ^ uid[5] ^ uid[6];
    encrypted = Yw3Crypt(DeriveYw3Keys(uid), plain);
    std::copy(encrypted.begin(), encrypted.end(), data->begin() + 24);
    return data;
}

std::optional<u16> GetVirtualYcAura(const RawTagMemory& memory) {
    const std::array<u8, 7> uid{memory[0], memory[1], memory[2], memory[4],
                                memory[5], memory[6], memory[7]};
    std::array<u8, 48> encrypted{};
    std::copy_n(memory.begin() + 24, encrypted.size(), encrypted.begin());
    const auto plain = Yw3Crypt(DeriveYw3Keys(uid), encrypted);
    const u16 a = static_cast<u16>((plain[0x1c] << 8) | plain[0x1d]);
    const u16 b = static_cast<u16>((plain[0x2c] << 8) | plain[0x2d]);
    if (!Yw3ChecksumsValid(plain) || a != b) return std::nullopt;
    return a;
}


namespace {
const char* RawImageSource(const RawTagImage& image) {
    if (image.imported) {
        return "file";
    }
    return image.virtual_path.empty() ? "fixture" : "virtual";
}

// Synthetic Type 2 tag identity for the opt-in raw NFC diagnostic fixture.
// Not a YC chip dump or a claim about the real medal's format.
constexpr UniqueSerialNumber diagnostic_raw_uid{0x04, 0x12, 0x34, 0x56, 0x78, 0x9a, 0xbc};

UniqueSerialNumber RawTagUid(const RawTagMemory& memory) {
    return {memory[0], memory[1], memory[2], memory[4], memory[5], memory[6], memory[7]};
}

// Credentials are opt-in diagnostics only, never logged or inferred from guest input.
const std::optional<RawTagCredentials>& GetDiagnosticCredentials() {
    static const auto credentials = []() -> std::optional<RawTagCredentials> {
        const char* pwd = std::getenv("AZAHAR_NFC_TEST_PWD");
        const char* pack = std::getenv("AZAHAR_NFC_TEST_PACK");
        if (!pwd || !pack) {
            return std::nullopt;
        }
        return ParseDiagnosticRawCredentials(pwd, pack);
    }();
    return credentials;
}

// Load once per device; a missing or invalid file never falls back to a fixture.
std::optional<RawTagImage>& GetRawTagImage(NfcDevice& device) {
    auto& slot = device.RawImage();
    if (!slot) slot.emplace([]() -> std::optional<RawTagImage> {
        const char* path = std::getenv("AZAHAR_NFC_RAW_TAG_FILE");
        if (path != nullptr && *path != '\0') {
            RawTagImage imported{};
            const auto status = ReadRawTagImageFile(path, imported.memory);
            if (status == RawTagFileResult::ReadError) {
                LOG_ERROR(Service_NFC, "[NFC-IPC] raw tag image must be exactly 180 readable bytes");
                return std::nullopt;
            }
            if (status == RawTagFileResult::InvalidUid) {
                LOG_ERROR(Service_NFC, "[NFC-IPC] raw tag image UID check bytes do not match");
                return std::nullopt;
            }
            imported.imported = true;
            LOG_INFO(Service_NFC, "[NFC-IPC] raw tag image loaded bytes=180 read_only=true");
            return imported;
        }
        const char* fixture = std::getenv("AZAHAR_NFC_TEST_TAG");
        if (fixture != nullptr) {
            if (auto memory = MakeDiagnosticRawTag(fixture)) {
                return RawTagImage{std::move(*memory), false};
            }
        }
        return std::nullopt;
    }());
    return *slot;
}

TagInfo MakeRawTagInfo(const RawTagImage& image) {
    TagInfo info{};
    info.uuid_length = static_cast<u16>(diagnostic_raw_uid.size());
    info.protocol = PackedTagProtocol::TypeA;
    info.tag_type = PackedTagType::Type2;
    info.uuid = RawTagUid(image.memory);
    return info;
}
} // namespace

template <class Archive>
void Module::serialize(Archive& ar, const unsigned int) {
    DEBUG_SERIALIZATION_POINT;
    ar & nfc_mode;
    ar & device;
}
SERIALIZE_IMPL(Module)

void Module::Interface::Initialize(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    const auto communication_mode = rp.PopEnum<CommunicationMode>();

    LOG_INFO(Service_NFC, "called, communication_mode={}", communication_mode);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);

    if (nfc->nfc_mode != CommunicationMode::NotInitialized) {
        rb.Push(ResultInvalidOperation);
        return;
    }

    Result result = ResultSuccess;
    switch (communication_mode) {
    case CommunicationMode::Ntag:
    case CommunicationMode::Amiibo:
        nfc->device->Initialize();
        break;
    case CommunicationMode::TrainTag:
        // Mode 3 is raw NFC, not an amiibo mount. Start with no tag present.
        nfc->device->UnloadAmiibo();
        nfc->device->Initialize();
        nfc->device->GetActivateEvent()->Clear();
        nfc->device->GetDeactivateEvent()->Clear();
        break;
    default:
        result = ResultInvalidArgumentValue;
        break;
    }

    if (result.IsSuccess()) {
        nfc->nfc_mode = communication_mode;
    }

    rb.Push(result);
}

void Module::Interface::Finalize(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    const auto communication_mode = rp.PopEnum<CommunicationMode>();

    LOG_INFO(Service_NFC, "called, communication_mode={}", communication_mode);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);

    if (nfc->nfc_mode != communication_mode) {
        rb.Push(ResultInvalidOperation);
        return;
    }

    Result result = ResultSuccess;
    switch (communication_mode) {
    case CommunicationMode::Ntag:
    case CommunicationMode::Amiibo:
        nfc->device->Finalize();
        break;
    case CommunicationMode::TrainTag:
        nfc->device->UnloadAmiibo();
        nfc->device->Finalize();
        nfc->device->GetActivateEvent()->Clear();
        nfc->device->GetDeactivateEvent()->Clear();
        break;
    default:
        result = ResultInvalidArgumentValue;
        break;
    }

    if (result.IsSuccess()) {
        nfc->nfc_mode = CommunicationMode::NotInitialized;
    }

    rb.Push(result);
}

void Module::Interface::Connect(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_WARNING(Service_NFC, "(STUBBED) called");

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    if (nfc->nfc_mode == CommunicationMode::TrainTag) {
        rb.Push(nfc->device->StartCommunication());
        return;
    }

    // TODO: call start communication instead
    const auto result = nfc->device->StartCommunication();
    rb.Push(result);
}

void Module::Interface::Disconnect(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_WARNING(Service_NFC, "(STUBBED) called");

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    if (nfc->nfc_mode == CommunicationMode::TrainTag) {
        nfc->device->RawAuthentication().Reset();
        // YWB2 disconnects before connecting. Treat an already idle adapter as stopped.
        CommunicationState status{};
        const auto result = nfc->device->GetCommunicationStatus(status);
        if (result.IsError() || status == CommunicationState::Idle) {
            rb.Push(result);
            return;
        }
        nfc->device->UnloadAmiibo();
        rb.Push(nfc->device->StopCommunication());
        nfc->device->GetActivateEvent()->Clear();
        nfc->device->GetDeactivateEvent()->Clear();
        return;
    }

    // TODO: call stop communication instead
    const auto result = nfc->device->StopCommunication();
    rb.Push(result);
}

void Module::Interface::StartDetection(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    u16 in_val = rp.Pop<u16>();

    LOG_INFO(Service_NFC, "called, in_val={:04x}", in_val);

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
    case CommunicationMode::Amiibo:
        // in_val probably correlates to the tag protocol to be detected
        result = nfc->device->StartDetection(TagProtocol::All);
        break;
    default:
        result = ResultInvalidArgumentValue;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::StartOtherTagScanning(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    if (ctx.CommandHeader().raw != 0x001F0080) {
        auto rb = rp.MakeBuilder(1, 0, false);
        rb.Push(ResultInvalidArgument);
        return;
    }
    const auto scan_parameter = rp.Pop<u16>();
    const auto scan_parameter2 = rp.Pop<u32>();
    LOG_INFO(Service_NFC, "[NFC-IPC] raw_scan param=0x{:04x} param2=0x{:08x}",
             scan_parameter, scan_parameter2);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    if (nfc->nfc_mode != CommunicationMode::TrainTag) {
        rb.Push(ResultInvalidOperation);
        return;
    }

    // Explicit process-local image or diagnostic opt-in, never enabled by default.
    const auto& image = GetRawTagImage(*nfc->device);
    rb.Push(nfc->device->StartRawDetection(image.has_value() && nfc->device->IsRawInserted()));
}

void Module::Interface::SendTagCommand(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    if (ctx.CommandHeader().raw != 0x00200102) {
        auto rb = rp.MakeBuilder(1, 0, false);
        rb.Push(ResultInvalidArgument);
        return;
    }
    const auto input_size = rp.Pop<u32>();
    const auto output_size = rp.Pop<u32>();
    const auto timeout = rp.Pop<u64>();
    if (IPC::GetDescriptorType(ctx.CommandBuffer()[5]) != IPC::DescriptorType::StaticBuffer) {
        auto rb = rp.MakeBuilder(2, 0, false);
        rb.Push(ResultInvalidArgument);
        rb.Push<u32>(0);
        return;
    }
    // Synthetic writes are limited to the diagnostic payload pages.
    const auto& command = rp.PopStaticBuffer();
    LOG_DEBUG(Service_NFC, "[NFC-IPC] raw_command input_size={} output_size={} timeout_us={}",
              input_size, output_size, timeout);

    Result result = ResultInvalidOperation;
    if (nfc->nfc_mode == CommunicationMode::TrainTag &&
        nfc->device->GetCurrentState() == DeviceState::TagFound) {
        auto& image = GetRawTagImage(*nfc->device);
        if (!image) {
            result = ResultInvalidOperation;
        } else if (input_size == 0 || input_size != command.size()) {
            result = ResultInvalidArgument;
        } else {
            LOG_DEBUG(Service_NFC, "[NFC-IPC] raw_command opcode=0x{:02x}", command.front());
            result = ResultNotSupported;
            if (command.front() == 0xa2 && command.size() >= 2 && !image->imported) {
                LOG_DEBUG(Service_NFC, "[NFC-IPC] synthetic_write page=0x{:02x}", command[1]);
            }
            if (command.front() == 0xa2) {
                const auto status = RawTagWrite(*image, command,
                    nfc->device->RawAuthentication().IsAuthenticated(), output_size);
                switch (status) {
                case RawWriteStatus::Invalid: result = ResultInvalidArgument; break;
                case RawWriteStatus::Unsupported: result = ResultNotSupported; break;
                case RawWriteStatus::Protected:
                case RawWriteStatus::Locked:
                case RawWriteStatus::IoError: result = ResultOperationFailed; break;
                case RawWriteStatus::Success: {
                    const char* fixture = std::getenv("AZAHAR_NFC_TEST_TAG");
                    if (!image->imported && command[1] == 0x0d && fixture &&
                        std::string_view{fixture}.starts_with("yw3-aura-")) {
                        std::array<u8, 48> encrypted{};
                        std::copy_n(image->memory.begin() + 6 * raw_page_size, encrypted.size(),
                                    encrypted.begin());
                        const auto plain = Yw3Crypt(DeriveYw3Keys(RawTagUid(image->memory)), encrypted);
                        LOG_DEBUG(Service_NFC,
                                  "[NFC-IPC] synthetic_write_complete checksums={} aura2={} aura3={}",
                                  Yw3ChecksumsValid(plain), (plain[0x1c] << 8) | plain[0x1d],
                                  (plain[0x2c] << 8) | plain[0x2d]);
                    }
                    IPC::RequestBuilder rb = rp.MakeBuilder(2, 2);
                    rb.Push(ResultSuccess);
                    rb.Push<u32>(1);
                    rb.PushStaticBuffer(std::vector<u8>{0x0a}, 0);
                    return;
                }
                }
            } else if (command.front() == 0x1b) {
                // Explicit opt-in, synthetic YC fixture only; log no authentication bytes.
                const char* compare = std::getenv("AZAHAR_NFC_COMPARE_YW3");
                const char* fixture = std::getenv("AZAHAR_NFC_TEST_TAG");
                if (!image->imported && compare && std::string_view{compare} == "1" && fixture &&
                    std::string_view{fixture} == "yc-header" && command.size() == 5) {
                    LOG_INFO(Service_NFC, "[NFC-YW3-COMPARE] match={}",
                             Yw3PasswordMatches(RawTagUid(image->memory), command));
                }
                auto credentials = image->imported ? std::nullopt : GetDiagnosticCredentials();
                if (!image->imported && (!image->virtual_path.empty() || (fixture && (std::string_view{fixture} == "yw3-derived" ||
                                                    std::string_view{fixture} == "yw3-zero" ||
                                                    std::string_view{fixture} == "yw3-id-probe" ||
                                                    std::string_view{fixture} == "yw3-aura-tenkuu" ||
                                                    std::string_view{fixture} == "yw3-aura-daichi" ||
                                                    std::string_view{fixture} == "yw3-aura-bouken")))) {
                    const auto keys = DeriveYw3Keys(RawTagUid(image->memory));
                    credentials = RawTagCredentials{keys.pwd, {0xbe, 0xef}};
                }
                const auto auth = nfc->device->RawAuthentication().Authenticate(
                    command, output_size, credentials);
                switch (auth.status) {
                case RawAuthStatus::InvalidArgument:
                    result = ResultInvalidArgument;
                    break;
                case RawAuthStatus::Unavailable:
                    result = ResultNotSupported;
                    break;
                case RawAuthStatus::Failed:
                    result = ResultOperationFailed;
                    break;
                case RawAuthStatus::Success: {
                    IPC::RequestBuilder rb = rp.MakeBuilder(2, 2);
                    rb.Push(ResultSuccess);
                    rb.Push<u32>(2);
                    rb.PushStaticBuffer(std::vector<u8>(auth.pack.begin(), auth.pack.end()), 0);
                    return;
                }
                }
            } else if (command.front() == 0x3a) {
                result = ResultInvalidArgument;
                if (input_size == 3) {
                    const auto first = static_cast<std::size_t>(command[1]);
                    const auto last = static_cast<std::size_t>(command[2]);
                    LOG_DEBUG(Service_NFC, "[NFC-IPC] fast_read first=0x{:02x} last=0x{:02x}",
                              first, last);
                    const bool authenticated = nfc->device->RawAuthentication().IsAuthenticated();
                    if (last < raw_page_count && first <= last &&
                        RawTagReadProtected(image->memory, last, authenticated)) {
                        result = ResultOperationFailed;
                    } else if (auto response = RawTagFastRead(image->memory, first, last,
                                                              output_size, authenticated)) {
                        const auto length = response->size();
                        if (first == 0 && last == 5 && length == 24) {
                            constexpr std::array<u8, 12> expected{
                                0xf5, 0x10, 0x12, 0x00, 0x42, 0x41,
                                0x42, 0x4f, 0x00, 0x01, 0x00, 0x01};
                            LOG_DEBUG(Service_NFC,
                                      "[NFC-YC-HEADER] source={} match={}",
                                      RawImageSource(*image),
                                      std::equal(expected.begin(), expected.end(),
                                                 response->begin() + 12));
                        }
                        IPC::RequestBuilder rb = rp.MakeBuilder(2, 2);
                        rb.Push(ResultSuccess);
                        rb.Push<u32>(static_cast<u32>(length));
                        rb.PushStaticBuffer(std::move(*response), 0);
                        LOG_DEBUG(Service_NFC, "[NFC-IPC] fast_read bytes={} source={}", length,
                                  RawImageSource(*image));
                        return;
                    }
                }
            }
        }
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(2, 0);
    rb.Push(result);
    rb.Push<u32>(0);
}

void Module::Interface::StopDetection(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
    case CommunicationMode::Amiibo:
    case CommunicationMode::TrainTag:
        result = nfc->device->StopDetection();
        break;
    default:
        result = ResultInvalidOperation;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::Mount(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    nfc->device->RescheduleTagRemoveEvent();

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
        result = nfc->device->Mount();
        break;
    case CommunicationMode::Amiibo:
        result = nfc->device->MountAmiibo();
        break;
    default:
        result = ResultInvalidOperation;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::Unmount(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
    case CommunicationMode::Amiibo:
        result = nfc->device->ResetTagScanState();
        break;
    default:
        result = ResultInvalidOperation;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::Flush(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
        LOG_ERROR(Service_NFC, "CommunicationMode  {} not implemented", nfc->nfc_mode);
        break;
    case CommunicationMode::Amiibo:
        result = nfc->device->Flush();
        break;
    default:
        result = ResultInvalidOperation;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::GetActivateEvent(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 2);
    rb.Push(ResultSuccess);
    rb.PushCopyObjects(nfc->device->GetActivateEvent());
}

void Module::Interface::GetDeactivateEvent(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 2);
    rb.Push(ResultSuccess);
    rb.PushCopyObjects(nfc->device->GetDeactivateEvent());
}

void Module::Interface::GetStatus(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    const auto state = nfc->device->GetCurrentState();

    IPC::RequestBuilder rb = rp.MakeBuilder(2, 0);
    rb.Push(ResultSuccess);
    rb.PushEnum(state);
    LOG_DEBUG(Service_NFC, "[NFC-IPC] tag_state={} mode={}", static_cast<u32>(state),
              static_cast<u32>(nfc->nfc_mode));
}

void Module::Interface::GetTargetConnectionStatus(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_DEBUG(Service_NFC, "called");

    CommunicationState status{};
    const auto result = nfc->device->GetCommunicationStatus(status);
    LOG_DEBUG(Service_NFC, "[NFC-IPC] communication_state={} mode={}",
              static_cast<u32>(status), static_cast<u32>(nfc->nfc_mode));
    IPC::RequestBuilder rb = rp.MakeBuilder(2, 0);
    rb.Push(result);
    rb.PushEnum(status);
}

void Module::Interface::GetTagInfo2(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode == CommunicationMode::TrainTag) {
        TagInfo2 tag_info{};
        const auto& image = GetRawTagImage(*nfc->device);
        const bool detected = image && nfc->device->GetCurrentState() == DeviceState::TagFound;
        if (detected) {
            tag_info.uuid_length = static_cast<u16>(diagnostic_raw_uid.size());
            tag_info.tag_type = PackedTagType::Type2;
            tag_info.uuid = RawTagUid(image->memory);
            tag_info.protocol = TagProtocol::TypeA;
            LOG_DEBUG(Service_NFC, "[NFC-IPC] raw tag info2 uid_length=7 type=2 source={}",
                      RawImageSource(*image));
        }
        IPC::RequestBuilder rb = rp.MakeBuilder(25, 0);
        rb.Push(detected ? ResultSuccess : ResultInvalidOperation);
        rb.PushRaw<TagInfo2>(tag_info);
        return;
    }

    nfc->device->RescheduleTagRemoveEvent();
    TagInfo2 tag_info{};
    const auto result = nfc->device->GetTagInfo2(tag_info);
    IPC::RequestBuilder rb = rp.MakeBuilder(25, 0);
    rb.Push(result);
    rb.PushRaw<TagInfo2>(tag_info);
}

void Module::Interface::GetTagInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode == CommunicationMode::TrainTag) {
        const auto& image = GetRawTagImage(*nfc->device);
        const bool detected = image && nfc->device->GetCurrentState() == DeviceState::TagFound;
        const TagInfo tag_info = detected ? MakeRawTagInfo(*image) : TagInfo{};
        if (detected) {
            LOG_DEBUG(Service_NFC, "[NFC-IPC] raw tag info uid_length=7 type=2 source={}",
                      RawImageSource(*image));
        }
        IPC::RequestBuilder rb = rp.MakeBuilder(12, 0);
        rb.Push(detected ? ResultSuccess : ResultInvalidOperation);
        rb.PushRaw<TagInfo>(tag_info);
        return;
    }

    nfc->device->RescheduleTagRemoveEvent();
    TagInfo tag_info{};
    const auto result = nfc->device->GetTagInfo(tag_info);
    IPC::RequestBuilder rb = rp.MakeBuilder(12, 0);
    rb.Push(result);
    rb.PushRaw<TagInfo>(tag_info);
}

void Module::Interface::GetConnectResult(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    IPC::RequestBuilder rb = rp.MakeBuilder(2, 0);
    rb.Push(ResultSuccess);
    rb.Push(0);
    LOG_WARNING(Service_NFC, "(STUBBED) called");
}

void Module::Interface::OpenApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    u32 access_id = rp.Pop<u32>();

    LOG_INFO(Service_NFC, "called, access_id={}", access_id);

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->OpenApplicationArea(access_id);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::CreateApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    u32 access_id = rp.Pop<u32>();
    u32 size = rp.Pop<u32>();
    std::vector<u8> buffer = rp.PopStaticBuffer();

    LOG_INFO(Service_NFC, "called, size={}", size);

    if (buffer.size() > size) {
        buffer.resize(size);
    }

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->CreateApplicationArea(access_id, buffer);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::ReadApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    u32 size = rp.Pop<u32>();

    LOG_INFO(Service_NFC, "called, size={}", size);

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    std::vector<u8> buffer(size);
    const auto result = nfc->device->GetApplicationArea(buffer);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 2);
    rb.Push(result);
    rb.PushStaticBuffer(buffer, 0);
}

void Module::Interface::WriteApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    u32 size = rp.Pop<u32>();
    std::vector<u8> tag_uuid_info = rp.PopStaticBuffer();
    std::vector<u8> buffer = rp.PopStaticBuffer();

    LOG_INFO(Service_NFC, "called, size={}", size);

    if (buffer.size() > size) {
        buffer.resize(size);
    }

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->SetApplicationArea(buffer);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::GetNfpRegisterInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    RegisterInfo settings_info{};
    const auto result = nfc->device->GetRegisterInfo(settings_info);

    IPC::RequestBuilder rb = rp.MakeBuilder(43, 0);
    rb.Push(result);
    rb.PushRaw<RegisterInfo>(settings_info);
}

void Module::Interface::GetNfpCommonInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    CommonInfo amiibo_config{};
    const auto result = nfc->device->GetCommonInfo(amiibo_config);

    IPC::RequestBuilder rb = rp.MakeBuilder(17, 0);
    rb.Push(result);
    rb.PushRaw<CommonInfo>(amiibo_config);
}

void Module::Interface::InitializeCreateInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    using InitialStruct = std::array<u8, 0x3c>;
    InitialStruct empty{};

    IPC::RequestBuilder rb = rp.MakeBuilder(16, 0);
    rb.Push(ResultSuccess);
    rb.PushRaw<InitialStruct>(empty);
}

void Module::Interface::MountRom(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    Result result = ResultSuccess;
    switch (nfc->nfc_mode) {
    case CommunicationMode::Ntag:
        result = nfc->device->PartiallyMount();
        break;
    case CommunicationMode::Amiibo:
        result = nfc->device->PartiallyMountAmiibo();
        break;
    default:
        result = ResultInvalidOperation;
        break;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::GetIdentificationBlock(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    ModelInfo model_info{};
    const auto result = nfc->device->GetModelInfo(model_info);

    IPC::RequestBuilder rb = rp.MakeBuilder(14, 0);
    rb.Push(result);
    rb.PushRaw<ModelInfo>(model_info);
}

void Module::Interface::Format(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    [[maybe_unused]] u32 unknown1 = rp.Pop<u32>();
    [[maybe_unused]] u32 unknown2 = rp.Pop<u32>();
    [[maybe_unused]] u32 unknown3 = rp.Pop<u32>();
    [[maybe_unused]] std::vector<u8> buffer = rp.PopStaticBuffer();

    const auto result = nfc->device->Format();

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
    LOG_WARNING(Service_NFC, "(STUBBED) called");
}

void Module::Interface::GetAdminInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    nfc->device->RescheduleTagRemoveEvent();

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    AdminInfo admin_info{};
    const auto result = nfc->device->GetAdminInfo(admin_info);

    IPC::RequestBuilder rb = rp.MakeBuilder(17, 0);
    rb.Push(result);
    rb.PushRaw<AdminInfo>(admin_info);
}

void Module::Interface::GetEmptyRegisterInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    IPC::RequestBuilder rb = rp.MakeBuilder(43, 0);
    rb.Push(ResultSuccess);
    rb.PushRaw<RegisterInfo>({});
}

void Module::Interface::SetRegisterInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);
    const auto register_info = rp.PopRaw<RegisterInfoPrivate>();

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->SetRegisterInfoPrivate(register_info);

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::DeleteRegisterInfo(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->DeleteRegisterInfo();

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::DeleteApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    LOG_INFO(Service_NFC, "called");

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    const auto result = nfc->device->DeleteApplicationArea();

    IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
    rb.Push(result);
}

void Module::Interface::ExistsApplicationArea(Kernel::HLERequestContext& ctx) {
    IPC::RequestParser rp(ctx);

    if (nfc->nfc_mode != CommunicationMode::Amiibo) {
        IPC::RequestBuilder rb = rp.MakeBuilder(1, 0);
        rb.Push(ResultInvalidOperation);
        return;
    }

    bool has_application_area = false;
    const auto result = nfc->device->ApplicationAreaExist(has_application_area);

    IPC::RequestBuilder rb = rp.MakeBuilder(0x2, 0);
    rb.Push(result);
    rb.Push(has_application_area);
    LOG_INFO(Service_NFC, "called");
}

std::shared_ptr<Module> Module::Interface::GetModule() const {
    return nfc;
}

bool Module::Interface::IsSearchingForAmiibos() {
    const auto state = nfc->device->GetCurrentState();
    return state == DeviceState::SearchingForTag;
}

bool Module::Interface::IsTagActive() {
    const auto state = nfc->device->GetCurrentState();
    return state == DeviceState::TagFound || state == DeviceState::TagMounted ||
           state == DeviceState::TagPartiallyMounted;
}

bool Module::Interface::LoadAmiibo(const std::string& fullpath) {
    if (nfc->nfc_mode == CommunicationMode::TrainTag) {
        LOG_WARNING(Service_NFC, "Amiibo files cannot be loaded in raw NFC mode");
        return false;
    }
    return nfc->device->LoadAmiibo(fullpath);
}

void Module::Interface::RemoveAmiibo() {
    nfc->device->UnloadAmiibo();
}

bool Module::Interface::InsertVirtualYc(const std::string& path) {
    if (nfc->nfc_mode != CommunicationMode::TrainTag &&
        nfc->nfc_mode != CommunicationMode::NotInitialized) return false;
    return nfc->device->InsertVirtualYc(path);
}

void Module::Interface::RemoveVirtualYc() {
    if (nfc->nfc_mode == CommunicationMode::TrainTag ||
        nfc->nfc_mode == CommunicationMode::NotInitialized) nfc->device->RemoveVirtualYc();
}

Module::Interface::Interface(std::shared_ptr<Module> nfc, const char* name, u32 max_session)
    : ServiceFramework(name, max_session), nfc(std::move(nfc)) {}

Module::Interface::~Interface() = default;

Module::Module(Core::System& system) {
    device = std::make_shared<NfcDevice>(system);
}

Module::~Module() = default;

void InstallInterfaces(Core::System& system) {
    auto& service_manager = system.ServiceManager();
    auto nfc = std::make_shared<Module>(system);
    std::make_shared<NFC_M>(nfc)->InstallAsService(service_manager);
    std::make_shared<NFC_U>(nfc)->InstallAsService(service_manager);
}

} // namespace Service::NFC
