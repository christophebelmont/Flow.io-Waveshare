#include "../../../../../shared/hmi/NextionWireConstants.h"
/**
 * @file NextionDriver.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "../../../../../shared/hmi/NextionFirmwareUpdateOverlay.h"
#include "../../../../../shared/hmi/NextionHomeSkin.h"
#include "../../../../../shared/hmi/NextionPagePolicy.h"
#include "../../../../../shared/hmi/NextionUart.h"
#include "../../../../../shared/hmi/NextionTftUpload.h"
#include "../../../../../shared/hmi/NextionBaudDiscovery.h"
#include "Modules/HMIModule/Drivers/NextionDisplayIdentity.h"

#include <stdarg.h>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void NextionDriver::tick(uint32_t nowMs)
{
    if (bootHomePending_ && !sleeping_ && !firmwareUpdateScreenActive_ &&
        (uint32_t)(nowMs - bootHomeStartedMs_) >= 5000U) {
        (void)requestHomePage();
    }
}

bool NextionDriver::setNumericValue(const char* objectName, uint32_t value)
{
    if (!started_ || sleeping_) return false;
    return sendNum_(objectName, value);
}

bool NextionDriver::uploadFirmware(size_t imageSize, HmiFirmwareReadCallback read, void* readCtx)
{
    // Keep the previously validated baud rate and 4096-byte ACK protocol.
    static constexpr size_t UploadPacketSize = NextionTftUpload::PacketSize;
    uploadFailure_ = "tft_uart_not_ready";
    lastUploadCommandBaud_ = 0U;

    if (!started_ || !cfg_.serial || sleeping_ || !read || imageSize == 0U || imageSize > UINT32_MAX) {
        return false;
    }

    uint8_t* packet = new (std::nothrow) uint8_t[UploadPacketSize];
    if (!packet) {
        uploadFailure_ = "tft_uart_packet_alloc_failed";
        return false;
    }

    while (cfg_.serial->available() > 0) (void)cfg_.serial->read();
    resetReceiveState_();

    size_t firstChunkSize = imageSize < UploadPacketSize ? imageSize : UploadPacketSize;
    if (!read(readCtx, packet, firstChunkSize, 10000U)) {
        uploadFailure_ = "tft_uart_first_packet_read_failed";
        delete[] packet;
        return false;
    }

    // After an interrupted TFT upload a Nextion can boot with its factory
    // 9600-baud command UART even though the previous HMI used cfg_.baud.
    // Retry only the initial whmi-wri handshake: never change the established
    // 460800-baud TFT transfer, and never write any TFT byte without 0x05.
    // The first attempt deliberately preserves the previously working path.
    const uint32_t detectedBaud = NextionBaudDiscovery::discover(*cfg_.serial, cfg_.baud,
        [this](uint32_t rate) { cfg_.serial->updateBaudRate(rate); },
        [this](const char* command) { return sendCmd_(command); });
    cfg_.serial->updateBaudRate(cfg_.baud);
    NextionTftUpload::Session session;
    if (!session.begin(*cfg_.serial, imageSize, detectedBaud ? detectedBaud : cfg_.baud,
        [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); },
        [this](const char* command) { return sendCmd_(command); }, lastUploadCommandBaud_)) {
        uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
        cfg_.serial->updateBaudRate(cfg_.baud);
        delete[] packet;
        invalidateDisplayIdentity_();
        homeNavigation_.reset(true);
        invalidatePageState_();
        return false;
    }

    size_t offset = 0U;
    bool ok = true;
    while (offset < imageSize) {
        const size_t chunkSize = (imageSize - offset < UploadPacketSize)
                                     ? imageSize - offset : UploadPacketSize;
        if (offset > 0U && !read(readCtx, packet, chunkSize, 10000U)) {
            uploadFailure_ = "tft_uart_packet_read_failed";
            ok = false;
            break;
        }
        if (!session.write(*cfg_.serial, packet, chunkSize)) {
            uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
            ok = false;
            break;
        }
        offset += chunkSize;
        // ACK before requesting another network packet.
        if (offset < imageSize && !session.acknowledgeIntermediate(*cfg_.serial)) {
            uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
            ok = false;
            break;
        }
    }
    delete[] packet;
    if (ok) {
        ok = session.complete(*cfg_.serial, cfg_.baud,
            [this](uint32_t baud) { cfg_.serial->updateBaudRate(baud); });
        if (!ok) uploadFailure_ = NextionTftUpload::diagnostic(session.failure());
    } else {
        cfg_.serial->updateBaudRate(cfg_.baud);
    }
    invalidateDisplayIdentity_();
    homeNavigation_.reset(true);
    invalidatePageState_();
    if (ok) uploadFailure_ = nullptr;
    return ok;
}



void NextionDriver::cacheHomeSkin(uint32_t stateBits)
{
    homeNavigation_.cacheStateBits(stateBits);
}

bool NextionDriver::syncCachedHomeSkin()
{
    return started_ && !sleeping_ && !firmwareUpdateScreenActive_ && syncHomeSkin_();
}

bool NextionDriver::restartDisplay()
{
    if (!started_ || !cfg_.serial || firmwareUpdateScreenActive_) return false;
    if (!sendCmd_("rest")) return false;
    cfg_.serial->flush();  // Ensure the command and three FF terminators left UART.
    // The Nextion reboots into its configured startup page and will
    // announce that page again. Clear only volatile render/page state:
    // 'rest' doesn't change the installed TFT or physical model.
    invalidatePageState_();
    homeStateKnown_ = false;
    resetReceiveState_();
    sleeping_ = false;
    return true;
}

// HMI pages report logical IDs (Home=0, Config=10, Alarms=11) that are
// NOT their physical Nextion page numbers. Select stable symbolic names.

#define FLOWIO_NEXTION_REMOTE_DRIVER
#include "../../../../../shared/hmi/NextionDriverUart.inc"
#undef FLOWIO_NEXTION_REMOTE_DRIVER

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

bool NextionDriver::setConfigVisibility_(uint8_t bit, const char* objectName, bool visible)
{
    if (bit >= 23U || !objectName || objectName[0] == '\0') return false;
    const uint32_t bitMask = 1UL << bit;
    const bool wasKnown = (configVisibilityKnownMask_ & bitMask) != 0U;
    const bool wasVisible = (configVisibilityMask_ & bitMask) != 0U;
    if (wasKnown && wasVisible == visible) return true;

    if (!sendCmdFmt_("vis %s,%u", objectName, visible ? 1U : 0U)) return false;
    if (visible) configVisibilityMask_ |= bitMask;
    else configVisibilityMask_ &= ~bitMask;
    configVisibilityKnownMask_ |= bitMask;
    return true;
}

void NextionDriver::noteConfigPageNavigation_()
{
    // Navigation scripts can change visibility locally. Reapply every field
    // on the next render instead of trusting the previous screen's state.
    configVisibilityMask_ = 0U;
    configVisibilityKnownMask_ = 0U;
}

void NextionDriver::updateConfigPagination_(const ConfigMenuView& view)
{
    (void)sendCmdFmt_("nPage.val=%u", (unsigned)(view.pageIndex + 1U));
    (void)sendCmdFmt_("nPages.val=%u", (unsigned)view.pageCount);
    // The HMI owns button visibility; only valid navigation is touchable.
    const bool canPrev = view.pageIndex > 0U;
    const bool canNext = view.pageIndex + 1U < view.pageCount;
    (void)sendCmdFmt_("tsw bPrev,%u", canPrev ? 1U : 0U);
    (void)sendCmdFmt_("tsw bNext,%u", canNext ? 1U : 0U);
    // Redraw after pagination and button updates: the HMI owns scrollbar visibility.
    if (!isAlarmPage()) (void)sendCmd_("click mDrawScroll,0");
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

    const bool threeDMenu = isFullRowMenuLayout_();
    const bool fullRowMenu = threeDMenu;
    if (threeDMenu) (void)sendCmd_("vis tLoading,0");
    (void)sendText_("tPath", view.breadcrumb);
    if (fullRowMenu)
        (void)sendCmdFmt_("vaCfgEdit.val=%u",
                          view.mode == ConfigMenuMode::Edit ? 1U : 0U);
    // Keep the 3D Home icon visible even when its action is unavailable.
    (void)setConfigVisibility_(0U, "bHome", threeDMenu || view.canHome);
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
        bool showValue = row.visible && row.valueVisible;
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

        const uint8_t visibilityBit = (uint8_t)(5U + (i * 3U));
        (void)setConfigVisibility_(visibilityBit, leftObj, row.visible);
        (void)sendCmdFmt_("tsw %s,%u", leftObj, leftTouchable ? 1U : 0U);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObj, showValue);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
        (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            if (showValue) {
                (void)sendCmdFmt_("%s.bco=%lu", rightObj, (unsigned long)(alarmCritical ? 53925U : 64520U));
            }
            if (alarmLatchOk) {
                // Only legacy 6.0.0 uses a painted row arrow; 7.0.0 uses a hotspot.
                if (!threeDMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U);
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
        if (!row.valueVisible) continue;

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
    return true;
}

bool NextionDriver::refreshConfigMenuValues(const ConfigMenuView& view)
{
    if (!started_ || !pageReady_) return false;
    if (sleeping_) return false;
    // A keyboard return or navigation invalidates the whole page, so a
    // values-only reply must also restore labels, buttons and visibility.
    if (configVisibilityKnownMask_ == 0U) return renderConfigMenu(view);
    const bool fullRowMenu = isFullRowMenuLayout_();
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
        bool showValue = row.visible && row.valueVisible;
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
        const uint8_t visibilityBit = (uint8_t)(5U + (i * 3U));
        if (fullRowMenu) {
            // In-place value refreshes must restore full-row touch as well.
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            (void)sendCmdFmt_("tsw %s,0", leftObj);
        }

        if (alarmRow) {
            const uint32_t leftBco = alarmCritical ? 53925U : (alarmLatchOk ? 64520U : 12710U);
            (void)sendCmdFmt_("%s.bco=%lu", leftObj, (unsigned long)leftBco);
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 2U), rowButtonObj, showRowButton);
            (void)sendCmdFmt_("tsw %s,%u", rowButtonObj, showRowButton ? 1U : 0U);
            if (alarmLatchOk) {
                if (!fullRowMenu) (void)sendCmdFmt_("%s.bco=%u", rowButtonObj, 64520U);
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
            (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObjHidden, false);
            (void)sendCmdFmt_("tsw %s,0", rightObjHidden);
            continue;
        }

        char rightObj[8]{};
        snprintf(rightObj, sizeof(rightObj), "tV%u", (unsigned)i);
        (void)setConfigVisibility_((uint8_t)(visibilityBit + 1U), rightObj, true);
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
            // Returning from the keyboard can send a PAGE frame for the
            // *same* page with a context. It still needs to restore the
            // authoritative ConfigMenuModel state on Flow.io via UDP.
            const bool restoreContext = contextRef != 0U &&
                                        isMenuPageId_(payload[0]);
            const bool emitted = handlePageId_(payload[0], true, out);
            if (restoreContext) {
                out.type = HmiEventType::ConfigEnter;
                out.pageId = payload[0];
            }
            if (out.type == HmiEventType::ConfigEnter)
                out.contextRef = contextRef;
            return emitted || restoreContext;
        }

        case NEXTION_CMD_NAV:
            if (payloadLen < 1U) return false;
            switch (payload[0]) {
                case NAV_HOME:
                    out.type = HmiEventType::Home;
                    return true;
                case NAV_BACK:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::Back;
                    return true;
                case NAV_VALIDATE:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::Validate;
                    return true;
                case NAV_NEXT:
                    noteConfigPageNavigation_();
                    out.type = HmiEventType::NextPage;
                    return true;
                case NAV_PREV:
                    noteConfigPageNavigation_();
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
            out.type = HmiEventType::RowEdit;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_SET_TEXT: {
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
            noteConfigPageNavigation_();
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
                case HOME_ACTION_AUTO_MODE:
                    if (payloadLen >= 2U) {
                        // 6.0.0 used 0/1 (Manual/Auto); 7.0.0 may use 0/1/2.
                        out.command = HmiCommandId::HomeOperatingModeSet;
                        return true;
                    }
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    return legacyAutoToggle_(out);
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
                case HOME_ACTION_AUTO_MODE_TOGGLE:
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    return legacyAutoToggle_(out);
                case HOME_ACTION_ORP_AUTO_MODE_TOGGLE:
                case HOME_ACTION_PH_AUTO_MODE_TOGGLE:
                    // Retired independent ORP/pH auto controls have no safe
                    // equivalent in the unified Manual/Auto/Winter pool mode.
                    // Never forward the old wire IDs (6/7) as new commands.
                    return false;
                case HOME_ACTION_WINTER_MODE_TOGGLE:
                    if (isFullRowMenuLayout_()) {
                        out.command = HmiCommandId::HomeWinterModeSelect;
                        return true;
                    }
                    // Older TFTs display Winter as a toggle. Switching out
                    // of Winter returns to Manual, never changes to Auto.
                    if (!homeStateKnown_) return false;
                    if ((homeStateBits_ & (1UL << HMI_HOME_STATE_WINTER_MODE)) != 0U) {
                        out.command = HmiCommandId::HomeOperatingModeSet;
                        out.value = 0U;
                    } else {
                        out.command = HmiCommandId::HomeWinterModeSelect;
                    }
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
    if (pageChanged) {
        configVisibilityMask_ = 0U;
        // Returning from a keyboard recreates the menu with HMI defaults.
        // Neither visible nor hidden states from the previous page are known.
        configVisibilityKnownMask_ = 0U;
    }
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
                emitDebug_(valid ? "page-rx" : "page-drop", pageResponseBuf_, PageResponseBufSize);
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
                emitDebug_("custom-rx", customBuf_, frameLen);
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
