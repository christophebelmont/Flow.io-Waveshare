#include "App/Bootstrap.h"

#include <Arduino.h>

#include "Core/Services/IHmi.h"
#include "Core/Services/ILogger.h"
#include "Core/ReleaseStorage.h"

#include "Profiles/Waveshare/WaveshareProfile.h"

namespace {

AppContext gContext{};
bool gStarted = false;
bool gPendingApplicationConfirmed = false;
bool gBootLogCaptureCompleteMarked = false;

bool bootLogCaptureWaitsForHaDiscovery()
{
    return gContext.services.has(ServiceId::Ha);
}

const FirmwareProfile& resolveProfile()
{
    return Profiles::Waveshare::profile();
}

}  // namespace

namespace Bootstrap {

void markBootLogCaptureCompleteIfReady()
{
    if (gBootLogCaptureCompleteMarked) return;
    if (!gContext.moduleManager.startupComplete()) return;
    if (bootLogCaptureWaitsForHaDiscovery()) return;

    markBootLogCaptureComplete();
    gBootLogCaptureCompleteMarked = true;
}

void run()
{
    if (gStarted) return;

    gContext.moduleManager.attachArduinoLoop("loopTask", getArduinoLoopTaskStackSize(), ARDUINO_RUNNING_CORE);
    const FirmwareProfile& profile = resolveProfile();
    gContext.profile = &profile;
    gContext.board = profile.board;
    gContext.domain = profile.domain;
    gContext.identity = &profile.identity;
    (void)gContext.services.add(ServiceId::I2cBus, &gContext.primaryI2cBusService);

    if (profile.setup) {
        profile.setup(gContext);
    }

    gContext.bootCompleted = true;
    if (const HmiService* hmi = gContext.services.get<HmiService>(ServiceId::Hmi)) {
        if (hmi->setBootComplete) hmi->setBootComplete(hmi->ctx);
    }
    gStarted = true;
    markBootLogCaptureCompleteIfReady();
}

void loop()
{
    if (!gStarted) {
        run();
    }

    auto& loopHealth = gContext.moduleManager.arduinoLoopHealth();
    loopHealth.beginCycle();
    gContext.moduleManager.reapFinishedTasks();
    (void)gContext.moduleManager.tickStartup(gContext.registry, gContext.services);
    if (!gPendingApplicationConfirmed && gContext.moduleManager.startupComplete()) {
        gPendingApplicationConfirmed = ReleaseStorage::confirmPendingApplication();
    }
    markBootLogCaptureCompleteIfReady();

    if (gContext.profile && gContext.profile->loop) {
        gContext.profile->loop(gContext);
    } else {
        loopHealth.endCycle();
    }
}

AppContext& context()
{
    return gContext;
}

const FirmwareProfile& activeProfile()
{
    return resolveProfile();
}

}  // namespace Bootstrap
