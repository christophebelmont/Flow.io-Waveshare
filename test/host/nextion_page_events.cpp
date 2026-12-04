#include "Modules/HMIModule/Drivers/NextionDriver.h"

#include <cassert>
#include <algorithm>
#include <initializer_list>
#include <string>

uint32_t testNowMs = 0;

struct Fixture {
    HardwareSerial serial;
    NextionDriver driver;

    Fixture(const char* model = nullptr, const char* version = "7.0.0", bool scrollbar = false) {
        if (model) {
            serial.onPrint = [this, model, version, scrollbar](const char* command) {
                const std::string cmd(command);
                auto append = [this](const std::string& response) {
                    serial.received.insert(serial.received.end(), response.begin(), response.end());
                    serial.received.insert(serial.received.end(), {0xFF, 0xFF, 0xFF});
                };
                if (cmd == "connect") {
                    append(std::string("comok 1,101,") + model + ",99,0,0,0");
                } else if (cmd == "get globals.vaVersion.txt") {
                    append(std::string(1, char(0x70)) + version);
                } else if (cmd == "get sleep" || (cmd == "get pTrack.pic" && scrollbar)) {
                    serial.received.insert(serial.received.end(), {0x71, 0, 0, 0, 0, 0xFF, 0xFF, 0xFF});
                } else if (cmd == "get pTrack.pic") {
                    serial.received.insert(serial.received.end(), {0x1A, 0xFF, 0xFF, 0xFF});
                }
            };
        }
        NextionDriverConfig config{};
        config.serial = &serial;
        config.homePageAliasId = 1U;
        config.configPageAliasId = 2U;
        config.alarmPageAliasId = 3U;
        driver.setConfig(config);
        assert(driver.begin());
        // Regression: page 0 is the globals page on 7.0.0; the Nextion
        // must not be sent there after it briefly boots into pageHome.
        assert(sent("page pageHome"));
        assert(!sent("page 0"));
        serial.transmitted.clear();
    }

    bool sent(const char* command) const {
        const std::string bytes(serial.transmitted.begin(), serial.transmitted.end());
        return bytes.find(command) != std::string::npos;
    }

    HmiEvent receive(std::initializer_list<uint8_t> bytes) {
        serial.received.insert(serial.received.end(), bytes);
        HmiEvent event{};
        assert(driver.pollEvent(event));
        assert(serial.received.empty());
        return event;
    }

    HmiEvent page(uint8_t id) { return receive({'#', 2, 0x50, id}); }

    HmiEvent contextualPage(uint8_t id) {
        return receive({'#', 6, 0x50, id, 0x78, 0x56, 0x34, 0x12});
    }

    void pumpCommand() {
        const uint32_t before = millis();
        const HmiEvent event = receive({'#', 3, 0x60, 9, 1});
        assert(event.type == HmiEventType::Command);
        assert(event.command == HmiCommandId::HomeFiltrationToggle);
        assert(millis() == before);
    }
};

void test_home_after_explicit_menu_exit()
{
    Fixture f;
    assert(f.receive({0x66, 0, 0xFF, 0xFF, 0xFF}).type == HmiEventType::Home);
    f.pumpCommand();

    for (unsigned cycle = 0; cycle < 3; ++cycle) {
        assert(f.page(10).type == HmiEventType::ConfigEnter);
        // bHome release and the page's unload event both announce the exit.
        for (unsigned exit = 0; exit < 2; ++exit) {
            const HmiEvent event = f.receive({'#', 2, 0x51, 6});
            assert(event.type == HmiEventType::ConfigExit);
            assert(event.pageId == 0xFFU);
        }
        const HmiEvent home = f.page(0);
        assert(home.type == HmiEventType::Home);
        assert(home.pageId == 0U);
        assert(f.driver.isHomePage());
        assert(!f.driver.isConfigPage());
        f.pumpCommand();
    }
}

void test_page_reports_preserve_navigation_types()
{
    Fixture f;
    assert(f.page(10).type == HmiEventType::ConfigEnter);
    const HmiEvent exit = f.page(0);
    assert(exit.type == HmiEventType::ConfigExit);
    assert(exit.pageId == 0U);
    assert(f.driver.isHomePage());

    const HmiEvent keyboard = f.page(12);
    assert(keyboard.type == HmiEventType::Page);
    assert(keyboard.pageId == 12U);
    assert(f.page(0).type == HmiEventType::Home);

    // A duplicate report does not manufacture another navigation event.
    f.serial.received = {'#', 2, 0x50, 0};
    HmiEvent event{};
    assert(!f.driver.pollEvent(event));
}

void test_context_is_restored_only_on_menu_pages()
{
    Fixture f;
    for (uint8_t page : {10, 2, 11, 3}) {
        // Context also resumes a menu that is already the current page.
        assert(f.page(page).type == HmiEventType::ConfigEnter);
        const HmiEvent resume = f.contextualPage(page);
        assert(resume.type == HmiEventType::ConfigEnter);
        assert(resume.pageId == page);
        assert(resume.contextRef == 0x12345678U);
        const HmiEvent exit = f.page(0);
        assert(exit.type == HmiEventType::ConfigExit);
        assert(exit.pageId == 0U);
    }
    const HmiEvent other = f.contextualPage(12);
    assert(other.type == HmiEventType::Page);
    assert(other.contextRef == 0U);
    const HmiEvent home = f.contextualPage(1);
    assert(home.type == HmiEventType::Home);
    assert(home.contextRef == 0U);
}

void test_native_and_custom_reports_agree()
{
    Fixture f;
    assert(f.receive({0x66, 0, 0xFF, 0xFF, 0xFF}).type == HmiEventType::Home);
    assert(f.page(2).type == HmiEventType::ConfigEnter);
    const HmiEvent exit = f.receive({0x66, 1, 0xFF, 0xFF, 0xFF});
    assert(exit.type == HmiEventType::ConfigExit);
    assert(exit.pageId == 1U);
    assert(f.page(12).type == HmiEventType::Page);
    assert(f.page(1).type == HmiEventType::Home);
}

void test_ota_restores_home_by_name_and_other_pages_by_id()
{
    Fixture f;
    // At boot the page report may still be unknown, and the old Home
    // numeric fallback was 0 (globals on the 7.0.0 HMIs).
    assert(f.driver.showFirmwareUpdateScreen(false));
    assert(f.sent("page 0"));  // Dedicated nonanimated OTA status page.
    // The overlay owns UART drawing until the firmware has been committed:
    // startup recovery must not overwrite the warning mid-Flash.
    assert(!f.driver.requestHomePage());
    f.serial.transmitted.clear();
    assert(f.driver.restoreFirmwareUpdateScreen());
    assert(f.sent("page pageHome"));
    assert(!f.sent("page 0"));
    // Simulate an ESP32 reboot whose first page command was lost. Reissuing
    // the symbolic Home command is safe; the real 7.0.0 pageHome.load sends
    // an explicit HomeSyncRequest, unlike a misleading native page-0 report.
    f.serial.transmitted.clear();
    assert(f.driver.requestHomePage());
    assert(f.sent("page pageHome"));
    const HmiEvent sync = f.receive({'#', 3, 0x60, 3, 0});
    assert(sync.type == HmiEventType::Command);
    assert(sync.command == HmiCommandId::HomeSyncRequest);

    // Recognized page 1 (the actual 7.0.0 Home) must also restore by name.
    assert(f.page(1).type == HmiEventType::Home);
    f.serial.transmitted.clear();
    assert(f.driver.showFirmwareUpdateScreen(false));
    f.serial.transmitted.clear();
    assert(f.driver.restoreFirmwareUpdateScreen());
    assert(f.sent("page pageHome"));

    // The HMI sends logical page ID 10 for Config, but its physical Nextion
    // number is model/order-dependent. Always restore by symbolic name.
    assert(f.page(10).type == HmiEventType::ConfigEnter);
    f.serial.transmitted.clear();
    assert(f.driver.showFirmwareUpdateScreen(false));
    f.serial.transmitted.clear();
    assert(f.driver.restoreFirmwareUpdateScreen());
    assert(f.sent("page pageCfgMenu"));
    assert(!f.sent("page 10"));
    assert(!f.sent("page pageHome"));

    // Logical 11 is the alarm page, not necessarily physical page 11.
    (void)f.page(11);
    f.serial.transmitted.clear();
    assert(f.driver.showFirmwareUpdateScreen(false));
    f.serial.transmitted.clear();
    assert(f.driver.restoreFirmwareUpdateScreen());
    assert(f.sent("page pageAlarms"));
    assert(!f.sent("page 11"));

    // Unknown/transient page IDs fall back to visible Home, never globals.
    (void)f.page(12);
    f.serial.transmitted.clear();
    assert(f.driver.showFirmwareUpdateScreen(false));
    f.serial.transmitted.clear();
    assert(f.driver.restoreFirmwareUpdateScreen());
    assert(f.sent("page pageHome"));
    assert(!f.sent("page 12"));
}

void test_scrollbar_capability_and_legacy_navigation()
{
    struct Case { const char* model; const char* version; bool probe; bool scrollbar; };
    const Case cases[] = {
        {"NX4832K035_011", "7.0.0", false, false},
        {"NX8048P050_011", "6.0.0", false, false},
        {"NX8048P070_011", "6.0.0", false, false},
        {"NX8048P050_011", "7.0.0", true, false},
        {"NX8048P070_011", "7.0.0", true, false},
        {"NX8048P050_011", "7.0.0", true, true},
        {"NX8048P070_011", "7.0.0", true, true},
    };
    for (const auto& c : cases) {
        Fixture f(c.model, c.version, c.scrollbar);
        assert(f.driver.hasDisplayIdentity());
        assert(f.driver.hasDisplayVersion());
        assert(f.page(10).type == HmiEventType::ConfigEnter);
        assert(f.driver.showConfigLoading("Configuration"));
        ConfigMenuView view{};
        view.pageCount = 3;
        view.pageIndex = 0;
        view.canBack = true;
        view.canValidate = true;
        testNowMs += 200;
        assert(f.driver.renderConfigMenu(view));
        assert(f.sent("get pTrack.pic") == c.probe);
        assert(f.sent("click mDrawScroll,0") == c.scrollbar);
        assert(f.sent("vis bR0,") != c.scrollbar);
        assert(f.sent("tsw bPrev,0"));
        assert(f.sent("tsw bNext,1"));
        assert(f.sent("tsw bBack,1"));
        assert(f.sent("tsw bValid,1"));

        f.serial.transmitted.clear();
        view.pageIndex = 2;
        view.canBack = false;
        view.canValidate = false;
        testNowMs += 200;
        assert(f.driver.renderConfigMenu(view));
        assert(!f.sent("get pTrack.pic")); // once per identity/version session
        assert(f.sent("click mDrawScroll,0") == c.scrollbar);
        assert(f.sent("tsw bPrev,1"));
        assert(f.sent("tsw bNext,0"));
        assert(f.sent("tsw bBack,0"));
        assert(f.sent("tsw bValid,0"));
        if (c.scrollbar) {
            const std::string bytes(f.serial.transmitted.begin(), f.serial.transmitted.end());
            assert(bytes.find("nPages.val=3") < bytes.find("click mDrawScroll,0"));
            assert(bytes.find("tsw bNext,0") < bytes.find("click mDrawScroll,0"));
        }

        (void)f.page(11);
        assert(f.driver.isAlarmPage());
        f.serial.transmitted.clear();
        testNowMs += 200;
        assert(f.driver.renderConfigMenu(view));
        assert(!f.sent("get pTrack.pic"));
        assert(!f.sent("click mDrawScroll,0"));
        assert(f.sent("vis bR0,"));
    }
}

int main()
{
    test_scrollbar_capability_and_legacy_navigation();
    test_ota_restores_home_by_name_and_other_pages_by_id();
    test_home_after_explicit_menu_exit();
    test_page_reports_preserve_navigation_types();
    test_context_is_restored_only_on_menu_pages();
    test_native_and_custom_reports_agree();
}
