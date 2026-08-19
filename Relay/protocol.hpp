#pragma once

#include <array>
#include <cstdint>

namespace limelight_mp
{
    inline constexpr std::uint32_t protocol_magic = 0x31504D4C; // "LMP1"
    inline constexpr std::uint16_t protocol_version = 1;
    inline constexpr wchar_t shared_state_name[] =
        L"Local\\LimelightMP.ControllerState.v1";

#pragma pack(push, 1)
    struct ControllerState
    {
        std::uint16_t buttons{};
        std::uint8_t left_trigger{};
        std::uint8_t right_trigger{};
        std::int16_t left_x{};
        std::int16_t left_y{};
        std::int16_t right_x{};
        std::int16_t right_y{};
    };

    struct RelayPacket
    {
        std::uint32_t magic{protocol_magic};
        std::uint16_t version{protocol_version};
        std::uint16_t size{sizeof(RelayPacket)};
        std::array<std::uint8_t, 16> token{};
        std::uint32_t sequence{};
        std::uint32_t flags{};
        ControllerState state{};
    };

#pragma pack(pop)

    inline constexpr std::uint32_t packet_flag_connected = 1;

    struct SharedRelayState
    {
        std::uint32_t magic{protocol_magic};
        std::uint16_t version{protocol_version};
        std::uint16_t size{sizeof(SharedRelayState)};
        alignas(4) std::uint32_t write_sequence{};
        std::uint32_t connected{};
        std::uint64_t last_update_tick{};
        ControllerState state{};
    };

    static_assert(sizeof(ControllerState) == 12);
    static_assert(sizeof(RelayPacket) == 44);
}
