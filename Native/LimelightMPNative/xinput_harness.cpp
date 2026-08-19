#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <Windows.h>
#include <Xinput.h>
#include <delayimp.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cstddef>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include <DynamicOutput/DynamicOutput.hpp>
#include <Helpers/String.hpp>
#include <Mod/CppUserModBase.hpp>
#include <Unreal/AGameModeBase.hpp>
#include <Unreal/FWorldContext.hpp>
#include <Unreal/Hooks/Hooks.hpp>
#include <Unreal/UGameViewportClient.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/World.hpp>
#include <polyhook2/Detour/x64Detour.hpp>
#include <protocol.hpp>

using namespace RC;
using namespace RC::Unreal;

namespace
{
    constexpr auto kLogPrefix = STR("[LimelightMPNative]");
    // Direct two-pad routing: the host's real XInput slot 0 passes through to
    // Player 1, while the friend's Viewer stream is virtual XInput slot 1 for
    // Player 2. The Lua harness disables Unreal's keyboard-first pad offset.
    constexpr DWORD kVirtualPlayerIndex = 1;
    constexpr std::int32_t kLeftStickDeadzone = 9000;
    constexpr std::int32_t kRightStickDeadzone = 10000;

    using XInputGetStateFn = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);

    std::atomic<bool> g_virtual_connected{};
    std::atomic<std::uint32_t> g_packet_number{1};
    std::atomic<std::uint16_t> g_buttons{};
    std::atomic<std::int16_t> g_left_x{};
    std::atomic<std::int16_t> g_left_y{};
    std::atomic<std::int16_t> g_right_x{};
    std::atomic<std::int16_t> g_right_y{};
    std::atomic<std::uint8_t> g_left_trigger{};
    std::atomic<std::uint8_t> g_right_trigger{};
    std::atomic<std::uint32_t> g_test_generation{};
    std::array<std::atomic<std::uint64_t>, 4> g_poll_counts{};
    std::atomic<std::uint64_t> g_virtual_poll_count{};
    std::atomic<bool> g_primary_seat_reported{};
    bool g_client_passthrough_mode{};
    bool g_allow_authoritative_load_once{};
    bool g_fail_open_next_load{};
    std::optional<std::string> g_pending_authoritative_travel{};

    XInputGetStateFn g_original_xinput_get_state{};
    void** g_xinput_iat_slot{};
    std::unique_ptr<PLH::x64Detour> g_xinput_export_detour{};
    std::uint64_t g_xinput_export_trampoline{};

    auto apply_stick_deadzone(SHORT& x, SHORT& y, std::int32_t deadzone) -> void
    {
        const auto wide_x = static_cast<std::int64_t>(x);
        const auto wide_y = static_cast<std::int64_t>(y);
        const auto wide_deadzone = static_cast<std::int64_t>(deadzone);
        if (wide_x * wide_x + wide_y * wide_y <= wide_deadzone * wide_deadzone)
        {
            x = 0;
            y = 0;
        }
    }

    auto apply_controller_deadzones(XINPUT_GAMEPAD& gamepad) -> void
    {
        apply_stick_deadzone(gamepad.sThumbLX, gamepad.sThumbLY, kLeftStickDeadzone);
        apply_stick_deadzone(gamepad.sThumbRX, gamepad.sThumbRY, kRightStickDeadzone);
    }

    auto client_passthrough_marker_exists() -> bool
    {
        HMODULE module{};
        if (!GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                    GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                reinterpret_cast<LPCWSTR>(&g_virtual_connected),
                &module))
        {
            return false;
        }

        std::array<wchar_t, 32768> module_path{};
        const auto length = GetModuleFileNameW(
            module,
            module_path.data(),
            static_cast<DWORD>(module_path.size()));
        if (length == 0 || length >= module_path.size())
        {
            return false;
        }

        std::error_code error;
        const auto marker = std::filesystem::path{module_path.data()}
                                .parent_path()
                                .parent_path() /
            L"client-mode.txt";
        return std::filesystem::exists(marker, error) && !error;
    }

    auto is_listen_server_world(UObject* world) -> bool
    {
        if (!world)
        {
            return false;
        }

        auto** net_driver =
            world->GetValuePtrByPropertyName<UObject*>(STR("NetDriver"));
        if (!net_driver || !*net_driver)
        {
            return false;
        }

        auto** server_connection =
            (*net_driver)->GetValuePtrByPropertyName<UObject*>(
                STR("ServerConnection"));
        return !server_connection || !*server_connection;
    }

    auto build_travel_url(const FURL& url) -> std::string
    {
        auto result = to_string(*url.Map);
        for (int32 index = 0; index < url.Op.Num(); ++index)
        {
            const auto option = to_string(*url.Op[index]);
            if (!option.empty())
            {
                auto normalized = option;
                std::transform(
                    normalized.begin(),
                    normalized.end(),
                    normalized.begin(),
                    [](unsigned char character)
                    {
                        return static_cast<char>(std::tolower(character));
                    });

                // I am converting an already-listening world's local load
                // into server travel. Replaying listen/Port here tears down
                // the live socket and then tries to bind it again, which is
                // a rather efficient way to kick the friend during loading.
                if (normalized == "listen" ||
                    normalized.starts_with("port="))
                {
                    continue;
                }
                result.append("?");
                result.append(option);
            }
        }
        return result;
    }

    auto redirect_listen_server_load_to_server_travel(
        Hook::TCallbackIterationData<bool>& callback,
        UEngine*,
        FWorldContext& world_context,
        FURL url,
        UPendingNetGame*,
        FString&) -> void
    {
        if (g_client_passthrough_mode)
        {
            return;
        }

        if (g_allow_authoritative_load_once)
        {
            // I let the travel I queued through untouched. Catching my own
            // pass would be a particularly silly infinite loading screen.
            g_allow_authoritative_load_once = false;
            return;
        }

        if (g_fail_open_next_load)
        {
            // If native travel ever cannot be resolved, I step out of the
            // game's way. A disconnected friend is bad; an immortal loading
            // button is somehow even less helpful.
            g_fail_open_next_load = false;
            return;
        }

        auto* current_world = static_cast<UObject*>(
            world_context.GetThisCurrentWorld().Get());
        if (!is_listen_server_world(current_world))
        {
            return;
        }

        if (!g_pending_authoritative_travel)
        {
            const auto destination = build_travel_url(url);
            if (destination.empty())
            {
                return;
            }
            g_pending_authoritative_travel = destination;
            Output::send<LogLevel::Verbose>(
                STR("{} travel_redirect=captured destination={}.\n"),
                kLogPrefix,
                ensure_str(destination));
        }

        // I catch every map load while the listen socket is still alive. The
        // game's level-tag helper can sneak around ProcessEvent, which was a
        // wonderfully subtle way to strand the friend in the previous map.
        callback.PreventOriginalFunctionCall();
        callback.TrySetReturnValue(true);
    }

    auto process_native_server_travel(
        UWorld* world,
        const std::string& destination) -> bool
    {
        if (!world)
        {
            return false;
        }

        auto* game_mode = world->GetAuthorityGameMode().Get();
        if (!game_mode)
        {
            return false;
        }

        const auto travel_it =
            AGameModeBase::VTableLayoutMap.find(STR("ProcessServerTravel"));
        if (travel_it == AGameModeBase::VTableLayoutMap.end() ||
            travel_it->second % sizeof(void*) != 0)
        {
            return false;
        }

        auto** vtable = *reinterpret_cast<void***>(game_mode);
        if (!vtable)
        {
            return false;
        }

        using ProcessServerTravelFn =
            void (*)(AGameModeBase*, const FString&, bool);
        auto* entry = vtable[travel_it->second / sizeof(void*)];
        auto process_server_travel =
            reinterpret_cast<ProcessServerTravelFn>(entry);
        if (!process_server_travel)
        {
            return false;
        }

        const FString url{ensure_str(destination)};
        process_server_travel(game_mode, url, false);
        return true;
    }

    auto dispatch_authoritative_travel(
        Hook::TCallbackIterationData<void>&,
        UGameViewportClient* viewport,
        float) -> void
    {
        if (!viewport || !g_pending_authoritative_travel)
        {
            return;
        }

        const auto destination = std::move(*g_pending_authoritative_travel);
        g_pending_authoritative_travel.reset();

        g_allow_authoritative_load_once = true;
        auto* world = reinterpret_cast<UWorld*>(viewport->GetWorld());
        const bool handled =
            process_native_server_travel(world, destination);
        if (!handled)
        {
            g_allow_authoritative_load_once = false;
            g_fail_open_next_load = true;
        }

        Output::send<LogLevel::Verbose>(
            STR("{} travel_redirect=dispatched destination={} native={} fail_open={}.\n"),
            kLogPrefix,
            ensure_str(destination),
            handled ? 1 : 0,
            handled ? 0 : 1);
    }

    auto set_virtual_state(std::uint16_t buttons,
                           std::int16_t left_x = 0,
                           std::int16_t left_y = 0,
                           std::int16_t right_x = 0,
                           std::int16_t right_y = 0,
                           std::uint8_t left_trigger = 0,
                           std::uint8_t right_trigger = 0) -> void
    {
        g_buttons.store(buttons, std::memory_order_release);
        g_left_x.store(left_x, std::memory_order_release);
        g_left_y.store(left_y, std::memory_order_release);
        g_right_x.store(right_x, std::memory_order_release);
        g_right_y.store(right_y, std::memory_order_release);
        g_left_trigger.store(left_trigger, std::memory_order_release);
        g_right_trigger.store(right_trigger, std::memory_order_release);
        g_packet_number.fetch_add(1, std::memory_order_acq_rel);
    }

    auto read_relay_snapshot(const limelight_mp::SharedRelayState* shared,
                             limelight_mp::SharedRelayState& snapshot) -> bool
    {
        const auto* sequence = reinterpret_cast<volatile const std::uint32_t*>(
            &shared->write_sequence);
        for (int attempt = 0; attempt < 4; ++attempt)
        {
            const auto before = *sequence;
            if ((before & 1u) != 0)
            {
                YieldProcessor();
                continue;
            }

            MemoryBarrier();
            std::memcpy(&snapshot, shared, sizeof(snapshot));
            MemoryBarrier();
            const auto after = *sequence;
            if (before == after && (after & 1u) == 0)
            {
                return true;
            }
        }
        return false;
    }

    auto relay_reader_loop(std::stop_token stop_token) -> void
    {
        HANDLE mapping{};
        const limelight_mp::SharedRelayState* shared{};
        bool relay_connected{};
        std::uint64_t polls_at_connect{};

        while (!stop_token.stop_requested())
        {
            if (!shared)
            {
                mapping = OpenFileMappingW(
                    FILE_MAP_READ,
                    FALSE,
                    limelight_mp::shared_state_name);
                if (mapping)
                {
                    shared = static_cast<const limelight_mp::SharedRelayState*>(
                        MapViewOfFile(mapping, FILE_MAP_READ, 0, 0,
                                      sizeof(limelight_mp::SharedRelayState)));
                    if (!shared)
                    {
                        CloseHandle(mapping);
                        mapping = nullptr;
                    }
                    else
                    {
                        Output::send<LogLevel::Verbose>(
                            STR("{} Local network-controller bridge attached.\n"),
                            kLogPrefix);
                    }
                }

                if (!shared)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds{500});
                    continue;
                }
            }

            limelight_mp::SharedRelayState snapshot{};
            if (read_relay_snapshot(shared, snapshot) &&
                snapshot.magic == limelight_mp::protocol_magic &&
                snapshot.version == limelight_mp::protocol_version &&
                snapshot.size == sizeof(limelight_mp::SharedRelayState))
            {
                const auto now = GetTickCount64();
                const bool fresh = snapshot.connected != 0 &&
                    now >= snapshot.last_update_tick &&
                    now - snapshot.last_update_tick <= 1000;
                if (fresh)
                {
                    const auto& state = snapshot.state;
                    set_virtual_state(
                        state.buttons,
                        state.left_x,
                        state.left_y,
                        state.right_x,
                        state.right_y,
                        state.left_trigger,
                        state.right_trigger);
                    g_virtual_connected.store(true, std::memory_order_release);
                    if (!relay_connected)
                    {
                        relay_connected = true;
                        polls_at_connect =
                            g_poll_counts[kVirtualPlayerIndex].load(std::memory_order_relaxed);
                        Output::send<LogLevel::Verbose>(
                            STR("{} Remote controller stream active on vanilla couch Player 2; xinput_polls_before={}.\n"),
                            kLogPrefix,
                            polls_at_connect);
                    }
                }
                else if (relay_connected)
                {
                    set_virtual_state(0);
                    // Keep the virtual pad present but neutral. Unreal stops
                    // polling an XInput slot after it reports disconnected;
                    // a real pad later resumes via a Windows device-arrival
                    // notification that an API hook cannot generate.
                    g_virtual_connected.store(true, std::memory_order_release);
                    relay_connected = false;
                    Output::send<LogLevel::Verbose>(
                        STR("{} Remote controller stream inactive; input returned to neutral; xinput_polls_during={}.\n"),
                        kLogPrefix,
                        g_poll_counts[kVirtualPlayerIndex].load(std::memory_order_relaxed) -
                            polls_at_connect);
                }
            }

            std::this_thread::sleep_for(std::chrono::milliseconds{8});
        }

        set_virtual_state(0);
        g_virtual_connected.store(false, std::memory_order_release);
        if (shared)
        {
            UnmapViewOfFile(shared);
        }
        if (mapping)
        {
            CloseHandle(mapping);
        }
    }

    DWORD WINAPI xinput_get_state_hook(DWORD user_index, XINPUT_STATE* state)
    {
        if (user_index < g_poll_counts.size())
        {
            g_poll_counts[user_index].fetch_add(1, std::memory_order_relaxed);
        }

        if (!g_virtual_connected.load(std::memory_order_acquire))
        {
            const auto physical_result = g_original_xinput_get_state
                ? g_original_xinput_get_state(user_index, state)
                : ERROR_DEVICE_NOT_CONNECTED;
            if (physical_result == ERROR_SUCCESS && state)
            {
                apply_controller_deadzones(state->Gamepad);
            }
            return physical_result;
        }

        if (user_index == 0)
        {
            // Unreal's UE5 input-device mapper assigns the first connected
            // gamepad to the primary local player. When the host is using only
            // keyboard/mouse, virtual slot 1 would otherwise become that first
            // pad and drive Charlie. Preserve a neutral slot-0 seat so slot 1
            // consistently maps to couch Player 2. A real host pad still wins.
            const auto physical_result = g_original_xinput_get_state
                ? g_original_xinput_get_state(user_index, state)
                : ERROR_DEVICE_NOT_CONNECTED;
            if (physical_result == ERROR_SUCCESS)
            {
                if (state)
                {
                    apply_controller_deadzones(state->Gamepad);
                }
                return physical_result;
            }
            if (!state)
            {
                return ERROR_BAD_ARGUMENTS;
            }
            std::memset(state, 0, sizeof(*state));
            state->dwPacketNumber = 1;
            if (!g_primary_seat_reported.exchange(true, std::memory_order_acq_rel))
            {
                Output::send<LogLevel::Verbose>(
                    STR("{} Neutral XInput slot 0 reserved for host; remote slot 1 remains couch Player 2.\n"),
                    kLogPrefix);
            }
            return ERROR_SUCCESS;
        }

        if (user_index != kVirtualPlayerIndex)
        {
            return g_original_xinput_get_state
                       ? g_original_xinput_get_state(user_index, state)
                       : ERROR_DEVICE_NOT_CONNECTED;
        }

        g_virtual_poll_count.fetch_add(1, std::memory_order_relaxed);

        if (!state)
        {
            return ERROR_BAD_ARGUMENTS;
        }

        std::memset(state, 0, sizeof(*state));
        state->dwPacketNumber = g_packet_number.load(std::memory_order_acquire);
        state->Gamepad.wButtons = g_buttons.load(std::memory_order_acquire);
        state->Gamepad.sThumbLX = g_left_x.load(std::memory_order_acquire);
        state->Gamepad.sThumbLY = g_left_y.load(std::memory_order_acquire);
        state->Gamepad.sThumbRX = g_right_x.load(std::memory_order_acquire);
        state->Gamepad.sThumbRY = g_right_y.load(std::memory_order_acquire);
        state->Gamepad.bLeftTrigger = g_left_trigger.load(std::memory_order_acquire);
        state->Gamepad.bRightTrigger = g_right_trigger.load(std::memory_order_acquire);
        return ERROR_SUCCESS;
    }

    auto equals_ignore_case(std::string_view left, std::string_view right) -> bool
    {
        if (left.size() != right.size())
        {
            return false;
        }

        for (std::size_t index = 0; index < left.size(); ++index)
        {
            const auto left_char = static_cast<unsigned char>(left[index]);
            const auto right_char = static_cast<unsigned char>(right[index]);
            if (std::tolower(left_char) != std::tolower(right_char))
            {
                return false;
            }
        }
        return true;
    }

    auto install_xinput_iat_hook() -> bool
    {
        auto* module = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(nullptr));
        if (!module)
        {
            return false;
        }

        auto* dos_header = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
        if (dos_header->e_magic != IMAGE_DOS_SIGNATURE)
        {
            return false;
        }

        auto* nt_headers = reinterpret_cast<IMAGE_NT_HEADERS*>(module + dos_header->e_lfanew);
        if (nt_headers->Signature != IMAGE_NT_SIGNATURE)
        {
            return false;
        }

        const auto& import_directory =
            nt_headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
        if (!import_directory.VirtualAddress)
        {
            return false;
        }

        auto* descriptor = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
            module + import_directory.VirtualAddress);
        for (; descriptor->Name; ++descriptor)
        {
            const auto* library_name = reinterpret_cast<const char*>(module + descriptor->Name);
            if (!equals_ignore_case(library_name, "XINPUT1_4.dll"))
            {
                continue;
            }

            auto* first_thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(
                module + descriptor->FirstThunk);
            auto* original_thunk = descriptor->OriginalFirstThunk
                                       ? reinterpret_cast<IMAGE_THUNK_DATA*>(
                                             module + descriptor->OriginalFirstThunk)
                                       : first_thunk;

            for (; original_thunk->u1.AddressOfData; ++original_thunk, ++first_thunk)
            {
                if (IMAGE_SNAP_BY_ORDINAL(original_thunk->u1.Ordinal))
                {
                    continue;
                }

                const auto* import = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(
                    module + original_thunk->u1.AddressOfData);
                if (std::strcmp(reinterpret_cast<const char*>(import->Name), "XInputGetState") != 0)
                {
                    continue;
                }

                auto** slot = reinterpret_cast<void**>(&first_thunk->u1.Function);
                DWORD old_protection{};
                if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old_protection))
                {
                    return false;
                }

                g_original_xinput_get_state = reinterpret_cast<XInputGetStateFn>(*slot);
                *slot = reinterpret_cast<void*>(&xinput_get_state_hook);
                g_xinput_iat_slot = slot;

                DWORD ignored{};
                VirtualProtect(slot, sizeof(void*), old_protection, &ignored);
                FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
                return true;
            }
        }
        return false;
    }

    auto install_xinput_export_hook() -> bool
    {
        const auto xinput_module = LoadLibraryW(L"XINPUT1_4.dll");
        if (!xinput_module)
        {
            return false;
        }

        const auto xinput_get_state = GetProcAddress(xinput_module, "XInputGetState");
        if (!xinput_get_state)
        {
            return false;
        }

        g_original_xinput_get_state = std::bit_cast<XInputGetStateFn>(xinput_get_state);
        g_xinput_export_detour = std::make_unique<PLH::x64Detour>(
            std::bit_cast<std::uint64_t>(g_original_xinput_get_state),
            std::bit_cast<std::uint64_t>(&xinput_get_state_hook),
            &g_xinput_export_trampoline);
        if (!g_xinput_export_detour->hook())
        {
            g_xinput_export_detour.reset();
            return false;
        }

        g_original_xinput_get_state =
            std::bit_cast<XInputGetStateFn>(g_xinput_export_trampoline);
        return true;
    }

    auto install_xinput_delay_iat_hook() -> bool
    {
        auto* module = reinterpret_cast<std::uint8_t*>(GetModuleHandleW(nullptr));
        if (!module)
        {
            return false;
        }

        auto* dos_header = reinterpret_cast<IMAGE_DOS_HEADER*>(module);
        if (dos_header->e_magic != IMAGE_DOS_SIGNATURE)
        {
            return false;
        }

        auto* nt_headers = reinterpret_cast<IMAGE_NT_HEADERS*>(module + dos_header->e_lfanew);
        if (nt_headers->Signature != IMAGE_NT_SIGNATURE)
        {
            return false;
        }

        const auto& delay_directory =
            nt_headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DELAY_IMPORT];
        if (!delay_directory.VirtualAddress)
        {
            return false;
        }

        auto* descriptor = reinterpret_cast<ImgDelayDescr*>(
            module + delay_directory.VirtualAddress);
        for (; descriptor->rvaDLLName; ++descriptor)
        {
            if ((descriptor->grAttrs & dlattrRva) == 0)
            {
                continue;
            }

            const auto* library_name = reinterpret_cast<const char*>(
                module + descriptor->rvaDLLName);
            if (!equals_ignore_case(library_name, "XINPUT1_4.dll"))
            {
                continue;
            }

            auto* delay_iat = reinterpret_cast<IMAGE_THUNK_DATA*>(
                module + descriptor->rvaIAT);
            auto* delay_int = reinterpret_cast<IMAGE_THUNK_DATA*>(
                module + descriptor->rvaINT);
            for (; delay_int->u1.AddressOfData; ++delay_int, ++delay_iat)
            {
                if (IMAGE_SNAP_BY_ORDINAL(delay_int->u1.Ordinal))
                {
                    continue;
                }

                const auto* import = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(
                    module + delay_int->u1.AddressOfData);
                if (std::strcmp(reinterpret_cast<const char*>(import->Name), "XInputGetState") != 0)
                {
                    continue;
                }

                const auto xinput_module = LoadLibraryW(L"XINPUT1_4.dll");
                if (!xinput_module)
                {
                    return false;
                }
                const auto original_proc = GetProcAddress(xinput_module, "XInputGetState");
                if (!original_proc)
                {
                    return false;
                }
                g_original_xinput_get_state = std::bit_cast<XInputGetStateFn>(original_proc);

                auto** slot = reinterpret_cast<void**>(&delay_iat->u1.Function);
                DWORD old_protection{};
                if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old_protection))
                {
                    return false;
                }

                *slot = reinterpret_cast<void*>(&xinput_get_state_hook);
                g_xinput_iat_slot = slot;

                DWORD ignored{};
                VirtualProtect(slot, sizeof(void*), old_protection, &ignored);
                FlushInstructionCache(GetCurrentProcess(), slot, sizeof(void*));
                return true;
            }
        }
        return false;
    }

    auto restore_xinput_iat_hook() -> void
    {
        if (!g_xinput_iat_slot || !g_original_xinput_get_state)
        {
            return;
        }

        DWORD old_protection{};
        if (VirtualProtect(g_xinput_iat_slot, sizeof(void*), PAGE_READWRITE, &old_protection))
        {
            if (*g_xinput_iat_slot == reinterpret_cast<void*>(&xinput_get_state_hook))
            {
                *g_xinput_iat_slot = reinterpret_cast<void*>(g_original_xinput_get_state);
            }
            DWORD ignored{};
            VirtualProtect(g_xinput_iat_slot, sizeof(void*), old_protection, &ignored);
            FlushInstructionCache(GetCurrentProcess(), g_xinput_iat_slot, sizeof(void*));
        }

        g_xinput_iat_slot = nullptr;
        g_original_xinput_get_state = nullptr;
    }

    auto restore_xinput_export_hook() -> void
    {
        if (g_xinput_export_detour)
        {
            g_xinput_export_detour->unHook();
            g_xinput_export_detour.reset();
        }
        g_xinput_export_trampoline = 0;
        g_original_xinput_get_state = nullptr;
    }

    auto interruptible_wait(std::stop_token stop_token,
                            std::uint32_t generation,
                            std::chrono::milliseconds duration) -> bool
    {
        constexpr auto slice = std::chrono::milliseconds{20};
        auto remaining = duration;
        while (remaining.count() > 0)
        {
            if (stop_token.stop_requested() ||
                generation != g_test_generation.load(std::memory_order_acquire))
            {
                return false;
            }
            const auto current = std::min(remaining, slice);
            std::this_thread::sleep_for(current);
            remaining -= current;
        }
        return true;
    }
}

class LimelightMPNative final : public CppUserModBase
{
  public:
    LimelightMPNative()
    {
        ModName = STR("LimelightMPNative");
        ModVersion = STR("0.1.0");
        ModDescription = STR("Raw virtual-controller input foundation for LimelightMP");
        ModAuthors = STR("LimelightMP");

        const bool export_hook_installed = install_xinput_export_hook();
        const bool regular_hook_installed =
            export_hook_installed ? false : install_xinput_iat_hook();
        const bool delay_hook_installed =
            (export_hook_installed || regular_hook_installed)
                ? false
                : install_xinput_delay_iat_hook();
        const bool installed =
            export_hook_installed || regular_hook_installed || delay_hook_installed;
        g_client_passthrough_mode = client_passthrough_marker_exists();
        if (installed)
        {
            set_virtual_state(0);
            g_virtual_connected.store(!g_client_passthrough_mode, std::memory_order_release);
        }
        Output::send<LogLevel::Verbose>(
            STR("{} XInput boundary hook installed={} kind={} virtual_index={} mode={}.\n"),
            kLogPrefix,
            installed ? 1 : 0,
            export_hook_installed ? STR("export") :
                (regular_hook_installed ? STR("regular") :
                    (delay_hook_installed ? STR("delay") : STR("none"))),
            kVirtualPlayerIndex,
            g_client_passthrough_mode ? STR("client-deadzone") : STR("host-couch"));
        Output::send<LogLevel::Verbose>(
            STR("{} Controller deadzones active left={} right={}.\n"),
            kLogPrefix,
            kLeftStickDeadzone,
            kRightStickDeadzone);
    }

    ~LimelightMPNative() override
    {
        m_relay_thread.request_stop();
        if (m_relay_thread.joinable())
        {
            m_relay_thread.join();
        }
        m_test_thread.request_stop();
        if (m_test_thread.joinable())
        {
            m_test_thread.join();
        }
        g_virtual_connected.store(false, std::memory_order_release);
        if (g_xinput_export_detour)
        {
            restore_xinput_export_hook();
        }
        else
        {
            restore_xinput_iat_hook();
        }
    }

    auto on_unreal_init() -> void override
    {
        if (!g_client_passthrough_mode)
        {
            m_relay_thread = std::jthread(relay_reader_loop);
        }

        Hook::RegisterLoadMapPreCallback(
            redirect_listen_server_load_to_server_travel,
            {false, false, STR("LimelightMPNative"), STR("AuthoritativeTravel")});
        Hook::RegisterGameViewportClientTickPreCallback(
            dispatch_authoritative_travel,
            {false, false, STR("LimelightMPNative"), STR("DispatchAuthoritativeTravel")});
        Output::send<LogLevel::Verbose>(
            STR("{} travel_hooks enabled=1 mode=native-game-mode-servertravel.\n"),
            kLogPrefix);

        Output::send<LogLevel::Verbose>(
            g_client_passthrough_mode
                ? STR("{} Client controller deadzone filter ready; virtual couch pad disabled.\n")
                : STR("{} Network-controller bridge ready; waiting for LimelightMP host relay.\n"),
            kLogPrefix);
    }

  private:
    std::jthread m_relay_thread{};
    std::jthread m_test_thread{};

    auto start_raw_input_test() -> void
    {
        m_test_thread.request_stop();
        if (m_test_thread.joinable())
        {
            m_test_thread.join();
        }

        const auto generation = g_test_generation.fetch_add(1, std::memory_order_acq_rel) + 1;
        for (auto& poll_count : g_poll_counts)
        {
            poll_count.store(0, std::memory_order_relaxed);
        }
        g_virtual_poll_count.store(0, std::memory_order_relaxed);
        g_virtual_connected.store(true, std::memory_order_release);
        set_virtual_state(0);

        Output::send<LogLevel::Verbose>(
            STR("{} raw_test=armed generation={} delay_ms=2500.\n"),
            kLogPrefix,
            generation);

        m_test_thread = std::jthread([generation](std::stop_token stop_token) {
            if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{2500}))
            {
                return;
            }

            Output::send<LogLevel::Verbose>(
                STR("{} raw_test=phase phase=initial_walk duration_ms=1800.\n"),
                kLogPrefix);
            set_virtual_state(0, 0, 26000);
            if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{1800}))
            {
                return;
            }
            set_virtual_state(0);
            if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{300}))
            {
                return;
            }

            for (int dodge = 1; dodge <= 10; ++dodge)
            {
                Output::send<LogLevel::Verbose>(
                    STR("{} raw_test=phase phase=dodge index={}/10.\n"),
                    kLogPrefix,
                    dodge);
                set_virtual_state(XINPUT_GAMEPAD_A);
                if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{100}))
                {
                    return;
                }
                set_virtual_state(0);
                if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{800}))
                {
                    return;
                }
            }

            if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{500}))
            {
                return;
            }
            Output::send<LogLevel::Verbose>(
                STR("{} raw_test=phase phase=post_dodge_walk duration_ms=1800.\n"),
                kLogPrefix);
            set_virtual_state(0, 0, 26000);
            if (!interruptible_wait(stop_token, generation, std::chrono::milliseconds{1800}))
            {
                return;
            }
            set_virtual_state(0);
            Output::send<LogLevel::Verbose>(
                STR("{} raw_test=complete generation={} polls=[{},{},{},{}] virtual_polls={}.\n"),
                kLogPrefix,
                generation,
                g_poll_counts[0].load(std::memory_order_relaxed),
                g_poll_counts[1].load(std::memory_order_relaxed),
                g_poll_counts[2].load(std::memory_order_relaxed),
                g_poll_counts[3].load(std::memory_order_relaxed),
                g_virtual_poll_count.load(std::memory_order_relaxed));
        });
    }
};

#define LIMELIGHT_MP_NATIVE_API __declspec(dllexport)

extern "C"
{
    LIMELIGHT_MP_NATIVE_API CppUserModBase* start_mod()
    {
        return new LimelightMPNative();
    }

    LIMELIGHT_MP_NATIVE_API void uninstall_mod(CppUserModBase* mod)
    {
        delete mod;
    }
}
