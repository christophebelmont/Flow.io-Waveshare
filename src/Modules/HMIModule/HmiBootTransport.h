#pragma once
// Boot-only explicit selection of the single Nextion transport.
#include <stdint.h>
#include <string_view>

enum class HmiBootTransport : uint8_t {
    Disabled = 0,
    LocalUart,
    RemoteUdp,
};

constexpr bool isHmiTransportValid(std::string_view value)
{
    return value == "local" || value == "remote" || value == "none";
}

// Missing or invalid persisted data uses the documented local default.
// UART availability and peer presence never change the user's selection.
constexpr HmiBootTransport selectHmiBootTransport(std::string_view value)
{
    if (value == "remote") return HmiBootTransport::RemoteUdp;
    if (value == "none") return HmiBootTransport::Disabled;
    return HmiBootTransport::LocalUart;
}

constexpr const char* hmiBootTransportName(HmiBootTransport choice)
{
    switch (choice) {
        case HmiBootTransport::LocalUart: return "local";
        case HmiBootTransport::RemoteUdp: return "remote";
        default: return "none";
    }
}
