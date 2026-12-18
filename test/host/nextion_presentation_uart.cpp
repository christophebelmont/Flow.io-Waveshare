#include "Modules/HMIModule/Drivers/NextionDriver.h"
#include "../../shared/hmi/NextionHomeRecovery.h"
#include <cassert>
#include <string>
#include <initializer_list>

uint32_t testNowMs = 0;

struct Fixture {
    HardwareSerial serial;
    NextionDriver driver;
    bool physicalSleeping = false;
    bool sleepQueryResponds = true;
    Fixture(const char* model, const char* version, bool dual, bool native) {
        serial.onPrint = [this, model, version, dual, native](const char* command) {
            const std::string cmd(command);
            auto append = [this](const std::string& response) {
                serial.received.insert(serial.received.end(), response.begin(), response.end());
                serial.received.insert(serial.received.end(), {0xFF,0xFF,0xFF});
            };
            auto number = [&](uint8_t value) {
                append(std::string{char(0x71), char(value), char(0), char(0), char(0)});
            };
            if (cmd == "connect") append(std::string("comok 1,101,") + model + ",99,0,0,0");
            else if (cmd == "get globals.vaVersion.txt") append(std::string(1,char(0x70)) + version);
            else if (cmd == "get sleep") {
                if (sleepQueryResponds) number(physicalSleeping ? 1U : 0U);
            }
            else if (cmd == "sleep=0") physicalSleeping = false;
            else if (cmd == "get thsp") number(30);
            else if (cmd == "get globals.vaHmiFeatures.val" && native) number(3);
            else if (cmd == "get globals.vaDualHome.val" && dual) number(1);
            else if (cmd == "get globals.vaHomeSkin.val" && dual) number(0);
            else if (cmd.rfind("get ",0) == 0) append(std::string(1,char(0x1A)));
        };
        NextionDriverConfig config{}; config.serial = &serial;
        config.homePageAliasId=1; config.configPageAliasId=2; config.alarmPageAliasId=3;
        driver.setConfig(config);
        assert(driver.begin());
        assert(driver.requestHomePage());
        assert(sent("get globals.vaHmiFeatures.val") == (std::string(model).find("NX8048") == 0));
        serial.transmitted.clear();
    }
    bool sent(const std::string& s) const {
        const std::string bytes(serial.transmitted.begin(),serial.transmitted.end());
        return bytes.find(s)!=std::string::npos;
    }
    void page(uint8_t id) {
        serial.received.insert(serial.received.end(), {'#',2,0x50,id});
        HmiEvent e{}; assert(driver.pollEvent(e));
    }
};

void check(const char* model, const char* version, bool dual, bool native) {
    Fixture f(model,version,dual,native);
    // Origin and every native/new or legacy non-Anim font consume UTF-8.
    assert(f.driver.publishHomeText(HmiHomeTextField::MonthText,"Février"));
    assert(f.sent("globals.vaMonthText.txt=\"Février\""));
    if (dual) {
        assert(f.driver.publishHomeStateBits(1UL << HMI_HOME_STATE_ANIM_SKIN));
        assert(f.driver.requestHomePage());
        f.serial.transmitted.clear();
        assert(f.driver.publishHomeText(HmiHomeTextField::MonthText,"Décembre"));
        assert(f.sent(native ? "globals.vaMonthText.txt=\"Décembre\"" : "globals.vaMonthText.txt=\"D\xE9" "cembre\""));
    }
    f.page(10);
    ConfigMenuView view{};
    for (uint8_t pages : {1,3}) for (uint8_t page=0; page<pages; ++page) {
        view.pageIndex=page; view.pageCount=pages;
        testNowMs+=300;
        f.serial.transmitted.clear();
        assert(f.driver.renderConfigMenu(view));
        assert(f.sent("nPage.val="+std::to_string(page+1)));
        assert(f.sent("nPages.val="+std::to_string(pages)));
        assert(f.sent(page ? "tsw bPrev,1" : "tsw bPrev,0"));
        assert(f.sent(page+1<pages ? "tsw bNext,1" : "tsw bNext,0"));
        assert(f.sent("click mDrawScroll,0")==native);
        if (native && pages > 1) assert(!f.sent("vis bPrev,") && !f.sent("vis bNext,"));
        if (pages == 1) assert(f.sent("vis bPrev,0") && f.sent("vis bNext,0"));
        view.canValidate=true; view.canBack=true;
    }
    // Editable leaves retain pagination, including values-only refreshes.
    view.mode = ConfigMenuMode::Edit;
    for (uint8_t pages : {1,3}) for (uint8_t page=0; page<pages; ++page) {
        view.pageCount=pages; view.pageIndex=page;
        for (bool refresh : {false, true}) {
            testNowMs += 300; f.serial.transmitted.clear();
            assert(refresh ? f.driver.refreshConfigMenuValues(view) : f.driver.renderConfigMenu(view));
            assert(f.sent("nPage.val="+std::to_string(page+1)));
            assert(f.sent("nPages.val="+std::to_string(pages)));
            assert(f.sent(page ? "vis bPrev,1" : "vis bPrev,0"));
            assert(f.sent(page+1<pages ? "vis bNext,1" : "vis bNext,0"));
            assert(f.sent(page ? "tsw bPrev,1" : "tsw bPrev,0"));
            assert(f.sent(page+1<pages ? "tsw bNext,1" : "tsw bNext,0"));
            assert(!f.sent("tFlowComms"));
            assert(f.sent("click mDrawScroll,0") == native);
        }
    }
    view.mode = ConfigMenuMode::Browse;
    // Both numeric and text keyboards submit the same ROW_SET_TEXT opcode.
    // Even when the logical page report is unchanged, restore the whole parent.
    for (const std::string value : {"42", "Pool"}) {
        f.serial.received.insert(f.serial.received.end(), {'#', uint8_t(value.size()+2), 0x56, 0});
        f.serial.received.insert(f.serial.received.end(), value.begin(), value.end());
        HmiEvent event{};
        assert(f.driver.pollEvent(event) && event.type == HmiEventType::RowSetText);
        assert(value == event.text);
        testNowMs += 300; f.serial.transmitted.clear();
        assert(f.driver.refreshConfigMenuValues(view));
        assert(f.sent("tPath.txt=") && f.sent("vis tL0,"));
        assert(f.sent("vis tLoading,0") == (std::string(model) == "NX4832K035_011" && std::string(version) != "6.0.0"));
        assert(!f.sent("tFlowComms") && !f.sent("tBckGround"));
    }
    // Full render and values-only refresh must both restore/revoke permissions.
    const bool captioned = std::string(model) == "NX4832K035_011" && std::string(version) != "6.0.0";
    for (unsigned mask : {0U, 1U, 2U, 3U, 0U}) {
        view.canBack = (mask & 1U) != 0;
        view.canValidate = (mask & 2U) != 0;
        f.page(11); f.page(10); // enter from another screen to invalidate cached visibility
        testNowMs += 300; f.serial.transmitted.clear();
        assert(f.driver.renderConfigMenu(view));
        assert(f.sent(view.canBack ? "tsw bBack,1" : "tsw bBack,0"));
        assert(f.sent(view.canValidate ? "tsw bValid,1" : "tsw bValid,0"));
        assert(f.sent(captioned || view.canBack ? "vis bBack,1" : "vis bBack,0"));
        assert(f.sent(captioned || view.canValidate ? "vis bValid,1" : "vis bValid,0"));
        view.canBack = !view.canBack;
        view.canValidate = !view.canValidate;
        testNowMs += 300; f.serial.transmitted.clear();
        assert(f.driver.refreshConfigMenuValues(view));
        assert(f.sent(view.canBack ? "tsw bBack,1" : "tsw bBack,0"));
        assert(f.sent(view.canValidate ? "tsw bValid,1" : "tsw bValid,0"));
        if (!captioned) {
            assert(f.sent(view.canBack ? "vis bBack,1" : "vis bBack,0"));
            assert(f.sent(view.canValidate ? "vis bValid,1" : "vis bValid,0"));
        }
    }
    // Both adapters suppress identical visibility writes, but never suppress
    // touch permissions. A new page or explicit visibility write invalidates.
    f.page(11); f.page(10);
    testNowMs+=300; f.serial.transmitted.clear();
    assert(f.driver.renderConfigMenu(view));
    assert(f.sent("vis tL0,"));
    testNowMs+=300; f.serial.transmitted.clear();
    assert(f.driver.renderConfigMenu(view));
    assert(!f.sent("vis tL0,") && f.sent("tsw tL0,"));
    assert(f.driver.setObjectVisible("tL0",true));
    testNowMs+=300; f.serial.transmitted.clear();
    assert(f.driver.renderConfigMenu(view));
    assert(f.sent("vis tL0,"));
    f.page(11);
    testNowMs+=300; f.serial.transmitted.clear();
    assert(f.driver.renderConfigMenu(view));
    assert(!f.sent("click mDrawScroll,0"));
    for (const char* command : {"vis bBack,", "vis bValid,", "tsw bBack,", "tsw bValid,"})
        assert(!f.sent(command));
    f.serial.transmitted.clear();
    assert(f.driver.refreshConfigMenuValues(view));
    for (const char* command : {"vis bBack,", "vis bValid,", "tsw bBack,", "tsw bValid,"})
        assert(!f.sent(command));
}
// Reproduce the exact V7 3.5-inch sequence: custom logical ConfigEnter
// followed by a periodic native sendme report of physical page 5.
void checkSmallDisplayNativePageReports() {
    Fixture f("NX4832K035_011", "7.0.0", false, false);
    assert(f.driver.hasDisplayIdentity());
    f.page(10);
    ConfigMenuView view{};
    view.pageCount = 1U;
    auto native = [&](uint8_t id, HmiEvent& event) {
        f.serial.received.insert(f.serial.received.end(), {0x66,id,0xFF,0xFF,0xFF});
        return f.driver.pollEvent(event);
    };
    HmiEvent event{};
    for (unsigned i = 0; i < 3; ++i) {
        testNowMs += 5000U;
        assert(!native(5U, event)); // no false ConfigExit, stable logical page
        assert(f.driver.isConfigPage() && !f.driver.isAlarmPage());
        assert(f.driver.renderConfigMenu(view));
    }
    assert(native(2U, event) && event.type == HmiEventType::ConfigExit);
    assert(event.pageId == 12U && !f.driver.isConfigPage());
    assert(native(3U, event) && event.type == HmiEventType::Page);
    assert(event.pageId == 13U && !f.driver.isConfigPage());
    f.page(10U);
    assert(!native(5U, event));
    assert(f.driver.isConfigPage());
    assert(native(1U, event) && event.type == HmiEventType::ConfigExit);
    assert(f.driver.isHomePage());
    f.page(11U);
    assert(!native(7U, event));
    assert(f.driver.isAlarmPage());
    assert(native(4U, event) && event.type == HmiEventType::ConfigExit);
    assert(event.pageId == 4U && !f.driver.isConfigPage());
    assert(native(0U, event) && !f.driver.isHomePage());
}
// The PIR sends sleep=0 through the ESP32. A serial-command wake need
// not produce the automatic 0x87 notification. Exercise the real driver
// with and without that notification, not just its static page policy.
void checkWake(const char* model, const char* version, bool reloadHome) {
    Fixture f(model, version, false, false);
    f.page(0U);
    f.serial.transmitted.clear();
    assert(f.driver.configureSleep(30, true, false));
    assert(f.sent("wup=255") != reloadHome);
    auto event = [&](uint8_t code, HmiEventType type) {
        f.serial.received.insert(f.serial.received.end(), {code,0xFF,0xFF,0xFF});
        HmiEvent e{};
        assert(f.driver.pollEvent(e) && e.type == type);
    };
    for (unsigned cycle = 0; cycle < 3; ++cycle) {
        event(0x86, HmiEventType::DisplaySleep);
        assert(f.driver.isSleeping());
        f.serial.transmitted.clear();
        assert(f.driver.wakeFromSleep());
        assert(!f.driver.isSleeping());
        assert(f.sent("sleep=0"));
        assert(f.sent("page pageHome") == reloadHome);
        // A late automatic wake frame must not issue a second page command.
        f.serial.transmitted.clear();
        event(0x87, HmiEventType::DisplayWake);
        assert(!f.sent("page pageHome"));
        if (reloadHome) f.page(0U);
        f.serial.transmitted.clear();
        assert(f.driver.wakeFromSleep()); // PIR edge while already awake
        assert(!f.sent("page pageHome"));
    }
    event(0x86, HmiEventType::DisplaySleep);
    f.serial.transmitted.clear();
    event(0x87, HmiEventType::DisplayWake);
    assert(f.sent("page pageHome") == reloadHome);
    if (reloadHome) f.page(0U);
    f.page(10U);
    event(0x86, HmiEventType::DisplaySleep);
    f.serial.transmitted.clear();
    assert(f.driver.wakeFromSleep());
    assert(!f.sent("page pageHome") && f.driver.isConfigPage());
    f.page(0U);
    event(0x86, HmiEventType::DisplaySleep);
    f.serial.transmitted.clear();
    assert(f.driver.showFirmwareUpdateScreen(false));
    assert(!f.sent("page pageHome") && f.sent("page 0"));
    f.serial.transmitted.clear();
    event(0x87, HmiEventType::DisplayWake);
    assert(!f.sent("page pageHome")); // OTA overlay retains ownership
    assert(f.driver.restoreFirmwareUpdateScreen());
}
// No 0x86 or 0x87: the PIR command can still wake the hardware. Model
// the controller's deferred recovery using the production UART driver.
void checkMotionWakeWithMissingEvents(bool sleepQueryResponds) {
    Fixture f("NX4832K035_011", "7.0.0", false, false);
    f.page(0U);
    f.serial.transmitted.clear();
    assert(!f.driver.isSleeping());
    f.physicalSleeping = true;
    f.sleepQueryResponds = sleepQueryResponds;
    assert(f.driver.requestMotionWake() == (sleepQueryResponds
        ? NextionDriver::MotionWakeResult::SentFromSleep : NextionDriver::MotionWakeResult::SentUnverified));
    assert(f.sent("get sleep") && f.sent("wup=1") && f.sent("sleep=0") && !f.sent("page pageHome"));
    const std::string bytes(f.serial.transmitted.begin(), f.serial.transmitted.end());
    assert(bytes.find("wup=1") < bytes.find("sleep=0"));

    NextionHomeRecovery recovery;
    recovery.start(NextionHomeRecovery::Reason::Motion, millis());
    testNowMs += NextionHomeRecovery::MotionSettleMs;
    assert(recovery.advance(millis()) == NextionHomeRecovery::Action::Reload);
    assert(f.driver.requestHomePage());
    assert(f.sent("page pageHome"));

    // No response to the first command: retry, then consume the real
    // HMI's load notifications and stop retrying.
    f.serial.transmitted.clear();
    testNowMs += NextionHomeRecovery::RetryMs;
    assert(recovery.advance(millis()) == NextionHomeRecovery::Action::Reload);
    assert(f.driver.requestHomePage());
    assert(f.sent("page pageHome"));
    f.page(0U);
    f.serial.received.insert(f.serial.received.end(), {'#',3,0x60,3,0});
    HmiEvent event{};
    assert(f.driver.pollEvent(event));
    assert(event.type == HmiEventType::Command);
    assert(event.command == HmiCommandId::HomeSyncRequest);
    recovery.reset();
    assert(recovery.advance(millis() + NextionHomeRecovery::RetryMs) ==
           NextionHomeRecovery::Action::None);
}
void checkMotionWhenAwake() {
    Fixture f("NX4832K035_011", "7.0.0", false, false);
    f.page(10U); // a new PIR edge must not interrupt menu navigation
    for (unsigned i = 0; i < 3; ++i) {
        testNowMs += 1000U;
        f.serial.transmitted.clear();
        assert(f.driver.requestMotionWake() == NextionDriver::MotionWakeResult::AlreadyAwake);
        assert(f.sent("get sleep") && !f.sent("wup=") && !f.sent("sleep=0") && !f.sent("page pageHome"));
        assert(f.driver.isConfigPage());
    }
    // The firmware cache can also be stale in the other direction.
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF});
    HmiEvent event{};
    assert(f.driver.pollEvent(event) && f.driver.isSleeping());
    f.serial.transmitted.clear();
    assert(f.driver.requestMotionWake() == NextionDriver::MotionWakeResult::AlreadyAwake);
    assert(!f.driver.isSleeping() && !f.sent("sleep=0"));

    // Real, reported sleep: only the delayed recovery may send page Home.
    f.page(0U);
    f.physicalSleeping = true;
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && f.driver.isSleeping());
    f.serial.transmitted.clear();
    assert(f.driver.requestMotionWake() == NextionDriver::MotionWakeResult::SentFromSleep);
    assert(!f.driver.isSleeping() && f.sent("sleep=0") && !f.sent("page pageHome"));
}
// Hardware trace: delayed native HomeSync occurs 264 ms after sleep=0.
// Neither an early nor a late UART wake notification may reload Home.
void checkNativeMotionWake(bool earlyWakeReport, bool fromHome) {
    Fixture f("NX4832K035_011", "7.0.0", false, false);
    f.page(fromHome ? 0U : 10U);
    f.physicalSleeping = true;
    f.serial.transmitted.clear();
    assert(f.driver.requestMotionWake() == NextionDriver::MotionWakeResult::SentFromSleep);
    assert(f.sent("wup=1") && f.sent("sleep=0") && !f.sent("page pageHome"));
    NextionHomeRecovery recovery;
    const uint32_t start = millis();
    recovery.start(NextionHomeRecovery::Reason::Motion, start);
    HmiEvent event{};
    auto wake = [&]() {
        f.serial.received.insert(f.serial.received.end(), {0x87,0xFF,0xFF,0xFF});
        assert(f.driver.pollEvent(event) && event.type == HmiEventType::DisplayWake);
        assert(!f.sent("page pageHome"));
    };
    if (earlyWakeReport) wake();
    testNowMs = start + 264U;
    assert(recovery.advance(millis()) == NextionHomeRecovery::Action::None);
    f.serial.received.insert(f.serial.received.end(), {'#',2,0x50,0,'#',3,0x60,3,0});
    do {
        assert(f.driver.pollEvent(event));
    } while (event.type != HmiEventType::Command);
    assert(event.command == HmiCommandId::HomeSyncRequest);
    recovery.reset();
    if (!earlyWakeReport) wake();
    assert(recovery.advance(start + NextionHomeRecovery::MotionSettleMs) ==
           NextionHomeRecovery::Action::None);
    assert(!f.sent("page pageHome"));
    // A subsequent real sleep restores the unchanged tactile-wake path.
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && event.type == HmiEventType::DisplaySleep);
    f.serial.received.insert(f.serial.received.end(), {0x87,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && event.type == HmiEventType::DisplayWake);
    assert(f.sent("page pageHome"));
}
// A native report of the calibration page must never read as Alarms or Config.
void checkCalibrationPage(const char* model, uint8_t physical) {
    Fixture f(model, "7.0.0", true, strncmp(model, "NX8048", 6) == 0);
    f.serial.received.insert(f.serial.received.end(), {0x66,physical,0xFF,0xFF,0xFF});
    HmiEvent event{};
    bool seen = false;
    while (f.driver.pollEvent(event)) seen |= event.type == HmiEventType::Page && event.pageId == 20;
    assert(seen && !f.driver.isAlarmPage() && !f.driver.isConfigPage() && !f.driver.isHomePage());
}
// The combined 800x480 TFT starts in Origin after power loss; PAGE=0 is
// the same logical frame for both Home skins. Replay actual HMI load order.
void checkDualHomeRecovery(const char* model) {
    Fixture f(model, "7.0.0", true, true);
    constexpr uint32_t anim = 1UL << HMI_HOME_STATE_ANIM_SKIN;
    HmiEvent event{};
    auto loadHome = [&](bool animated) {
        f.serial.received.insert(f.serial.received.end(), {'#',2,0x50,0});
        if (animated) f.serial.received.insert(f.serial.received.end(), {'#',3,0x60,18,1});
        f.serial.received.insert(f.serial.received.end(), {'#',3,0x60,3,0});
        bool sync = false;
        while (f.driver.pollEvent(event)) {
            if (event.type == HmiEventType::Command && event.command == HmiCommandId::HomeSyncRequest)
                sync = true;
        }
        assert(sync && f.driver.isHomePage());
    };
    auto nativePage = [&](uint8_t physical) {
        f.serial.received.insert(f.serial.received.end(), {0x66,physical,0xFF,0xFF,0xFF});
        bool homeRefresh = false;
        while (f.driver.pollEvent(event))
            homeRefresh |= event.type == HmiEventType::Home;
        return homeRefresh;
    };
    auto publish = [&](uint32_t bits, const char* expectedPage) {
        f.serial.transmitted.clear();
        assert(f.driver.publishHomeStateBits(bits));
        assert(f.sent("page pageHomeAnim") == (expectedPage && std::string(expectedPage) == "anim"));
        if (!expectedPage) assert(!f.sent("page pageHome"));
        else if (std::string(expectedPage) == "origin")
            assert(f.sent("page pageHome") && !f.sent("page pageHomeAnim"));
    };

    loadHome(false);
    publish(anim, "anim");
    loadHome(true);
    publish(anim, nullptr); // no duplicate load

    // Screen-only restart, while the ESP32 remains online (even after
    // a previous sleep notification, with no matching wake notification).
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && f.driver.isSleeping());
    loadHome(false);
    assert(!f.driver.isSleeping());
    publish(anim, "anim");
    loadHome(true);
    publish(anim, nullptr);

    // Touch wake with missing Home load frames: sendme observes Origin.
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && f.driver.isSleeping());
    f.serial.transmitted.clear();
    f.serial.received.insert(f.serial.received.end(), {0x87,0xFF,0xFF,0xFF});
    assert(f.driver.pollEvent(event) && !f.driver.isSleeping());
    assert(f.sent("sendme") && !f.sent("page pageHome"));
    assert(nativePage(1U)); // logical Home unchanged; request state anyway
    publish(anim, "anim");
    loadHome(true);
    assert(!nativePage(10U)); // no extra Home event when the skin matches
    publish(anim, nullptr);

    // The chosen Origin skin stays Origin; menu wake never opens Home.
    publish(0U, "origin");
    loadHome(false);
    publish(0U, nullptr);
    f.page(10U);
    f.serial.received.insert(f.serial.received.end(), {0x86,0xFF,0xFF,0xFF,0x87,0xFF,0xFF,0xFF});
    while (f.driver.pollEvent(event)) {}
    nativePage(2U);
    publish(anim, nullptr);
    assert(f.driver.isConfigPage());
}
int main() {
    checkCalibrationPage("NX4832K035_011", 8);
    checkCalibrationPage("NX8048P050_011", 11);
    checkCalibrationPage("NX8048P070_011", 11);
    checkDualHomeRecovery("NX8048P050_011");
    checkDualHomeRecovery("NX8048P070_011");
    checkSmallDisplayNativePageReports();
    checkNativeMotionWake(true, true);
    checkNativeMotionWake(false, true);
    checkNativeMotionWake(true, false);
    checkNativeMotionWake(false, false);
    checkMotionWhenAwake();
    checkMotionWakeWithMissingEvents(true);
    checkMotionWakeWithMissingEvents(false);
    checkWake("NX4832K035_011", "7.0.0", true);
    checkWake("NX4832K035_011", "6.0.0", false);
    checkWake("NX8048P050_011", "7.0.0", false);
    checkWake("NX8048P070_011", "7.0.0", false);
    check("NX8048P050_011","7.0.0",true,true);
    check("NX8048P070_011","7.0.0",true,true);
    check("NX8048P050_011","7.0.0",true,false);
    check("NX8048P050_011","6.0.0",false,false);
    check("NX4832K035_011","7.0.0",false,false);
}

