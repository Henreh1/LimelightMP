#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <WinSock2.h>
#include <Windows.h>
#include <Xinput.h>
#include <Ws2tcpip.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "protocol.hpp"

using namespace std::chrono_literals;
using limelight_mp::ControllerState;
using limelight_mp::RelayPacket;
using limelight_mp::SharedRelayState;

namespace
{
    std::atomic<bool> g_running{true};
    constexpr std::int32_t kLeftStickDeadzone = 9000;
    constexpr std::int32_t kRightStickDeadzone = 10000;

    enum class LineKind
    {
        log,
        error,
        gameplay,
        network,
        warning
    };

    auto apply_stick_deadzone(std::int16_t& x,
                              std::int16_t& y,
                              std::int32_t deadzone) -> void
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

    BOOL WINAPI console_handler(DWORD signal)
    {
        if (signal == CTRL_C_EVENT || signal == CTRL_BREAK_EVENT || signal == CTRL_CLOSE_EVENT)
        {
            g_running.store(false, std::memory_order_release);
            return TRUE;
        }
        return FALSE;
    }

    auto print_line(LineKind kind, const std::string& message) -> void
    {
        const auto output = GetStdHandle(STD_OUTPUT_HANDLE);
        CONSOLE_SCREEN_BUFFER_INFO previous{};
        const auto restore_color = output != INVALID_HANDLE_VALUE &&
                                   GetConsoleScreenBufferInfo(output, &previous) != FALSE;
        WORD color = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
        const char* label = "LOG";
        switch (kind)
        {
        case LineKind::error:
            color = FOREGROUND_RED | FOREGROUND_INTENSITY;
            label = "ERROR";
            break;
        case LineKind::gameplay:
            color = FOREGROUND_BLUE | FOREGROUND_INTENSITY;
            label = "GAMEPLAY";
            break;
        case LineKind::network:
            color = FOREGROUND_GREEN | FOREGROUND_INTENSITY;
            label = "NETWORK";
            break;
        case LineKind::warning:
            color = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY;
            label = "WARNING";
            break;
        case LineKind::log:
        default:
            break;
        }

        if (output != INVALID_HANDLE_VALUE)
        {
            SetConsoleTextAttribute(output, color);
        }
        std::printf("[LimelightMP][%s] %s\n", label, message.c_str());
        std::fflush(stdout);
        if (restore_color)
        {
            SetConsoleTextAttribute(output, previous.wAttributes);
        }
    }

    auto parse_port(std::string_view text) -> std::optional<std::uint16_t>
    {
        unsigned value{};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
            value < 1024 || value > 65535)
        {
            return std::nullopt;
        }
        return static_cast<std::uint16_t>(value);
    }

    auto hex_value(char character) -> int
    {
        if (character >= '0' && character <= '9')
        {
            return character - '0';
        }
        if (character >= 'a' && character <= 'f')
        {
            return character - 'a' + 10;
        }
        if (character >= 'A' && character <= 'F')
        {
            return character - 'A' + 10;
        }
        return -1;
    }

    auto parse_token(std::string_view text) -> std::optional<std::array<std::uint8_t, 16>>
    {
        if (text.size() != 32)
        {
            return std::nullopt;
        }

        std::array<std::uint8_t, 16> token{};
        for (std::size_t index = 0; index < token.size(); ++index)
        {
            const int high = hex_value(text[index * 2]);
            const int low = hex_value(text[index * 2 + 1]);
            if (high < 0 || low < 0)
            {
                return std::nullopt;
            }
            token[index] = static_cast<std::uint8_t>((high << 4) | low);
        }
        return token;
    }

    struct Options
    {
        enum class Mode
        {
            host,
            client,
        } mode{};

        std::string address{"127.0.0.1"};
        std::uint16_t port{7778};
        std::array<std::uint8_t, 16> token{};
        bool pattern{};
        bool button_scan{};
    };

    auto parse_options(int argc, char** argv) -> std::optional<Options>
    {
        Options options{};
        bool mode_set{};
        bool token_set{};

        for (int index = 1; index < argc; ++index)
        {
            const std::string_view argument{argv[index]};
            if (argument == "--host")
            {
                options.mode = Options::Mode::host;
                mode_set = true;
            }
            else if (argument == "--client")
            {
                options.mode = Options::Mode::client;
                mode_set = true;
            }
            else if (argument == "--pattern")
            {
                options.pattern = true;
            }
            else if (argument == "--button-scan")
            {
                options.button_scan = true;
            }
            else if (argument == "--address" && index + 1 < argc)
            {
                options.address = argv[++index];
            }
            else if (argument == "--port" && index + 1 < argc)
            {
                const auto port = parse_port(argv[++index]);
                if (!port)
                {
                    return std::nullopt;
                }
                options.port = *port;
            }
            else if (argument == "--token" && index + 1 < argc)
            {
                const auto token = parse_token(argv[++index]);
                if (!token)
                {
                    return std::nullopt;
                }
                options.token = *token;
                token_set = true;
            }
            else
            {
                return std::nullopt;
            }
        }

        if (!mode_set || !token_set ||
            (options.mode == Options::Mode::host && (options.pattern || options.button_scan)) ||
            (options.pattern && options.button_scan))
        {
            return std::nullopt;
        }
        return options;
    }

    auto write_shared_state(SharedRelayState* shared,
                            bool connected,
                            const ControllerState& state) -> void
    {
        auto* sequence = reinterpret_cast<volatile LONG*>(&shared->write_sequence);
        InterlockedIncrement(sequence);
        MemoryBarrier();
        shared->connected = connected ? 1u : 0u;
        shared->last_update_tick = GetTickCount64();
        shared->state = state;
        MemoryBarrier();
        InterlockedIncrement(sequence);
    }

    auto run_host(const Options& options) -> int
    {
        const HANDLE mapping = CreateFileMappingW(
            INVALID_HANDLE_VALUE,
            nullptr,
            PAGE_READWRITE,
            0,
            static_cast<DWORD>(sizeof(SharedRelayState)),
            limelight_mp::shared_state_name);
        if (!mapping)
        {
            print_line(LineKind::error, "Could not create the local controller bridge.");
            return 2;
        }

        auto* shared = static_cast<SharedRelayState*>(MapViewOfFile(
            mapping,
            FILE_MAP_ALL_ACCESS,
            0,
            0,
            sizeof(SharedRelayState)));
        if (!shared)
        {
            CloseHandle(mapping);
            print_line(LineKind::error, "Could not map the local controller bridge.");
            return 2;
        }
        *shared = SharedRelayState{};

        const SOCKET socket_handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_handle == INVALID_SOCKET)
        {
            UnmapViewOfFile(shared);
            CloseHandle(mapping);
            print_line(LineKind::error, "Could not create the host input socket.");
            return 2;
        }

        DWORD timeout_ms = 100;
        setsockopt(socket_handle, SOL_SOCKET, SO_RCVTIMEO,
                   reinterpret_cast<const char*>(&timeout_ms), sizeof(timeout_ms));

        sockaddr_in local{};
        local.sin_family = AF_INET;
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        local.sin_port = htons(options.port);
        if (bind(socket_handle, reinterpret_cast<const sockaddr*>(&local), sizeof(local)) == SOCKET_ERROR)
        {
            closesocket(socket_handle);
            UnmapViewOfFile(shared);
            CloseHandle(mapping);
            print_line(LineKind::error, "Could not listen on UDP port " + std::to_string(options.port) + ".");
            return 2;
        }

        print_line(LineKind::network, "Host input relay ready on UDP " + std::to_string(options.port) + ".");
        print_line(LineKind::network, "Waiting for the friend's authenticated controller stream...");

        bool connected{};
        bool sender_known{};
        bool timeout_reported{};
        std::uint64_t last_valid_tick{};
        std::uint32_t last_sequence{};
        sockaddr_in last_sender{};

        while (g_running.load(std::memory_order_acquire))
        {
            RelayPacket packet{};
            sockaddr_in sender{};
            int sender_size = sizeof(sender);
            const int received = recvfrom(
                socket_handle,
                reinterpret_cast<char*>(&packet),
                sizeof(packet),
                0,
                reinterpret_cast<sockaddr*>(&sender),
                &sender_size);

            if (received == sizeof(packet) &&
                packet.magic == limelight_mp::protocol_magic &&
                packet.version == limelight_mp::protocol_version &&
                packet.size == sizeof(packet) &&
                packet.token == options.token)
            {
                const bool sender_changed = !sender_known ||
                    sender.sin_addr.s_addr != last_sender.sin_addr.s_addr ||
                    sender.sin_port != last_sender.sin_port;
                if (sender_changed || packet.sequence > last_sequence)
                {
                    last_sender = sender;
                    sender_known = true;
                    last_sequence = packet.sequence;
                    last_valid_tick = GetTickCount64();
                    connected = (packet.flags & limelight_mp::packet_flag_connected) != 0;
                    timeout_reported = false;
                    write_shared_state(shared, connected, packet.state);

                    if (sender_changed)
                    {
                        char address_buffer[INET_ADDRSTRLEN]{};
                        inet_ntop(AF_INET, &sender.sin_addr, address_buffer, sizeof(address_buffer));
                        print_line(LineKind::network, std::string{"Friend input connected from "} + address_buffer + ".");
                    }
                }
            }

            const auto now = GetTickCount64();
            if (connected && now - last_valid_tick > 500)
            {
                write_shared_state(shared, true, ControllerState{});
                if (!timeout_reported)
                {
                    print_line(LineKind::warning, "Input paused; holding Chuckles neutral until packets resume.");
                    timeout_reported = true;
                }
            }
            if (connected && now - last_valid_tick > 5000)
            {
                connected = false;
                write_shared_state(shared, false, ControllerState{});
                print_line(LineKind::network, "Friend input disconnected.");
            }
        }

        write_shared_state(shared, false, ControllerState{});
        closesocket(socket_handle);
        UnmapViewOfFile(shared);
        CloseHandle(mapping);
        print_line(LineKind::log, "Host input relay stopped safely.");
        return 0;
    }

    auto key_down(int key) -> bool
    {
        return (GetAsyncKeyState(key) & 0x8000) != 0;
    }

    auto keyboard_state() -> ControllerState
    {
        ControllerState state{};
        const int horizontal = (key_down('D') ? 1 : 0) - (key_down('A') ? 1 : 0);
        const int vertical = (key_down('W') ? 1 : 0) - (key_down('S') ? 1 : 0);
        state.left_x = static_cast<std::int16_t>(horizontal * 26000);
        state.left_y = static_cast<std::int16_t>(vertical * 26000);

        const int look_horizontal = (key_down(VK_RIGHT) ? 1 : 0) - (key_down(VK_LEFT) ? 1 : 0);
        const int look_vertical = (key_down(VK_UP) ? 1 : 0) - (key_down(VK_DOWN) ? 1 : 0);
        state.right_x = static_cast<std::int16_t>(look_horizontal * 22000);
        state.right_y = static_cast<std::int16_t>(look_vertical * 22000);

        if (key_down(VK_LBUTTON)) state.buttons |= XINPUT_GAMEPAD_X;
        if (key_down(VK_RBUTTON)) state.buttons |= XINPUT_GAMEPAD_Y;
        if (key_down(VK_SPACE)) state.buttons |= XINPUT_GAMEPAD_A;
        if (key_down('E')) state.buttons |= XINPUT_GAMEPAD_B;
        if (key_down('Q')) state.buttons |= XINPUT_GAMEPAD_LEFT_SHOULDER;
        if (key_down('R')) state.buttons |= XINPUT_GAMEPAD_RIGHT_SHOULDER;
        if (key_down(VK_RETURN)) state.buttons |= XINPUT_GAMEPAD_START;
        if (key_down(VK_BACK)) state.buttons |= XINPUT_GAMEPAD_BACK;
        if (key_down(VK_LSHIFT)) state.left_trigger = 255;
        if (key_down(VK_LCONTROL)) state.right_trigger = 255;
        return state;
    }

    auto physical_controller_state() -> std::optional<ControllerState>
    {
        XINPUT_STATE input{};
        if (XInputGetState(0, &input) != ERROR_SUCCESS)
        {
            return std::nullopt;
        }

        ControllerState state{};
        state.buttons = input.Gamepad.wButtons;
        state.left_trigger = input.Gamepad.bLeftTrigger;
        state.right_trigger = input.Gamepad.bRightTrigger;
        state.left_x = input.Gamepad.sThumbLX;
        state.left_y = input.Gamepad.sThumbLY;
        state.right_x = input.Gamepad.sThumbRX;
        state.right_y = input.Gamepad.sThumbRY;
        apply_stick_deadzone(state.left_x, state.left_y, kLeftStickDeadzone);
        apply_stick_deadzone(state.right_x, state.right_y, kRightStickDeadzone);
        return state;
    }

    auto pattern_state(std::chrono::milliseconds elapsed) -> ControllerState
    {
        ControllerState state{};
        if (elapsed >= 2500ms && elapsed < 4300ms)
        {
            state.left_y = 26000;
            return state;
        }

        const auto dodge_start = 4600ms;
        const auto dodge_end = dodge_start + 10 * 900ms;
        if (elapsed >= dodge_start && elapsed < dodge_end)
        {
            const auto within_dodge = (elapsed - dodge_start) % 900ms;
            if (within_dodge < 100ms)
            {
                state.buttons = XINPUT_GAMEPAD_A;
            }
            return state;
        }

        if (elapsed >= dodge_end + 500ms && elapsed < dodge_end + 2300ms)
        {
            state.left_y = 26000;
        }
        return state;
    }

    struct ButtonScanStep
    {
        const char* name;
        std::uint16_t buttons;
        std::uint8_t left_trigger;
        std::uint8_t right_trigger;
    };

    constexpr std::array button_scan_steps{
        ButtonScanStep{"A", XINPUT_GAMEPAD_A, 0, 0},
        ButtonScanStep{"B", XINPUT_GAMEPAD_B, 0, 0},
        ButtonScanStep{"X", XINPUT_GAMEPAD_X, 0, 0},
        ButtonScanStep{"Y", XINPUT_GAMEPAD_Y, 0, 0},
        ButtonScanStep{"left bumper", XINPUT_GAMEPAD_LEFT_SHOULDER, 0, 0},
        ButtonScanStep{"right bumper", XINPUT_GAMEPAD_RIGHT_SHOULDER, 0, 0},
        ButtonScanStep{"left trigger", 0, 255, 0},
        ButtonScanStep{"right trigger", 0, 0, 255},
        ButtonScanStep{"left stick click", XINPUT_GAMEPAD_LEFT_THUMB, 0, 0},
        ButtonScanStep{"right stick click", XINPUT_GAMEPAD_RIGHT_THUMB, 0, 0},
    };

    constexpr auto button_scan_lead_in = 2000ms;
    constexpr auto button_scan_step_duration = 1800ms;
    constexpr auto button_scan_press_duration = 180ms;
    constexpr auto button_scan_pulse_duration = 450ms;

    auto button_scan_state(std::chrono::milliseconds elapsed) -> ControllerState
    {
        ControllerState state{};
        if (elapsed < button_scan_lead_in)
        {
            return state;
        }

        const auto scan_elapsed = elapsed - button_scan_lead_in;
        const auto index = static_cast<std::size_t>(scan_elapsed / button_scan_step_duration);
        if (index >= button_scan_steps.size())
        {
            return state;
        }

        const auto within_step = scan_elapsed % button_scan_step_duration;
        if ((within_step % button_scan_pulse_duration) < button_scan_press_duration)
        {
            const auto& step = button_scan_steps[index];
            state.buttons = step.buttons;
            state.left_trigger = step.left_trigger;
            state.right_trigger = step.right_trigger;
        }
        return state;
    }

    auto run_client(const Options& options) -> int
    {
        addrinfo hints{};
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        hints.ai_protocol = IPPROTO_UDP;
        addrinfo* resolved{};
        const std::string port = std::to_string(options.port);
        if (getaddrinfo(options.address.c_str(), port.c_str(), &hints, &resolved) != 0 || !resolved)
        {
            print_line(LineKind::error, "Could not resolve host address " + options.address + ".");
            return 2;
        }

        const SOCKET socket_handle = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_handle == INVALID_SOCKET)
        {
            freeaddrinfo(resolved);
            print_line(LineKind::error, "Could not create the client input socket.");
            return 2;
        }

        RelayPacket packet{};
        packet.token = options.token;
        packet.flags = limelight_mp::packet_flag_connected;
        const auto started = std::chrono::steady_clock::now();
        auto next_frame = started;
        bool controller_reported{};
        bool keyboard_reported{};
        std::size_t reported_scan_step = button_scan_steps.size();

        print_line(LineKind::network, "Sending authenticated input to " + options.address + ":" + port + ".");
        if (options.pattern)
        {
            print_line(LineKind::gameplay, "Automatic walk / ten dodges / walk pattern armed.");
        }
        else if (options.button_scan)
        {
            print_line(LineKind::gameplay, "Automatic dodge-button check armed. Watch Chuckles and this window.");
            print_line(LineKind::gameplay, "Each named control will be tapped four times.");
        }

        while (g_running.load(std::memory_order_acquire))
        {
            const auto now = std::chrono::steady_clock::now();
            if (options.pattern)
            {
                packet.state = pattern_state(
                    std::chrono::duration_cast<std::chrono::milliseconds>(now - started));
                if (now - started > 17s)
                {
                    g_running.store(false, std::memory_order_release);
                }
            }
            else if (options.button_scan)
            {
                const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - started);
                packet.state = button_scan_state(elapsed);

                if (elapsed >= button_scan_lead_in)
                {
                    const auto index = static_cast<std::size_t>(
                        (elapsed - button_scan_lead_in) / button_scan_step_duration);
                    if (index < button_scan_steps.size() && index != reported_scan_step)
                    {
                        reported_scan_step = index;
                        print_line(LineKind::gameplay, std::string{"Now tapping "} + button_scan_steps[index].name + ".");
                    }
                }

                const auto scan_duration = button_scan_lead_in +
                    button_scan_step_duration * button_scan_steps.size() + 500ms;
                if (elapsed > scan_duration)
                {
                    g_running.store(false, std::memory_order_release);
                }
            }
            else if (const auto controller = physical_controller_state())
            {
                packet.state = *controller;
                if (!controller_reported)
                {
                    print_line(LineKind::gameplay, "Using Xbox controller input.");
                    controller_reported = true;
                }
            }
            else
            {
                packet.state = keyboard_state();
                if (!keyboard_reported)
                {
                    print_line(LineKind::gameplay, "Using mouse and keyboard mapping.");
                    keyboard_reported = true;
                }
            }

            ++packet.sequence;
            sendto(socket_handle,
                   reinterpret_cast<const char*>(&packet),
                   sizeof(packet),
                   0,
                   resolved->ai_addr,
                   static_cast<int>(resolved->ai_addrlen));

            next_frame += 16ms;
            std::this_thread::sleep_until(next_frame);
            if (next_frame < std::chrono::steady_clock::now() - 100ms)
            {
                next_frame = std::chrono::steady_clock::now();
            }
        }

        packet.flags = 0;
        packet.state = {};
        ++packet.sequence;
        for (int repeat = 0; repeat < 3; ++repeat)
        {
            sendto(socket_handle,
                   reinterpret_cast<const char*>(&packet),
                   sizeof(packet),
                   0,
                   resolved->ai_addr,
                   static_cast<int>(resolved->ai_addrlen));
        }

        closesocket(socket_handle);
        freeaddrinfo(resolved);
        print_line(LineKind::log, "Client input relay stopped safely.");
        return 0;
    }
}

int main(int argc, char** argv)
{
    SetConsoleTitleW(L"LimelightMP");
    SetConsoleCtrlHandler(console_handler, TRUE);

    const auto options = parse_options(argc, argv);
    if (!options)
    {
        std::fprintf(stderr,
                     "LimelightMP relay\n"
                     "  Host:   LimelightMPRelay.exe --host --port 7778 --token <32 hex>\n"
                     "  Friend: LimelightMPRelay.exe --client --address <host> --port 7778 --token <32 hex> [--pattern | --button-scan]\n");
        return 1;
    }

    WSADATA winsock{};
    if (WSAStartup(MAKEWORD(2, 2), &winsock) != 0)
    {
        print_line(LineKind::error, "Windows networking could not start.");
        return 2;
    }

    const int result = options->mode == Options::Mode::host
                           ? run_host(*options)
                           : run_client(*options);
    WSACleanup();
    return result;
}
