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
<<<<<<< HEAD
=======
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
>>>>>>> stephdust/dev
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

<<<<<<< HEAD
bool NextionDriver::restoreFirmwareUpdateScreen()
{
    if (!firmwareUpdateScreenActive_) return true;
    // Restore the logical Home/Config/Alarms destination by HMI page name:
    // reported logical codes are not Nextion physical page numbers.
    const bool ok = restoreSavedPage_(firmwareUpdateRestorePage_);
    firmwareUpdateScreenActive_ = false;
    currentPageKnown_ = false;
    pageReady_ = false;
    return ok;
}

bool NextionDriver::wakeFromSleep()
{
    if (!started_) return false;
    if (!sendCmd_("sleep=0")) return false;
    sleeping_ = false;
    return true;
}

bool NextionDriver::readRtc(HmiRtcDateTime& out, uint16_t timeoutMs)
{
    out = HmiRtcDateTime{};
    if (!started_) return false;

    uint32_t v = 0U;
    if (!readNumber_("rtc0", v, timeoutMs)) return false;
    out.year = (uint16_t)v;
    if (!readNumber_("rtc1", v, timeoutMs)) return false;
    out.month = (uint8_t)v;
    if (!readNumber_("rtc2", v, timeoutMs)) return false;
    out.day = (uint8_t)v;
    if (!readNumber_("rtc3", v, timeoutMs)) return false;
    out.hour = (uint8_t)v;
    if (!readNumber_("rtc4", v, timeoutMs)) return false;
    out.minute = (uint8_t)v;
    if (!readNumber_("rtc5", v, timeoutMs)) return false;
    out.second = (uint8_t)v;
    return true;
}

bool NextionDriver::writeRtc(const HmiRtcDateTime& value)
{
    if (!started_) return false;
    if (sleeping_) return false;

    bool ok = true;
    ok = sendCmdFmt_("rtc0=%u", (unsigned)value.year) && ok;
    ok = sendCmdFmt_("rtc1=%u", (unsigned)value.month) && ok;
    ok = sendCmdFmt_("rtc2=%u", (unsigned)value.day) && ok;
    ok = sendCmdFmt_("rtc3=%u", (unsigned)value.hour) && ok;
    ok = sendCmdFmt_("rtc4=%u", (unsigned)value.minute) && ok;
    ok = sendCmdFmt_("rtc5=%u", (unsigned)value.second) && ok;
    return ok;
}

bool NextionDriver::renderConfigMenu(const ConfigMenuView& view)
{
    if (!started_) return false;
    if (sleeping_) return false;
    if (!pageReady_) return false;
    const uint32_t now = millis();
    if (cfg_.minRenderGapMs > 0 && (uint32_t)(now - lastRenderMs_) < cfg_.minRenderGapMs) {
        return false;
    }

    // The full-row 7.0 menu is a 3.5-inch HMI layout feature, not a
    // generic version feature. The 5/7-inch shared HMI is also 7.0.0
    // but deliberately keeps its legacy 800x480 menu components/events.
    // Shared 800x480 5/7-inch HMI: two-column rows, not 3.5-inch hotspots.
    const bool wideConfigRows = versionDetected_ &&
                                strcmp(displayVersion_, "7.0.0") == 0 &&
                                identityDetected_ &&
                                (strncmp(displayIdentity_.compatibility, "NX8048P050", 10U) == 0 ||
                                 strncmp(displayIdentity_.compatibility, "NX8048P070", 10U) == 0);
    const bool fullRowMenu = versionDetected_ &&
                             strcmp(displayVersion_, "7.0.0") == 0 &&
                             identityDetected_ &&
                             strncmp(displayIdentity_.compatibility, "NX4832K035", 10U) == 0;
    (void)sendCmd_("vis tLoading,0");
    if (wideConfigRows)
        (void)sendCmd_("vis tBckGround,0");
    (void)sendText_("tPath", view.breadcrumb);
    if (fullRowMenu)
        (void)sendCmdFmt_("vaCfgEdit.val=%u",
                          view.mode == ConfigMenuMode::Edit ? 1U : 0U);
    (void)sendCmd_("vis bHome,1");
    (void)sendCmdFmt_("tsw bHome,%u", view.canHome ? 1U : 0U);
    updateConfigPagination_(view);
    (void)sendCmdFmt_("vaCtxRef.val=%lu", (unsigned long)view.contextRef);

    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        char leftObj[8]{};
        char rightObj[8]{};
        char rowButtonObj[8]{};
        char editTypeObj[16]{};
        snprintf(leftObj, sizeof(leftObj), "tL%u", (unsigned)i);
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        snprintf(rowButtonObj, sizeof(rowButtonObj), "bR%u", (unsigned)i);
        snprintf(editTypeObj, sizeof(editTypeObj), "vaEditType%u", (unsigned)i);

        const ConfigMenuRowView& row = view.rows[i];
        const bool alarmRow = isAlarmRowKey_(row.key);
        const bool alarmCritical = alarmRow && row.visible && strcmp(row.value, "f") == 0;
        const bool alarmLatchOk = alarmRow && row.visible && strcmp(row.value, "o") == 0;
        const bool showSwitch = !alarmRow &&
                                row.visible &&
                                row.valueVisible &&
                                row.widget == ConfigMenuWidget::Switch;
        bool showValue = row.visible && (row.valueVisible || (wideConfigRows && !isAlarmPage()));
        bool showRowButton = row.visible &&
                             view.mode == ConfigMenuMode::Browse &&
                             row.valueVisible && (row.canEdit || row.canEnter);
        bool leftTouchable = row.visible && view.mode == ConfigMenuMode::Browse;
        if (fullRowMenu) {
            // bR is a single transparent hotspot covering the whole 7.0.0 row.
            // In Edit mode it delegates to tV's existing keyboard/switch handler.
            showRowButton = row.visible &&
                ((view.mode == ConfigMenuMode::Browse && (row.canEnter || row.canEdit)) ||
                 (view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable));
            leftTouchable = false; // prevent duplicate events under the hotspot
        }
        if (alarmRow) {
            showValue = alarmCritical || alarmLatchOk;
            showRowButton = fullRowMenu ? (alarmLatchOk && row.editable) : alarmLatchOk;
            leftTouchable = fullRowMenu ? false : showRowButton;
        }
        uint8_t editType = row.editType;
        if (editType > 3U) editType = 0U;
        if (!row.visible || !row.valueVisible || !row.editable) editType = 0U;

        (void)sendCmdFmt_("vis %s,%u", leftObj, row.visible ? 1U : 0U);
        (void)sendCmdFmt_("tsw %s,%u", leftObj, leftTouchable ? 1U : 0U);
        (void)sendCmdFmt_("vis %s,%u", rightObj, showValue ? 1U : 0U);
        (void)sendCmdFmt_("vis %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
        (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            if (showValue) {
                (void)sendCmdFmt_("%s.bco=%lu", rightObj, (unsigned long)(alarmCritical ? 53925U : 64520U));
            }
            if (alarmLatchOk) {
                // 7.0.0: bR is a transparent hotspot; it has no background property.
            }
        }
        (void)sendCmdFmt_("%s.val=%u", editTypeObj, (unsigned)editType);
        if (!showValue) {
            (void)sendCmdFmt_("tsw %s,0", rightObj);
            (void)sendCmdFmt_("%s.val=0", rightObj);
        }
        if (!row.visible) {
            continue;
        }

        char paddedLabel[64]{};
        snprintf(paddedLabel, sizeof(paddedLabel), " %s", row.label);
        (void)sendText_(leftObj, paddedLabel);
        if (!row.valueVisible) {
            // Browsing folders still fill a complete row, without a value.
            if (wideConfigRows && !isAlarmPage()) {
                (void)sendCmdFmt_("tsw %s,0", rightObj);
                (void)sendCmdFmt_("%s.val=0", rightObj);
                (void)sendText_(rightObj, "");
            }
            continue;
        }

        if (showSwitch) {
            const bool on = (strcmp(row.value, "ON") == 0);
            (void)sendCmdFmt_("tsw %s,1", rightObj);
            (void)sendCmdFmt_("%s.val=%u", rightObj, on ? 1U : 0U);
            (void)sendText_(rightObj, on ? "ON" : "OFF");
            continue;
        }

        char displayVal[64]{};
        snprintf(displayVal, sizeof(displayVal), "%s%s", row.value, row.dirty ? " *" : "");
        (void)sendCmdFmt_("tsw %s,%u", rightObj, row.editable ? 1U : 0U);
        (void)sendCmdFmt_("%s.val=0", rightObj);
        (void)sendText_(rightObj, displayVal);
    }

    lastRenderMs_ = now;
    configRebuildRequired_ = false;
    return true;
}

bool NextionDriver::refreshConfigMenuValues(const ConfigMenuView& view)
{
    if (!started_ || !pageReady_) return false;
    if (sleeping_) return false;
    if (configRebuildRequired_) return renderConfigMenu(view);
    // The full-row 7.0 menu is a 3.5-inch HMI layout feature, not a
    // generic version feature. The 5/7-inch shared HMI is also 7.0.0
    // but deliberately keeps its legacy 800x480 menu components/events.
    // Shared 800x480 5/7-inch HMI: two-column rows, not 3.5-inch hotspots.
    const bool wideConfigRows = versionDetected_ &&
                                strcmp(displayVersion_, "7.0.0") == 0 &&
                                identityDetected_ &&
                                (strncmp(displayIdentity_.compatibility, "NX8048P050", 10U) == 0 ||
                                 strncmp(displayIdentity_.compatibility, "NX8048P070", 10U) == 0);
    const bool fullRowMenu = versionDetected_ &&
                             strcmp(displayVersion_, "7.0.0") == 0 &&
                             identityDetected_ &&
                             strncmp(displayIdentity_.compatibility, "NX4832K035", 10U) == 0;
    if (fullRowMenu)
        (void)sendCmdFmt_("vaCfgEdit.val=%u",
                          view.mode == ConfigMenuMode::Edit ? 1U : 0U);
    updateConfigPagination_(view);
    (void)sendCmdFmt_("vaCtxRef.val=%lu", (unsigned long)view.contextRef);

    for (uint8_t i = 0; i < ConfigMenuModel::RowsPerPage; ++i) {
        const ConfigMenuRowView& row = view.rows[i];
        const bool alarmRow = isAlarmRowKey_(row.key);
        const bool alarmCritical = alarmRow && row.visible && strcmp(row.value, "f") == 0;
        const bool alarmLatchOk = alarmRow && row.visible && strcmp(row.value, "o") == 0;
        bool showValue = row.visible && (row.valueVisible || (wideConfigRows && !isAlarmPage()));
        bool showRowButton = row.visible &&
                             view.mode == ConfigMenuMode::Browse &&
                             row.valueVisible && (row.canEdit || row.canEnter);
        if (fullRowMenu) {
            showRowButton = row.visible &&
                ((view.mode == ConfigMenuMode::Browse && (row.canEnter || row.canEdit)) ||
                 (view.mode == ConfigMenuMode::Edit && row.valueVisible && row.editable));
        }
        if (alarmRow) {
            showValue = alarmCritical || alarmLatchOk;
            showRowButton = fullRowMenu ? (alarmLatchOk && row.editable) : alarmLatchOk;
        }

        char leftObj[8]{};
        char rowButtonObj[8]{};
        snprintf(leftObj, sizeof(leftObj), "tL%u", (unsigned)i);
        snprintf(rowButtonObj, sizeof(rowButtonObj), "bR%u", (unsigned)i);
        if (fullRowMenu) {
            // In-place value refreshes must restore full-row touch as well.
            (void)sendCmdFmt_("vis %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            (void)sendCmdFmt_("tsw %s,0", leftObj);
        }

        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            (void)sendCmdFmt_("vis %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            if (alarmLatchOk) {
                // 7.0.0: no background property on the transparent hotspot.
            }
        }

        char editTypeObj[16]{};
        snprintf(editTypeObj, sizeof(editTypeObj), "vaEditType%u", (unsigned)i);
        uint8_t editType = row.editType;
        if (editType > 3U) editType = 0U;
        if (!row.visible || !row.valueVisible || !row.editable) editType = 0U;
        (void)sendCmdFmt_("%s.val=%u", editTypeObj, (unsigned)editType);
        if (!row.visible || !showValue) {
            char rightObjHidden[8]{};
            snprintf(rightObjHidden, sizeof(rightObjHidden), "tV%u", (unsigned)i);
            (void)sendCmdFmt_("vis %s,0", rightObjHidden);
            (void)sendCmdFmt_("tsw %s,0", rightObjHidden);
            continue;
        }
        if (!row.valueVisible) {
            char emptyRight[8]{};
            snprintf(emptyRight, sizeof(emptyRight), "tV%u", (unsigned)i);
            (void)sendCmdFmt_("vis %s,1", emptyRight);
            (void)sendCmdFmt_("tsw %s,0", emptyRight);
            (void)sendCmdFmt_("%s.val=0", emptyRight);
            (void)sendText_(emptyRight, "");
            continue;
        }

        char rightObj[8]{};
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        (void)sendCmdFmt_("vis %s,1", rightObj);
        if (alarmRow && showValue) {
            (void)sendCmdFmt_("%s.bco=%lu", rightObj, (unsigned long)(alarmCritical ? 53925U : 64520U));
        }

        if (row.widget == ConfigMenuWidget::Switch) {
            const bool on = (strcmp(row.value, "ON") == 0);
            (void)sendCmdFmt_("tsw %s,1", rightObj);
            (void)sendCmdFmt_("%s.val=%u", rightObj, on ? 1U : 0U);
            (void)sendText_(rightObj, on ? "ON" : "OFF");
            continue;
        }

        char displayVal[64]{};
        snprintf(displayVal, sizeof(displayVal), "%s%s", row.value, row.dirty ? " *" : "");
        (void)sendCmdFmt_("tsw %s,%u", rightObj, row.editable ? 1U : 0U);
        (void)sendCmdFmt_("%s.val=0", rightObj);
        (void)sendText_(rightObj, displayVal);
    }

    return true;
}

void NextionDriver::updateConfigPagination_(const ConfigMenuView& view)
{
    const bool canPrev = view.pageCount > 1U && view.pageIndex > 0U;
    const bool canNext = view.pageCount > 1U && (uint16_t)view.pageIndex + 1U < view.pageCount;
    (void)sendCmdFmt_("nPage.val=%u", (unsigned)(view.pageIndex + 1U));
    (void)sendCmdFmt_("nPages.val=%u", (unsigned)view.pageCount);
    // The HMI owns button visibility; only valid navigation is touchable.
    (void)sendCmdFmt_("tsw bPrev,%u", canPrev ? 1U : 0U);
    (void)sendCmdFmt_("tsw bNext,%u", canNext ? 1U : 0U);
    // Redraw after pagination and button updates: the HMI owns scrollbar visibility.
    if (!isAlarmPage()) (void)sendCmd_("click mDrawScroll,0");
}

bool NextionDriver::parseCustomFrame_(const uint8_t* frame, uint8_t len, HmiEvent& out)
{
    if (!frame || len == 0) return false;

    const uint8_t opcode = frame[0];
    const uint8_t* payload = frame + 1;
    const uint8_t payloadLen = (len > 0U) ? (uint8_t)(len - 1U) : 0U;

    switch (opcode) {
        case NEXTION_CMD_PAGE: {
            if (payloadLen < 1U) return false;
            uint32_t contextRef = 0U;
            if (payloadLen >= 5U) {
                contextRef = (uint32_t)payload[1] |
                             ((uint32_t)payload[2] << 8) |
                             ((uint32_t)payload[3] << 16) |
                             ((uint32_t)payload[4] << 24);
            }
            const bool restoreContext = contextRef != 0U && isMenuPageId_(payload[0]);
            const bool emitted = handlePageId_(payload[0], true, out);
            // Context can resume the current menu without a page change.
            // Otherwise preserve the Home, Page or ConfigExit navigation event.
            if (restoreContext) {
                out.type = HmiEventType::ConfigEnter;
                out.pageId = payload[0];
            }
            if (out.type == HmiEventType::ConfigEnter) {
                out.contextRef = contextRef;
            }
            return emitted || restoreContext;
        }

        case NEXTION_CMD_NAV:
            if (payloadLen < 1U) return false;
            if (payload[0] >= NAV_BACK && payload[0] <= NAV_PREV) configRebuildRequired_ = true;
            switch (payload[0]) {
                case NAV_HOME:
                    out.type = HmiEventType::Home;
                    return true;
                case NAV_BACK:
                    out.type = HmiEventType::Back;
                    return true;
                case NAV_VALIDATE:
                    out.type = HmiEventType::Validate;
                    return true;
                case NAV_NEXT:
                    out.type = HmiEventType::NextPage;
                    return true;
                case NAV_PREV:
                    out.type = HmiEventType::PrevPage;
                    return true;
                case NAV_CONFIG_EXIT:
                    pageReady_ = false;
                    out.type = HmiEventType::ConfigExit;
                    return true;
                default:
                    return false;
            }

        case NEXTION_CMD_ROW_ACTIVATE:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowActivate;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_TOGGLE:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowToggle;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_CYCLE:
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowCycle;
            out.row = payload[0];
            out.direction = (payload[1] == 0U || payload[1] == 0xFFU) ? -1 : 1;
            return true;

        case NEXTION_CMD_ROW_EDIT:
            if (payloadLen < 1U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            configRebuildRequired_ = true;
            out.type = HmiEventType::RowEdit;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_SET_TEXT: {
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            configRebuildRequired_ = true;
            out.type = HmiEventType::RowSetText;
            out.row = payload[0];
            const uint8_t textLen = (uint8_t)(payloadLen - 1U);
            const uint8_t copyLen = (textLen < sizeof(out.text) - 1U) ? textLen : (uint8_t)(sizeof(out.text) - 1U);
            memcpy(out.text, payload + 1, copyLen);
            out.text[copyLen] = '\0';
            return true;
        }

        case NEXTION_CMD_ROW_SET_SLIDER:
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            out.type = HmiEventType::RowSetSlider;
            out.row = payload[0];
            if (payloadLen >= 5U) {
                float value = 0.0f;
                memcpy(&value, payload + 1, sizeof(value));
                out.sliderValue = value;
            } else {
                out.sliderValue = (float)payload[1];
            }
            return true;

        case NEXTION_CMD_HOME_ACTION:
            if (payloadLen < 1U) return false;
            out.type = HmiEventType::Command;
            out.value = (payloadLen >= 2U) ? payload[1] : 1U;
            switch (payload[0]) {
                case HOME_ACTION_FILTRATION:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomeFiltrationSet : HmiCommandId::HomeFiltrationToggle;
                    return true;
                case HOME_ACTION_OPERATING_MODE:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomeOperatingModeSet : HmiCommandId::HomeOperatingModeCycle;
                    return true;
                case HOME_ACTION_SYNC:
                    out.command = HmiCommandId::HomeSyncRequest;
                    return true;
                case HOME_ACTION_CONFIG_OPEN:
                    out.command = HmiCommandId::HomeConfigOpen;
                    return true;
                case HOME_ACTION_PH_PUMP:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomePhPumpSet : HmiCommandId::HomePhPumpToggle;
                    return true;
                case HOME_ACTION_ORP_PUMP:
                    out.command = (payloadLen >= 2U) ? HmiCommandId::HomeOrpPumpSet : HmiCommandId::HomeOrpPumpToggle;
                    return true;
                case HOME_ACTION_PH_PUMP_TOGGLE:
                    out.command = HmiCommandId::HomePhPumpToggle;
                    return true;
                case HOME_ACTION_ORP_PUMP_TOGGLE:
                    out.command = HmiCommandId::HomeOrpPumpToggle;
                    return true;
                case HOME_ACTION_FILTRATION_TOGGLE:
                    out.command = HmiCommandId::HomeFiltrationToggle;
                    return true;
                case HOME_ACTION_OPERATING_MODE_CYCLE:
                    out.command = HmiCommandId::HomeOperatingModeCycle;
                    return true;
                case HOME_ACTION_WINTER_MODE_SELECT:
                    out.command = HmiCommandId::HomeWinterModeSelect;
                    return true;
                case HOME_ACTION_LIGHTS_TOGGLE:
                    out.command = HmiCommandId::HomeLightsToggle;
                    return true;
                case HOME_ACTION_ROBOT_TOGGLE:
                    out.command = HmiCommandId::HomeRobotToggle;
                    return true;
                case HOME_ACTION_DISPLAY_WIFI_FACTORY_RESET:
                    out.command = HmiCommandId::DisplayWifiFactoryReset;
                    return true;
                default:
                    return false;
            }

        default:
            return false;
    }
}

bool NextionDriver::handlePageId_(uint8_t pageId, bool emitEvents, HmiEvent& out)
{
    const bool wasKnown = currentPageKnown_;
    const uint8_t prevPage = currentPage_;
    const bool wasConfigPage = pageReady_;

    currentPageKnown_ = true;
    currentPage_ = pageId;
    pageReady_ = isMenuPageId_(pageId);

    if (!emitEvents) return false;
    const bool pageChanged = (!wasKnown || prevPage != pageId);
    if (pageReady_ && !wasConfigPage) {
        out.type = HmiEventType::ConfigEnter;
        out.pageId = pageId;
        return true;
    }
    if (!pageReady_ && wasConfigPage) {
        out.type = HmiEventType::ConfigExit;
        out.pageId = pageId;
        return true;
    }
    if (isHomePageId_(pageId) && pageChanged) {
        out.type = HmiEventType::Home;
        out.pageId = pageId;
        return true;
    }
    if (pageChanged) {
        out.type = HmiEventType::Page;
        out.pageId = pageId;
        return true;
    }
    return false;
}

bool NextionDriver::isHomePageId_(uint8_t pageId) const
{
    return pageId == cfg_.homePageId || pageId == cfg_.homePageAliasId;
}

bool NextionDriver::isConfigPageId_(uint8_t pageId) const
{
    return pageId == cfg_.configPageId || pageId == cfg_.configPageAliasId;
}

bool NextionDriver::isAlarmPageId_(uint8_t pageId) const
{
    return pageId == cfg_.alarmPageId || pageId == cfg_.alarmPageAliasId;
}

bool NextionDriver::isMenuPageId_(uint8_t pageId) const
{
    return isConfigPageId_(pageId) || isAlarmPageId_(pageId);
}

void NextionDriver::emitDebug_(const char* kind, const uint8_t* data, uint8_t len) const
{
    if (debugCallback_) debugCallback_(debugCtx_, kind, data, len);
}

bool NextionDriver::pollEvent(HmiEvent& out)
{
    out = HmiEvent{};
    if (!started_ || !cfg_.serial) return false;

    while (cfg_.serial->available() > 0) {
        const int rb = cfg_.serial->read();
        if (rb < 0) break;
        const uint8_t b = (uint8_t)rb;

        if (pageResponseActive_) {
            pageResponseBuf_[pageResponseLen_++] = b;
            if (pageResponseLen_ >= PageResponseBufSize) {
                const bool valid = pageResponseBuf_[1] == NEXTION_FF &&
                                   pageResponseBuf_[2] == NEXTION_FF &&
                                   pageResponseBuf_[3] == NEXTION_FF;
                const uint8_t pageId = pageResponseBuf_[0];
                pageResponseActive_ = false;
                pageResponseLen_ = 0U;
                if (valid && handlePageId_(pageId, true, out)) {
                    return true;
                }
                if (!valid) emitDebug_("page-drop", pageResponseBuf_, PageResponseBufSize);
            }
            continue;
        }

        if (touchResponseActive_) {
            touchResponseBuf_[touchResponseLen_++] = b;
            if (touchResponseLen_ >= TouchResponseBufSize) {
                const bool valid = touchResponseBuf_[3] == NEXTION_FF &&
                                   touchResponseBuf_[4] == NEXTION_FF &&
                                   touchResponseBuf_[5] == NEXTION_FF;
                touchResponseActive_ = false;
                touchResponseLen_ = 0U;
                if (valid) {
                    emitDebug_("touch", touchResponseBuf_, TouchResponseBufSize);
                } else {
                    emitDebug_("touch-drop", touchResponseBuf_, TouchResponseBufSize);
                }
            }
            continue;
        }

        if (customFrameActive_) {
            if (customExpectedLen_ == 0U) {
                if (b == 0U || b > CustomRxBufSize) {
                    emitDebug_("custom-len-drop", &b, 1U);
                    customFrameActive_ = false;
                    customExpectedLen_ = 0U;
                    customLen_ = 0U;
                    continue;
                }
                customExpectedLen_ = b;
                customLen_ = 0U;
                continue;
            }

            customBuf_[customLen_++] = b;
            if (customLen_ >= customExpectedLen_) {
                const uint8_t frameLen = customExpectedLen_;
                const bool parsed = parseCustomFrame_(customBuf_, customExpectedLen_, out);
                customFrameActive_ = false;
                customExpectedLen_ = 0U;
                customLen_ = 0U;
                if (parsed) return true;
                emitDebug_("custom-drop", customBuf_, frameLen);
            }
            continue;
        }

        if (b == NEXTION_CUSTOM_START) {
            customFrameActive_ = true;
            customExpectedLen_ = 0U;
            customLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_PAGE) {
            pageResponseActive_ = true;
            pageResponseLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_TOUCH) {
            touchResponseActive_ = true;
            touchResponseLen_ = 0U;
            continue;
        }

        if (b == NEXTION_RSP_SLEEP) {
            sleeping_ = true;
            out.type = HmiEventType::DisplaySleep;
            return true;
        }

        if (b == NEXTION_RSP_WAKE) {
            sleeping_ = false;
            out.type = HmiEventType::DisplayWake;
            return true;
        }
    }

    return false;
}
=======
>>>>>>> stephdust/dev
