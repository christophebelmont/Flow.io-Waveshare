#pragma once
// Boot-only selection of the single active Nextion transport on Waveshare.
// Do not use the peer's online state as a trigger for a hot transport switch.
#include <stdint.h>

enum class HmiBootTransport : uint8_t {
    Disabled = 0,
    LocalUart,
    RemoteUdp,
};

// The existing two NVS "enabled" switches are interpreted as a master
// display permission for backwards compatibility. Neither is used as a
// transport preference: a physically detected local Nextion always wins.
// If there is no local screen, UDP is selected and will wait for the
// authenticated RemoteDisplay Hello after the network comes up.
constexpr HmiBootTransport selectHmiBootTransport(bool outputAllowed,
                                                 bool localUartUsable,
                                                 bool localDisplayDetected)
{
    if (!outputAllowed) return HmiBootTransport::Disabled;
    return (localUartUsable && localDisplayDetected)
               ? HmiBootTransport::LocalUart
               : HmiBootTransport::RemoteUdp;
}
