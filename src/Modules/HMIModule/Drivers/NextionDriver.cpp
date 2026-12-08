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

void NextionDriver::end()
{
    if (cfg_.serial) cfg_.serial->end();
    started_ = false;
    invalidatePageState_();
    firmwareUpdateScreenActive_ = false;
    homeNavigation_.reset();
}

void NextionDriver::tick(uint32_t)
{
}

bool NextionDriver::showConfigLoading(const char* title)
{
    if (sleeping_) return false;
    if (!started_ || !pageReady_) return false;

    noteConfigPageNavigation_();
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

// HMI pages report logical IDs (Home=0, Config=10, Alarms=11) that are
// NOT their physical Nextion page numbers. Select stable symbolic names.

#include "../../../../shared/hmi/NextionDriverUart.inc"

