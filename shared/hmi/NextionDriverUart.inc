// Shared NextionDriver member implementations. Include once in each driver translation unit.

bool NextionDriver::sendCmdFmt_(const char* fmt, ...)
{
    if (!fmt) return false;
    char cmd[TxBufSize]{};
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(cmd, sizeof(cmd), fmt, ap);
    va_end(ap);
    if (n <= 0 || (size_t)n >= sizeof(cmd)) return false;
    return sendCmd_(cmd);
}

bool NextionDriver::sendNum_(const char* objectName, uint32_t value)
{
    if (!objectName || objectName[0] == '\0') return false;
    return sendCmdFmt_("%s.val=%lu", objectName, (unsigned long)value);
}

bool NextionDriver::sendInt_(const char* objectName, int32_t value)
{
    if (!objectName || objectName[0] == '\0') return false;
    return sendCmdFmt_("%s.val=%ld", objectName, (long)value);
}

bool NextionDriver::sendText_(const char* objectName, const char* value, bool latin)
{
    char cmd[TxBufSize]{};
    return NextionTextEncoding::command(cmd, sizeof(cmd), objectName, value, latin) && sendCmd_(cmd);
}

bool NextionDriver::readNumberResponse_(uint32_t& value, uint16_t timeoutMs)
{
    value = 0U;
    if (!started_ || !cfg_.serial) return false;

    uint8_t frame[12]{};
    uint8_t len = 0U;
    uint8_t ffCount = 0U;
    const uint32_t start = millis();

    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t b = (uint8_t)rb;

            if (b == NEXTION_FF) {
                ++ffCount;
                if (ffCount >= 3U) {
                    if (len >= 5U && frame[0] == NEXTION_RSP_NUMBER) {
                        value = (uint32_t)frame[1] |
                                ((uint32_t)frame[2] << 8) |
                                ((uint32_t)frame[3] << 16) |
                                ((uint32_t)frame[4] << 24);
                        return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                }
                continue;
            }

            while (ffCount > 0U) {
                if (len < sizeof(frame)) frame[len++] = NEXTION_FF;
                --ffCount;
            }

            if (len < sizeof(frame)) {
                frame[len++] = b;
            } else {
                len = 0U;
                ffCount = 0U;
            }
        }
        delay(1);
    }

    return false;
}

bool NextionDriver::readTextResponse_(char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (!started_ || !cfg_.serial) return false;

    char frame[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    uint8_t len = 0U;
    uint8_t ffCount = 0U;
    bool stringFrame = false;
    const uint32_t start = millis();

    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t b = (uint8_t)rb;

            if (b == NEXTION_FF) {
                ++ffCount;
                if (ffCount >= 3U) {
                    if (stringFrame) {
                        frame[len] = '\0';
                        strncpy(out, frame, outLen - 1U);
                        out[outLen - 1U] = '\0';
                        return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                    stringFrame = false;
                }
                continue;
            }

            if (ffCount > 0U) {
                len = 0U;
                ffCount = 0U;
                stringFrame = false;
            }

            if (!stringFrame) {
                if (b == NEXTION_RSP_STRING) {
                    stringFrame = true;
                    len = 0U;
                }
                continue;
            }

            if (len + 1U < sizeof(frame)) {
                frame[len++] = (char)b;
            } else {
                len = 0U;
                ffCount = 0U;
                stringFrame = false;
            }
        }
        delay(1);
    }

    return false;
}

bool NextionDriver::readConnectResponse_(char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!out || outLen == 0U || !started_ || !cfg_.serial) return false;
    out[0] = '\0';

    size_t len = 0U;
    uint8_t ffCount = 0U;
    const uint32_t start = millis();
    while ((uint32_t)(millis() - start) < (uint32_t)timeoutMs) {
        while (cfg_.serial->available() > 0) {
            const int rb = cfg_.serial->read();
            if (rb < 0) break;
            const uint8_t value = (uint8_t)rb;
            if (value == NEXTION_FF) {
                if (++ffCount >= 3U) {
                    if (len > 0U) {
                        out[len] = '\0';
                        if (strncmp(out, "comok ", 6U) == 0) return true;
                    }
                    len = 0U;
                    ffCount = 0U;
                }
                continue;
            }
            if (ffCount > 0U) {
                len = 0U;
                ffCount = 0U;
            }
            if (len + 1U >= outLen) {
                len = 0U;
                continue;
            }
            out[len++] = (char)value;
        }
        delay(1);
    }
    out[0] = '\0';
    return false;
}

bool NextionDriver::readNumber_(const char* expr, uint32_t& value, uint16_t timeoutMs)
{
    if (!started_ || !cfg_.serial || !expr || expr[0] == '\0') return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmdFmt_("get %s", expr)) return false;
    return readNumberResponse_(value, timeoutMs);
}

bool NextionDriver::readText_(const char* expr, char* out, size_t outLen, uint16_t timeoutMs)
{
    if (!started_ || !cfg_.serial || !expr || expr[0] == '\0' || !out || outLen == 0U) return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmdFmt_("get %s", expr)) return false;
    return readTextResponse_(out, outLen, timeoutMs);
}

bool NextionDriver::detectDisplayIdentity(uint16_t timeoutMs, bool force)
{
    if (identityDetected_ && !force) return true;
    if (!started_ || !cfg_.serial || sleeping_) return false;

    while (cfg_.serial->available() > 0) {
        (void)cfg_.serial->read();
    }
    customFrameActive_ = false;
    customExpectedLen_ = 0U;
    customLen_ = 0U;
    pageResponseActive_ = false;
    pageResponseLen_ = 0U;
    touchResponseActive_ = false;
    touchResponseLen_ = 0U;

    if (!sendCmd_("")) return false;
    delay(40);
    if (!sendCmd_("connect")) return false;

    char response[192]{};
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayIdentityReadTimeoutMs;
    HmiDisplayIdentity detected{};
    if (!readConnectResponse_(response, sizeof(response), effectiveTimeout) ||
        !parseNextionConnectResponse(response, detected)) {
        return false;
    }

    const bool refreshPresentation = !identityDetected_ ||
        strcmp(displayIdentity_.compatibility, detected.compatibility) != 0;
    displayIdentity_ = detected;
    identityDetected_ = true;
    if (refreshPresentation && versionDetected_) {
        presentation_.probe(displayVersion_, displayIdentity_.compatibility,
            [this](const char* expr, uint32_t& value, uint16_t timeout) {
                return readNumber_(expr, value, timeout);
            });
    }
    return true;
}

bool NextionDriver::configureSleep(uint16_t noTouchSeconds, bool wakeOnTouch, bool wakeOnSerial)
{
    if (!started_ || (noTouchSeconds != 0U && noTouchSeconds < 3U)) return false;
    if (sleeping_ && !wakeFromSleep()) return false;
    bool ok = true;
    ok = sendCmdFmt_("thsp=%u", (unsigned)noTouchSeconds) && ok;
    ok = sendCmdFmt_("thup=%u", wakeOnTouch ? 1U : 0U) && ok;
    ok = sendCmdFmt_("usup=%u", wakeOnSerial ? 1U : 0U) && ok;
    ok = sendCmd_("ussp=0") && ok;
    ok = sendCmd_("wup=255") && ok;
    uint32_t applied = 0U;
    return ok && readNumber_("thsp", applied, 140U) && applied == noTouchSeconds;
}

bool NextionDriver::wakeFromSleep()
{
    if (!started_) return false;
    if (!sendCmd_("sleep=0")) return false;
    sleeping_ = false;
    return true;
}

bool NextionDriver::detectDisplayVersion(uint16_t timeoutMs, bool force)
{
    if (versionDetected_ && !force) return true;

    char detected[HMI_DISPLAY_VERSION_TEXT_MAX]{};
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayVersionReadTimeoutMs;
    if (!readText_(NextionObject::DisplayVersionExpr, detected, sizeof(detected), effectiveTimeout)) return false;
    if (!isVersionTextValid_(detected)) return false;

    const bool refreshPresentation = !versionDetected_ || strcmp(displayVersion_, detected) != 0;
    strncpy(displayVersion_, detected, sizeof(displayVersion_) - 1U);
    displayVersion_[sizeof(displayVersion_) - 1U] = '\0';
    versionDetected_ = true;
    // Probe on version discovery, including delayed discovery after boot/OTA.
    homeNavigation_.onVersionDetected(refreshPresentation, displayVersion_,
        [this](const char* name, uint32_t& value, uint16_t timeout) {
            return readNumber_(name, value, timeout);
        });
    if (refreshPresentation && identityDetected_) {
        presentation_.probe(displayVersion_, displayIdentity_.compatibility,
            [this](const char* expr, uint32_t& value, uint16_t timeout) {
                return readNumber_(expr, value, timeout);
            });
    }
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    communicationDetected_ = true;
#endif
    return true;
}

bool NextionDriver::refreshSleepState(uint16_t timeoutMs)
{
    if (!started_) return false;
    uint32_t value = 0U;
    const uint16_t effectiveTimeout = timeoutMs != 0U ? timeoutMs : cfg_.displayVersionReadTimeoutMs;
    if (!readNumber_("sleep", value, effectiveTimeout)) return false;
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    communicationDetected_ = true;
#endif
    sleeping_ = value != 0U;
    return true;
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
                const uint8_t pageId = NextionPagePolicy::nativePage35V7(
                    homeNavigation_.logicalPage(pageResponseBuf_[0], cfg_.homePageId),
                    displayIdentity_, versionDetected_ ? displayVersion_ : nullptr);
                pageResponseActive_ = false;
                pageResponseLen_ = 0U;
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
                if (valid) emitDebug_("page-rx", pageResponseBuf_, PageResponseBufSize);
#endif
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
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
                emitDebug_("custom-rx", customBuf_, frameLen);
#endif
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
            NextionUart::onWake(sleeping_,
                NextionPagePolicy::needsHomeReloadAfterWake(
                    isHomePage(), firmwareUpdateScreenActive_, displayIdentity_,
                    versionDetected_ ? displayVersion_ : nullptr),
                [this]() { (void)requestHomePage(); });
            out.type = HmiEventType::DisplayWake;
            return true;
        }
    }

    return false;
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
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
            if (payload[0] >= NAV_BACK && payload[0] <= NAV_PREV) noteConfigPageNavigation_();
#else
            if (payload[0] >= NAV_BACK && payload[0] <= NAV_PREV) configRebuildRequired_ = true;
#endif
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
#ifndef FLOWIO_NEXTION_REMOTE_DRIVER
            configRebuildRequired_ = true;
#endif
            out.type = HmiEventType::RowEdit;
            out.row = payload[0];
            return true;

        case NEXTION_CMD_ROW_SET_TEXT: {
            if (payloadLen < 2U || payload[0] >= ConfigMenuModel::RowsPerPage) return false;
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
            noteConfigPageNavigation_();
#else
            configRebuildRequired_ = true;
#endif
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
                    if (payloadLen >= 2U) {
                        out.command = HmiCommandId::HomeOperatingModeSet;
                        return true;
                    }
                    if (NextionPagePolicy::hasModernLayout(versionDetected_ ? displayVersion_ : nullptr)) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    if (!homeStateKnown_) return false;
                    out.command = HmiCommandId::HomeOperatingModeSet;
                    out.value = (homeStateBits_ & (1UL << HMI_HOME_STATE_AUTO_MODE)) ? 0U : 1U;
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
                    if (NextionPagePolicy::hasModernLayout(versionDetected_ ? displayVersion_ : nullptr)) {
                        out.command = HmiCommandId::HomeOperatingModeCycle;
                        return true;
                    }
                    if (!homeStateKnown_) return false;
                    out.command = HmiCommandId::HomeOperatingModeSet;
                    out.value = (homeStateBits_ & (1UL << HMI_HOME_STATE_AUTO_MODE)) ? 0U : 1U;
                    return true;
                case HOME_ACTION_WINTER_MODE_SELECT:
                    if (!NextionPagePolicy::hasModernLayout(versionDetected_ ? displayVersion_ : nullptr)) {
                        if (!homeStateKnown_) return false;
                        if (homeStateBits_ & (1UL << HMI_HOME_STATE_WINTER_MODE)) {
                            out.command = HmiCommandId::HomeOperatingModeSet;
                            out.value = 0U;
                            return true;
                        }
                    }
                    out.command = HmiCommandId::HomeWinterModeSelect;
                    return true;
                case HOME_ACTION_LIGHTS_TOGGLE:
                    out.command = HmiCommandId::HomeLightsToggle;
                    return true;
                case HOME_ACTION_ROBOT_TOGGLE:
                    out.command = HmiCommandId::HomeRobotToggle;
                    return true;
                case HOME_ACTION_HEATER_TOGGLE:
                    out.command = HmiCommandId::HomeHeaterToggle;
                    return true;
                case HOME_ACTION_FILLING_TOGGLE:
                    out.command = HmiCommandId::HomeFillingToggle;
                    return true;
                case HOME_ACTION_ANIM_CAPABILITIES:
                    homeNavigation_.reportActive(out.value == 1U);
                    out.command = HmiCommandId::HomeAnimCapabilities;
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
    // Only older dual-home HMIs require a redirect after native navigation.
    if (homeNavigation_.legacyReturnNeedsRedirect(
            isHomePageId_(pageId) && wasKnown && !isHomePageId_(prevPage), emitEvents)) {
        (void)requestHomePage();
    }

    if (!emitEvents) return false;
    const bool pageChanged = (!wasKnown || prevPage != pageId);
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    if (pageChanged) {
        configVisibilityMask_ = 0U;
        // Returning from a keyboard recreates the menu with HMI defaults.
        // Neither visible nor hidden states from the previous page are known.
        configVisibilityKnownMask_ = 0U;
    }
#endif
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

bool NextionDriver::requestPageReport()
{
    if (sleeping_) return false;
    return sendCmd_("sendme");
}

bool NextionDriver::currentPage(uint8_t& out) const
{
    if (!currentPageKnown_) return false;
    out = currentPage_;
    return true;
}

bool NextionDriver::isHomePage() const
{
    return currentPageKnown_ && isHomePageId_(currentPage_);
}

bool NextionDriver::isConfigPage() const
{
    return currentPageKnown_ && isMenuPageId_(currentPage_);
}

bool NextionDriver::isAlarmPage() const
{
    return currentPageKnown_ && isAlarmPageId_(currentPage_);
}

bool NextionDriver::setTouchEnabled(bool enabled)
{
    if (sleeping_) return false;
    return sendCmdFmt_("tsw 255,%u", enabled ? 1U : 0U);
}

bool NextionDriver::setObjectVisible(const char* objectName, bool visible)
{
    if (!started_ || !objectName || objectName[0] == '\0') return false;
    if (sleeping_) return false;
    return sendCmdFmt_("vis %s,%u", objectName, visible ? 1U : 0U);
}

bool NextionDriver::syncHomeSkin_()
{
    return homeNavigation_.sync(
        [this](const char* name, uint32_t value) { return sendNum_(name, value); });
}

const char* NextionDriver::homeTextObjectName_(HmiHomeTextField field) const
{
    switch (field) {
        case HmiHomeTextField::WaterTemp:
            return NextionObject::WaterTempText;
        case HmiHomeTextField::AirTemp:
            return NextionObject::AirTempText;
        case HmiHomeTextField::Ph:
            return NextionObject::PhText;
        case HmiHomeTextField::Orp:
            return NextionObject::OrpText;
        case HmiHomeTextField::Time:
            return NextionObject::TimeText;
        case HmiHomeTextField::Date:
            return NextionObject::DateText;
        case HmiHomeTextField::ErrorMessage:
            return NextionObject::ErrorMessageText;
        case HmiHomeTextField::DayText:
            return NextionObject::DayText;
        case HmiHomeTextField::MonthText:
            return NextionObject::MonthText;
        case HmiHomeTextField::PressureBar: return NextionObject::AnimPressure;
        case HmiHomeTextField::WaterTotalM3: return NextionObject::AnimTotal;
        case HmiHomeTextField::WaterCounterIndex: return NextionObject::AnimIndex;
        case HmiHomeTextField::TankPhPercent: return NextionObject::AnimPhLevel;
        case HmiHomeTextField::TankTreatmentPercent: return NextionObject::AnimTreatmentLevel;
        case HmiHomeTextField::WeatherCode: return NextionObject::AnimWeather;
        case HmiHomeTextField::FlowM3H: return NextionObject::AnimFlow;
        case HmiHomeTextField::FiltrationRpm: return NextionObject::AnimRpm;
        case HmiHomeTextField::PacSetpointC: return NextionObject::AnimPacSetpoint;
        default:
            return nullptr;
    }
}

const char* NextionDriver::homeGaugeObjectName_(HmiHomeGaugeField field) const
{
    switch (field) {
        case HmiHomeGaugeField::PhPercent:
            return NextionObject::PhGaugePercent;
        case HmiHomeGaugeField::OrpPercent:
            return NextionObject::OrpGaugePercent;
        default:
            return nullptr;
    }
}

bool NextionDriver::publishHomeText(HmiHomeTextField field, const char* text)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendText_(homeTextObjectName_(field), text,
        NextionTextEncoding::legacyLatinMonth(field, homeNavigation_.selectedAnim(), presentation_.utf8Fonts()));
}

bool NextionDriver::publishHomeGaugePercent(HmiHomeGaugeField field, uint16_t percent)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendNum_(homeGaugeObjectName_(field), percent);
}

bool NextionDriver::publishHomeAlarmBits(uint32_t alarmBits)
{
    if (!started_) return false;
    if (sleeping_) return false;
    return sendNum_(NextionObject::AlarmBits, alarmBits);
}

bool NextionDriver::isLegacyV2() const
{
    return versionDetected_ && versionMajorEquals_(displayVersion_, 2U);
}

bool NextionDriver::publishV2Needles(const NextionV2NeedlePublish& publish)
{
    if (!started_ || !isLegacyV2()) return false;
    if (sleeping_) return false;

    bool ok = true;
    if (publish.ph) ok = sendInt_("vaPHNiddle", publish.phNeedle) && ok;
    if (publish.orp) ok = sendInt_("vaOrpNiddle", publish.orpNeedle) && ok;
    if (publish.psi) ok = sendNum_("vaPSINiddle", publish.psiNeedle) && ok;
    return ok;
}

bool NextionDriver::restoreSavedPage_(uint8_t logicalPageId)
{
    if (isHomePageId_(logicalPageId)) return sendCmd_(
        homeNavigation_.homeCommand());
    if (isConfigPageId_(logicalPageId)) return sendCmd_("page pageCfgMenu");
    if (isAlarmPageId_(logicalPageId)) return sendCmd_("page pageAlarms");
    // A keyboard/other transient screen cannot be reconstructed from its
    // virtual ID; Home is a safe and supported recovery destination.
    return sendCmd_(homeNavigation_.homeCommand());
}

bool NextionDriver::showFirmwareUpdateScreen(bool remoteDisplay)
{
    if (!started_ || !cfg_.serial) return false;
    if (firmwareUpdateScreenActive_) return true;
    const uint8_t previousPage = currentPageKnown_ ? currentPage_ : cfg_.homePageId;
    if (!wakeFromSleep()) return false;
    delay(80U);
    const bool ok = NextionFirmwareUpdateOverlay::draw(
        displayIdentity_.compatibility, remoteDisplay,
        [this](const char* command) { return sendCmd_(command); });
    if (ok) {
        firmwareUpdateRestorePage_ = previousPage;
        firmwareUpdateScreenActive_ = true;
    } else {
        // A partial UART draw must never leave the old interface blank.
        (void)restoreSavedPage_(previousPage);
        currentPageKnown_ = false;
        pageReady_ = false;
    }
    return ok;
}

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

bool NextionDriver::begin()
{
    if (started_) return true;
    if (!cfg_.serial) return false;

    if (cfg_.rxPin >= 0 && cfg_.txPin >= 0) {
        cfg_.serial->begin(cfg_.baud, SERIAL_8N1, cfg_.rxPin, cfg_.txPin);
    } else {
        cfg_.serial->begin(cfg_.baud);
    }
    delay(30);
    started_ = true;
    pageReady_ = false;
#ifndef FLOWIO_NEXTION_REMOTE_DRIVER
    configRebuildRequired_ = true;
#else
    communicationDetected_ = false;
#endif
    versionDetected_ = false;
    homeStateKnown_ = false;
    presentation_.reset();
    identityDetected_ = false;
    displayVersion_[0] = '\0';
    displayIdentity_ = HmiDisplayIdentity{};
    lastRenderMs_ = 0;
    sleeping_ = false;
    firmwareUpdateScreenActive_ = false;
    // The local module supplies the persisted preference before begin().
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    homeNavigation_.reset();
#else
    homeNavigation_.reset(true);
#endif
    firmwareUpdateRestorePage_ = cfg_.homePageId;
    customFrameActive_ = false;
    customExpectedLen_ = 0;
    customLen_ = 0;
    pageResponseActive_ = false;
    pageResponseLen_ = 0;
    touchResponseActive_ = false;
    touchResponseLen_ = 0;
    currentPageKnown_ = false;
    currentPage_ = 0;
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    configVisibilityMask_ = 0U;
    configVisibilityKnownMask_ = 0U;
#endif

    (void)refreshSleepState();
    (void)detectDisplayIdentity();
    (void)detectDisplayVersion();
    // Reload Home after ESP reboot to clear any stale OTA overlay.
    // RemoteDisplay waits briefly for the authoritative skin from Flow.io.
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    bootHomePending_ = homeNavigation_.dualHomeAvailable();
    bootHomeStartedMs_ = millis();
    if (!bootHomePending_) (void)requestHomePage();
#else
    (void)requestHomePage();
#endif
    return true;
}

bool NextionDriver::requestHomePage()
{
    if (!started_ || !cfg_.serial || firmwareUpdateScreenActive_) return false;
    if (sleeping_ && !wakeFromSleep()) return false;
    if (!homeNavigation_.requestHome(
            [this](const char* name, uint32_t value) { return sendNum_(name, value); },
            [this](const char* cmd) { return sendCmd_(cmd); })) return false;
    // Force pageHome's real load event to be observed, even if a stale
    // native page-0 report previously described the technical globals page.
#ifdef FLOWIO_NEXTION_REMOTE_DRIVER
    bootHomePending_ = false;
#endif
    currentPageKnown_ = false;
    pageReady_ = false;
    return true;
}
