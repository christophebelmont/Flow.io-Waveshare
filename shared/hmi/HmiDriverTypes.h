#pragma once
/** @brief Target-independent HMI driver interface. Local headers supply board-specific services. */
#include <stddef.h>
#include <stdint.h>
#include "Core/Services/IHmi.h"
#include "Modules/HMIModule/ConfigMenuModel.h"
#include "HmiEventTypes.h"

// Wire configuration snapshots always contain six visible rows on both targets.
static_assert(ConfigMenuModel::RowsPerPage == 6, "UDP v7 requires six ConfigMenu rows");

class IHmiDriver {
public:
    virtual ~IHmiDriver() = default;

    virtual const char* driverId() const = 0;
    virtual bool begin() = 0;
    virtual void tick(uint32_t nowMs) = 0;
    virtual bool pollEvent(HmiEvent& out) = 0;
    virtual bool publishHomeText(HmiHomeTextField field, const char* text) = 0;
    virtual bool publishHomeGaugePercent(HmiHomeGaugeField field, uint16_t percent) = 0;
    virtual bool publishHomeStateBits(uint32_t stateBits) = 0;
    virtual bool publishHomeAlarmBits(uint32_t alarmBits) = 0;
    virtual bool hasDisplayVersion() const { return false; }
    virtual const char* displayVersion() const { return ""; }
    virtual bool isLegacyV2() const { return false; }
    virtual bool publishV2Needles(const NextionV2NeedlePublish& publish) {
        (void)publish;
        return false;
    }
    virtual bool readRtc(HmiRtcDateTime& out, uint16_t timeoutMs) = 0;
    virtual bool writeRtc(const HmiRtcDateTime& value) = 0;
    virtual bool renderConfigMenu(const ConfigMenuView& view) = 0;
    virtual bool refreshConfigMenuValues(const ConfigMenuView& view) = 0;
};
