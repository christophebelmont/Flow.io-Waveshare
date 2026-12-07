#include "../../../../shared/hmi/NextionWireConstants.h"
/**
 * @file NextionDriver.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "../../../../shared/hmi/NextionFirmwareUpdateOverlay.h"
#include "../../../../shared/hmi/NextionHomeSkin.h"
#include "../../../../shared/hmi/NextionPagePolicy.h"
#include "../../../../shared/hmi/NextionUart.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace {

namespace NextionObject {
static constexpr const char* WaterTempText = "globals.vaWaterTemp";
static constexpr const char* AirTempText = "globals.vaAirTemp";
static constexpr const char* PhText = "globals.vaPhValue";
static constexpr const char* OrpText = "globals.vaOrpValue";
static constexpr const char* TimeText = "tTime";
static constexpr const char* DateText = "tDate";
static constexpr const char* ErrorMessageText = "globals.vaErrMsg";
static constexpr const char* DayText = "globals.vaDayText";
static constexpr const char* MonthText = "globals.vaMonthText";
static constexpr const char* AnimPressure = "globals.vaAnPrBar";
static constexpr const char* AnimTotal = "globals.vaAnM3";
static constexpr const char* AnimIndex = "globals.vaAnIdx";
static constexpr const char* AnimPhLevel = "globals.vaAnPHpc";
static constexpr const char* AnimTreatmentLevel = "globals.vaAnORpc";
static constexpr const char* AnimWeather = "globals.vaAnWX";
static constexpr const char* AnimFlow = "globals.vaAnFlow";
static constexpr const char* AnimRpm = "globals.vaAnRPM";
static constexpr const char* AnimPacSetpoint = "globals.vaAnPACsp";
static constexpr const char* PhGaugePercent = "vapHPercent";
static constexpr const char* OrpGaugePercent = "vaOrpPercent";
static constexpr const char* StateBits = "globals.vaStates";
static constexpr const char* AlarmBits = "globals.vaAlarms";
static constexpr const char* DisplayVersionExpr = "globals.vaVersion.txt";
} // namespace NextionObject

static bool versionMajorEquals_(const char* version, uint8_t expected)
{
    if (!version || version[0] < '0' || version[0] > '9') return false;
    uint16_t major = 0U;
    size_t pos = 0U;
    while (version[pos] >= '0' && version[pos] <= '9') {
        major = (uint16_t)(major * 10U + (uint16_t)(version[pos] - '0'));
        if (major > 99U) return false;
        ++pos;
    }
    return pos > 0U && version[pos] == '.' && major == expected;
}

static bool isVersionTextValid_(const char* version)
{
    if (!version) return false;
    uint8_t part = 0U;
    uint8_t digits = 0U;
    for (size_t i = 0U; version[i] != '\0'; ++i) {
        const char c = version[i];
        if (c >= '0' && c <= '9') {
            if (++digits > 2U) return false;
            continue;
        }
        if (c == '.' && digits > 0U && part < 2U) {
            ++part;
            digits = 0U;
            continue;
        }
        return false;
    }
    return part == 2U && digits > 0U;
}

static bool isAlarmRowKey_(const char* key)
{
    return key &&
           key[0] == 'a' &&
           key[1] == 'l' &&
           key[2] == 'a' &&
           key[3] == 'r' &&
           key[4] == 'm' &&
           key[5] == '_';
}

} // namespace

void NextionDriver::end()
{
    if (cfg_.serial) cfg_.serial->end();
    started_ = false;
    pageReady_ = false;
    currentPageKnown_ = false;
    firmwareUpdateScreenActive_ = false;
    homeNavigation_.reset();
}

void NextionDriver::tick(uint32_t)
{
}

bool NextionDriver::sendCmd_(const char* cmd)
{
    if (!started_ || !cfg_.serial || !cmd) return false;
    return NextionUart::send(*cfg_.serial, cmd);
}

bool NextionDriver::showConfigLoading(const char* title)
{
    if (sleeping_) return false;
    if (!started_ || !pageReady_) return false;

    bool ok = true;
    char path[96]{};
    if (title && title[0] != '\0') {
        snprintf(path, sizeof(path), "%s - Chargement...", title);
    } else {
        snprintf(path, sizeof(path), "Chargement...");
    }
    ok = sendText_("tPath", path) && ok;
    ok = sendCmd_("vis bHome,0") && ok;
    ok = updateConfigNavigation_(false, false, false) && ok;
    if (isConfigPage() && !isAlarmPage() && presentation_.nativePagination()) {
        ok = sendCmd_("nPage.val=1") && ok;
        ok = sendCmd_("nPages.val=1") && ok;
        ok = sendCmd_("click mDrawScroll,0") && ok;
        ok = sendCmd_("tsw bPrev,0") && ok;
        ok = sendCmd_("tsw bNext,0") && ok;
    } else {
        ok = sendCmd_("vis bPrev,0") && ok;
        ok = sendCmd_("vis bNext,0") && ok;
    }
    ok = sendCmd_("vaCtxRef.val=0") && ok;
    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        char leftObj[8]{};
        char rightObj[8]{};
        char rowButtonObj[8]{};
        char editTypeObj[16]{};
        snprintf(leftObj, sizeof(leftObj), "tL%u", (unsigned)i);
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        snprintf(rowButtonObj, sizeof(rowButtonObj), "bR%u", (unsigned)i);
        snprintf(editTypeObj, sizeof(editTypeObj), "vaEditType%u", (unsigned)i);
        ok = sendCmdFmt_("vis %s,0", leftObj) && ok;
        ok = sendCmdFmt_("vis %s,0", rightObj) && ok;
        ok = sendCmdFmt_("vis %s,0", rowButtonObj) && ok;
    }
    return ok;
}

bool NextionDriver::publishHomeStateBits(uint32_t stateBits)
{
    if (!started_) return false;
    if (sleeping_) return false;
    // Existing 32-bit home-state packet carries skin choice through UART
    // or RemoteDisplay UDP without changing the paired wire protocol.
    homeNavigation_.cacheStateBits(stateBits);
    if (!syncHomeSkin_()) return false;
    if (!sendNum_(NextionObject::StateBits, stateBits)) return false;
    homeStateBits_ = stateBits;
    homeStateKnown_ = true;
    if (currentPageKnown_ && isHomePageId_(currentPage_) &&
        homeNavigation_.needsSwitch()) {
        // Never redirect from Config, Alarms or during an OTA screen.
        return requestHomePage();
    }
    return true;
}

// HMI pages report logical IDs (Home=0, Config=10, Alarms=11) that are
// NOT their physical Nextion page numbers. Select stable symbolic names.

#include "../../../../shared/hmi/NextionDriverUart.inc"
