#include "Profiles/Waveshare/WaveshareProfile.h"

#include "Board/BoardCatalog.h"
#include "Board/BoardSerialMap.h"
#include "Board/BoardSpec.h"

namespace Profiles {
namespace Waveshare {


namespace {

int oneWirePinForSignal(const BoardSpec& board, BoardSignal signal, int fallbackPin)
{
    const OneWireBusSpec* spec = boardFindOneWire(board, signal);
    const int pin = spec ? spec->pin : fallbackPin;
    if (Board::SerialMap::isNativeUsbCdcConsole() &&
        Board::SerialMap::isNativeUsbPin(static_cast<int8_t>(pin))) {
        return -1;
    }
    return pin;
}

}  // namespace

ModuleInstances::ModuleInstances(const BoardSpec& board)
    : ethernetModule(board),
      wifiModule(board),
      webInterfaceModule(board),
      firmwareUpdateModule(board),
      tftModuleS3(board),
      systemModule(board),
      hmiModule(board),
      hmiBuzzerModule(board),
      ioModule(board),
      oneWireWater(oneWirePinForSignal(board, BoardSignal::TempProbe1, 3)),
      oneWireAir(oneWirePinForSignal(board, BoardSignal::TempProbe2, 2))
{
}

ModuleInstances& moduleInstances()
{
    static ModuleInstances instances{BoardCatalog::activeBoard()};
    return instances;
}

}  // namespace Waveshare
}  // namespace Profiles
