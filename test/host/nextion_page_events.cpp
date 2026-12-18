#include "../../shared/hmi/HmiCalibrationProtocol.h"
#include "../../shared/hmi/HmiForceProtocol.h"
#include "Modules/HMIModule/Drivers/NextionDriver.h"

#include <cassert>
#include <algorithm>
#include <initializer_list>
#include <string>

uint32_t testNowMs = 0;

struct Fixture {
    HardwareSerial serial;
    NextionDriver driver;

    Fixture() {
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

void test_config_pagination_and_alarm_controls()
{
    Fixture f;
    ConfigMenuView view{};
    view.pageCount = 3;
    assert(f.page(10).type == HmiEventType::ConfigEnter);
    assert(f.driver.showConfigLoading("Configuration"));
    for (uint8_t page = 0; page < view.pageCount; ++page) {
        view.pageIndex = page;
        testNowMs += 200;
        f.serial.transmitted.clear();
        assert(f.driver.renderConfigMenu(view));
        const std::string pageCommand = "nPage.val=" + std::to_string(page + 1);
        assert(f.sent(pageCommand.c_str()));
        assert(f.sent("nPages.val=3"));
        assert(f.sent(page > 0 ? "tsw bPrev,1" : "tsw bPrev,0"));
        assert(f.sent(page + 1 < view.pageCount ? "tsw bNext,1" : "tsw bNext,0"));
        assert(!f.sent("click mDrawScroll,0")); // absent on the canonical HMI
    }
    (void)f.page(11);
    assert(f.driver.isAlarmPage());
    testNowMs += 200;
    f.serial.transmitted.clear();
    assert(f.driver.renderConfigMenu(view));
    for (const char* command : {"vis bBack,", "vis bValid,", "tsw bBack,", "tsw bValid,"})
        assert(!f.sent(command));
}

void test_heater_action()
{
    Fixture f;
    const HmiEvent event = f.receive({'#', 3, 0x60, 0x11, 1});
    assert(event.type == HmiEventType::Command);
    assert(event.command == HmiCommandId::HomeHeaterToggle);
    assert(f.receive({'#', 3, 0x60, 0x13, 1}).command == HmiCommandId::HomeFillingToggle);
    const auto status = f.receive({'#', 3, 0x60, 0x14, 0xFF});
    assert(status.command == HmiCommandId::HomeForceStatus && status.value == 0xFF);
    const auto force = f.receive({'#', 3, 0x60, 0x15, 11});
    assert(force.command == HmiCommandId::HomeForceRequest && force.value == 11);
    uint8_t role = 0; uint32_t duration = 0;
    assert(HmiForceProtocol::decode(force.value, role, duration) && role == HmiForceProtocol::Ph && duration == 300);
    const auto stop = f.receive({'#', 3, 0x60, 0x15, HmiForceProtocol::Stop | 11});
    assert(stop.command == HmiCommandId::HomeForceRequest && (stop.value & HmiForceProtocol::Stop));
    assert(HmiForceProtocol::decode(stop.value, role, duration) && role == HmiForceProtocol::Ph && duration == 300);
    assert(!HmiForceProtocol::decode(HmiForceProtocol::Stop, role, duration));
    assert(!HmiForceProtocol::decode(7, role, duration));
    assert(!HmiForceProtocol::decode(255, role, duration));
    const auto capability = f.receive({'#', 3, 0x60, 0x12, 1});
    assert(capability.command == HmiCommandId::HomeAnimCapabilities && capability.value == 1);
}

void test_calibration_page()
{
    Fixture f;
    assert(f.page(10).type == HmiEventType::ConfigEnter);
    // Opened from the configuration menu: never mistaken for the alarm page.
    const HmiEvent exit = f.page(HmiCalibrationProtocol::Page);
    assert(exit.type == HmiEventType::ConfigExit && exit.pageId == HmiCalibrationProtocol::Page);
    assert(!f.driver.isConfigPage() && !f.driver.isAlarmPage() && !f.driver.isHomePage());
    assert(NextionHomeSkin::logicalPageFromNativeReport(11, true, 0) == HmiCalibrationProtocol::Page);
    assert(NextionHomeSkin::logicalPageFromNativeReport(11, false, 0) == 11);

    const auto status = f.receive({'#', 3, 0x60, 0x16, 4});
    assert(status.command == HmiCommandId::CalibrationStatus && status.value == 4);
    const auto measure = f.receive({'#', 3, 0x60, 0x17, 8});
    assert(measure.command == HmiCommandId::CalibrationRequest && measure.value == 8 && !measure.text[0]);
    // Exact bytes emitted by the native page for reference "7,00" of point 1.
    const auto reference = f.receive({'#', 7, 0x60, 0x17, 0x20, '7', ',', '0', '0'});
    uint8_t operation = 0, sensor = 0;
    assert(HmiCalibrationProtocol::decode(reference.value, operation, sensor));
    assert(operation == HmiCalibrationProtocol::Reference1 && sensor == HmiCalibrationProtocol::Ph);
    assert(std::string(reference.text) == "7,00");

    f.serial.transmitted.clear();
    assert(f.driver.publishHomeText(HmiHomeTextField::CalibrationState, "00102"));
    assert(f.sent("pageCalib.vaState.txt=\"00102\""));
    assert(f.driver.publishHomeText(HmiHomeTextField::CalibrationReference2, "4,01"));
    assert(f.sent("pageCalib.bR2.txt=\"4,01\""));
    assert(f.page(10).type == HmiEventType::ConfigEnter);
}

int main()
{
    test_calibration_page();
    test_heater_action();
    test_config_pagination_and_alarm_controls();
    test_ota_restores_home_by_name_and_other_pages_by_id();
    test_home_after_explicit_menu_exit();
    test_page_reports_preserve_navigation_types();
    test_context_is_restored_only_on_menu_pages();
    test_native_and_custom_reports_agree();
}
