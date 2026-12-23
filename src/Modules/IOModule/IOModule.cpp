/**
 * @file IOModule.cpp
 * @brief Implementation file.
 */

#include "Core/Values/ValueFormat.h"
#include "Core/Values/SerialEquipmentValues.h"
#include "IOModule.h"
#include "Core/Values/InternalAnalogSources.h"
#include "IOConfigDescriptorStorage.h"
#include "Core/SpiRamJsonDocument.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::IOModule)
#include "Core/ModuleLog.h"
#include "Domain/Pool/PoolIds.h"
#include "Modules/IOModule/IOBus/OneWireBus.h"
#include "Modules/IOModule/IORuntime.h"
#include <Arduino.h>
#include <Preferences.h>
#include <esp_rom_sys.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <limits.h>
#include <new>
#include <stdlib.h>
#include <string.h>

IOModule::IOModule()
    : rs485Serial_(1), rs485Bus_(rs485Serial_), modbusMaster_(rs485Bus_)
{
}

IOModule::IOModule(const BoardSpec& board)
    : rs485Serial_(boardFindUart(board, "rs485")
                       ? boardFindUart(board, "rs485")->uartIndex
                       : 1U),
      rs485Bus_(rs485Serial_),
      modbusMaster_(rs485Bus_)
{
    applyBoardDefaults_(board);
}

void IOModule::applyBoardDefaults_(const BoardSpec& board)
{
    boardProfileName_ = board.name ? board.name : "unknown";
    rs485UartSpec_ = boardFindUart(board, "rs485");
    const I2cBusSpec* ioBus = boardFindI2cBus(board, "io");
    if (!ioBus) return;
    boardDefaultI2cSda_ = ioBus->sdaPin;
    boardDefaultI2cScl_ = ioBus->sclPin;
    cfgData_.i2cSda = boardDefaultI2cSda_;
    cfgData_.i2cScl = boardDefaultI2cScl_;
}

void IOModule::logI2cConfigTrace_(const char* stage) const
{
    const char* sdaKeyActive = i2cSdaVar_.nvsKey ? i2cSdaVar_.nvsKey : "(null)";
    const char* sclKeyActive = i2cSclVar_.nvsKey ? i2cSclVar_.nvsKey : "(null)";

    Preferences prefs;
    bool opened = prefs.begin(NvsKeys::StorageNamespace, true);

    bool activeSdaExists = false;
    bool activeSclExists = false;
    bool legacySdaExists = false;
    bool legacySclExists = false;
    int activeSdaStored = 0;
    int activeSclStored = 0;
    int legacySdaStored = 0;
    int legacySclStored = 0;

    if (opened) {
        activeSdaExists = prefs.isKey(sdaKeyActive);
        activeSclExists = prefs.isKey(sclKeyActive);
        legacySdaExists = prefs.isKey(NvsKeys::Io::IO_SDA);
        legacySclExists = prefs.isKey(NvsKeys::Io::IO_SCL);
        activeSdaStored = prefs.getInt(sdaKeyActive, 0);
        activeSclStored = prefs.getInt(sclKeyActive, 0);
        legacySdaStored = prefs.getInt(NvsKeys::Io::IO_SDA, 0);
        legacySclStored = prefs.getInt(NvsKeys::Io::IO_SCL, 0);
        prefs.end();
    }

    const bool sdaValid = (cfgData_.i2cSda >= 0) && digitalPinIsValid((uint8_t)cfgData_.i2cSda);
    const bool sclValid = (cfgData_.i2cScl >= 0) && digitalPinIsValid((uint8_t)cfgData_.i2cScl);
    LOGI("io.i2c trace stage=%s board=%s defaults=(%ld,%ld) active_keys=(%s,%s) cfg=(%ld,%ld) valid=(%s,%s)",
         stage ? stage : "?",
         boardProfileName_ ? boardProfileName_ : "unknown",
         (long)boardDefaultI2cSda_,
         (long)boardDefaultI2cScl_,
         sdaKeyActive,
         sclKeyActive,
         (long)cfgData_.i2cSda,
         (long)cfgData_.i2cScl,
         sdaValid ? "true" : "false",
         sclValid ? "true" : "false");
    LOGI("io.i2c nvs ns=%s opened=%s active=(sda:%s/%d scl:%s/%d) legacy=(sda:%s/%d scl:%s/%d)",
         NvsKeys::StorageNamespace,
         opened ? "true" : "false",
         activeSdaExists ? "present" : "absent",
         activeSdaStored,
         activeSclExists ? "present" : "absent",
         activeSclStored,
         legacySdaExists ? "present" : "absent",
         legacySdaStored,
         legacySclExists ? "present" : "absent",
         legacySclStored);
}

namespace {
static constexpr uint8_t kIoCfgProducerId = 47;
// Numeric presentation only: the raw frequency and flow stay unrounded in ValueRegistry.
static constexpr int8_t kPulseRateDisplayPrecision = 2;
static constexpr uint8_t kCfgBranchIo = 1;
static constexpr uint8_t kCfgBranchIoDebug = 2;
static constexpr uint8_t kCfgBranchIoA0 = 3;
static constexpr uint8_t kCfgBranchIoA1 = 4;
static constexpr uint8_t kCfgBranchIoA2 = 5;
static constexpr uint8_t kCfgBranchIoA3 = 6;
static constexpr uint8_t kCfgBranchIoA4 = 7;
static constexpr uint8_t kCfgBranchIoA5 = 8;
static constexpr uint8_t kCfgBranchIoA6 = 33;
static constexpr uint8_t kCfgBranchIoA7 = 34;
static constexpr uint8_t kCfgBranchIoA8 = 35;
static constexpr uint8_t kCfgBranchIoA9 = 36;
static constexpr uint8_t kCfgBranchIoA10 = 37;
static constexpr uint8_t kCfgBranchIoA11 = 38;
static constexpr uint8_t kCfgBranchIoA12 = 39;
static constexpr uint8_t kCfgBranchIoA13 = 40;
static constexpr uint8_t kCfgBranchIoA14 = 41;
static constexpr uint8_t kCfgBranchIoA15 = 42;
static constexpr uint8_t kCfgBranchIoA16 = 57;
static constexpr uint8_t kCfgBranchIoA17 = 58;
static constexpr uint8_t kCfgBranchIoA18 = 59;
static constexpr uint8_t kCfgBranchIoA19 = 60;
static constexpr uint8_t kCfgBranchIoA20 = 61;
static constexpr uint8_t kCfgBranchIoA21 = 62;
static constexpr uint8_t kCfgBranchIoA22 = 63;
static constexpr uint8_t kCfgBranchIoA23 = 64;
static constexpr uint8_t kCfgBranchIoA24 = 65;
static constexpr uint8_t kCfgBranchIoA25 = 66;
static constexpr uint8_t kCfgBranchIoA26 = 67;
static constexpr uint8_t kCfgBranchIoA27 = 68;
static constexpr uint8_t kCfgBranchIoA28 = 69;
static constexpr uint8_t kCfgBranchIoA29 = 70;
static constexpr uint8_t kCfgBranchIoA30 = 71;
static constexpr uint8_t kCfgBranchIoA31 = 72;
static constexpr uint8_t kCfgBranchIoD0 = 9;
static constexpr uint8_t kCfgBranchIoD1 = 10;
static constexpr uint8_t kCfgBranchIoD2 = 11;
static constexpr uint8_t kCfgBranchIoD3 = 12;
static constexpr uint8_t kCfgBranchIoD4 = 13;
static constexpr uint8_t kCfgBranchIoD5 = 14;
static constexpr uint8_t kCfgBranchIoD6 = 15;
static constexpr uint8_t kCfgBranchIoD7 = 16;
static constexpr uint8_t kCfgBranchIoD8 = 49;
static constexpr uint8_t kCfgBranchIoD9 = 50;
static constexpr uint8_t kCfgBranchIoD10 = 51;
static constexpr uint8_t kCfgBranchIoD11 = 52;
static constexpr uint8_t kCfgBranchIoD12 = 53;
static constexpr uint8_t kCfgBranchIoD13 = 54;
static constexpr uint8_t kCfgBranchIoD14 = 55;
static constexpr uint8_t kCfgBranchIoD15 = 56;
static constexpr uint8_t kCfgBranchIoD16 = 85;
static constexpr uint8_t kCfgBranchIoD17 = 86;
static constexpr uint8_t kCfgBranchIoD18 = 87;
static constexpr uint8_t kCfgBranchIoD19 = 88;
static constexpr uint8_t kCfgBranchIoD20 = 89;
static constexpr uint8_t kCfgBranchIoD21 = 90;
static constexpr uint8_t kCfgBranchIoD22 = 91;
static constexpr uint8_t kCfgBranchIoD23 = 92;

static constexpr uint8_t kCfgBranchIoI0 = 17;
static constexpr uint8_t kCfgBranchIoI1 = 18;
static constexpr uint8_t kCfgBranchIoI2 = 19;
static constexpr uint8_t kCfgBranchIoI3 = 20;
static constexpr uint8_t kCfgBranchIoI4 = 21;
static constexpr uint8_t kCfgBranchIoI5 = 44;
static constexpr uint8_t kCfgBranchIoI6 = 45;
static constexpr uint8_t kCfgBranchIoI7 = 46;
static constexpr uint8_t kCfgBranchIoI8 = 73;
static constexpr uint8_t kCfgBranchIoI9 = 74;
static constexpr uint8_t kCfgBranchIoI10 = 75;
static constexpr uint8_t kCfgBranchIoI11 = 76;
static constexpr uint8_t kCfgBranchIoI12 = 77;
static constexpr uint8_t kCfgBranchIoI13 = 78;
static constexpr uint8_t kCfgBranchIoI14 = 79;
static constexpr uint8_t kCfgBranchIoI15 = 80;
static constexpr uint8_t kCfgBranchIoExp0 = 81;
static constexpr uint8_t kCfgBranchIoExp1 = 82;
static constexpr uint8_t kCfgBranchIoExp2 = 83;
static constexpr uint8_t kCfgBranchIoExp3 = 84;
static constexpr uint8_t kCfgBranchIoBus = 22;
static constexpr uint8_t kCfgBranchIoDs18b20 = 23;
static constexpr uint8_t kCfgBranchIoGpio = 24;
static constexpr uint8_t kCfgBranchIoAds1115 = 25;
static constexpr uint8_t kCfgBranchIoAdsInt = 26;
static constexpr uint8_t kCfgBranchIoAdsExt = 27;
static constexpr uint8_t kCfgBranchIoSht40 = 29;
static constexpr uint8_t kCfgBranchIoBmp280 = 30;
static constexpr uint8_t kCfgBranchIoBme680 = 31;
static constexpr uint8_t kCfgBranchIoIna226 = 32;
static constexpr PhysicalPortId kLegacyDisconnectedBindingPort = 65535U;

static constexpr uint8_t analogCfgBranch_(uint8_t idx)
{
    return (idx == 0U) ? kCfgBranchIoA0 :
           (idx == 1U) ? kCfgBranchIoA1 :
           (idx == 2U) ? kCfgBranchIoA2 :
           (idx == 3U) ? kCfgBranchIoA3 :
           (idx == 4U) ? kCfgBranchIoA4 :
           (idx == 5U) ? kCfgBranchIoA5 :
           (idx == 6U) ? kCfgBranchIoA6 :
           (idx == 7U) ? kCfgBranchIoA7 :
           (idx == 8U) ? kCfgBranchIoA8 :
           (idx == 9U) ? kCfgBranchIoA9 :
           (idx == 10U) ? kCfgBranchIoA10 :
           (idx == 11U) ? kCfgBranchIoA11 :
           (idx == 12U) ? kCfgBranchIoA12 :
           (idx == 13U) ? kCfgBranchIoA13 :
           (idx == 14U) ? kCfgBranchIoA14 :
           (idx == 15U) ? kCfgBranchIoA15 :
           (idx == 16U) ? kCfgBranchIoA16 :
           (idx == 17U) ? kCfgBranchIoA17 :
           (idx == 18U) ? kCfgBranchIoA18 :
           (idx == 19U) ? kCfgBranchIoA19 :
           (idx == 20U) ? kCfgBranchIoA20 :
           (idx == 21U) ? kCfgBranchIoA21 :
           (idx == 22U) ? kCfgBranchIoA22 :
           (idx == 23U) ? kCfgBranchIoA23 :
           (idx == 24U) ? kCfgBranchIoA24 :
           (idx == 25U) ? kCfgBranchIoA25 :
           (idx == 26U) ? kCfgBranchIoA26 :
           (idx == 27U) ? kCfgBranchIoA27 :
           (idx == 28U) ? kCfgBranchIoA28 :
           (idx == 29U) ? kCfgBranchIoA29 :
           (idx == 30U) ? kCfgBranchIoA30 :
           (idx == 31U) ? kCfgBranchIoA31 :
                           ConfigBranchRef::UnknownLocalBranch;
}

static constexpr uint8_t digitalInputCfgBranch_(uint8_t idx)
{
    return (idx == 0U) ? kCfgBranchIoI0 :
           (idx == 1U) ? kCfgBranchIoI1 :
           (idx == 2U) ? kCfgBranchIoI2 :
           (idx == 3U) ? kCfgBranchIoI3 :
           (idx == 4U) ? kCfgBranchIoI4 :
           (idx == 5U) ? kCfgBranchIoI5 :
           (idx == 6U) ? kCfgBranchIoI6 :
           (idx == 7U) ? kCfgBranchIoI7 :
           (idx == 8U) ? kCfgBranchIoI8 :
           (idx == 9U) ? kCfgBranchIoI9 :
           (idx == 10U) ? kCfgBranchIoI10 :
           (idx == 11U) ? kCfgBranchIoI11 :
           (idx == 12U) ? kCfgBranchIoI12 :
           (idx == 13U) ? kCfgBranchIoI13 :
           (idx == 14U) ? kCfgBranchIoI14 :
           (idx == 15U) ? kCfgBranchIoI15 :
                            ConfigBranchRef::UnknownLocalBranch;
}

static constexpr uint8_t digitalOutputCfgBranch_(uint8_t idx)
{
    return (idx == 0U) ? kCfgBranchIoD0 :
           (idx == 1U) ? kCfgBranchIoD1 :
           (idx == 2U) ? kCfgBranchIoD2 :
           (idx == 3U) ? kCfgBranchIoD3 :
           (idx == 4U) ? kCfgBranchIoD4 :
           (idx == 5U) ? kCfgBranchIoD5 :
           (idx == 6U) ? kCfgBranchIoD6 :
           (idx == 7U) ? kCfgBranchIoD7 :
           (idx == 8U) ? kCfgBranchIoD8 :
           (idx == 9U) ? kCfgBranchIoD9 :
           (idx == 10U) ? kCfgBranchIoD10 :
           (idx == 11U) ? kCfgBranchIoD11 :
           (idx == 12U) ? kCfgBranchIoD12 :
           (idx == 13U) ? kCfgBranchIoD13 :
           (idx == 14U) ? kCfgBranchIoD14 :
           (idx == 15U) ? kCfgBranchIoD15 :
           (idx == 16U) ? kCfgBranchIoD16 :
           (idx == 17U) ? kCfgBranchIoD17 :
           (idx == 18U) ? kCfgBranchIoD18 :
           (idx == 19U) ? kCfgBranchIoD19 :
           (idx == 20U) ? kCfgBranchIoD20 :
           (idx == 21U) ? kCfgBranchIoD21 :
           (idx == 22U) ? kCfgBranchIoD22 :
           (idx == 23U) ? kCfgBranchIoD23 :
                            ConfigBranchRef::UnknownLocalBranch;
}

PhysicalPortId normalizeConfiguredBindingPort(PhysicalPortId port)
{
    return (port == kLegacyDisconnectedBindingPort) ? IO_PORT_INVALID : port;
}

static void formatDs18Address_(const uint8_t addr[8], char* out, size_t outLen)
{
    if (!addr || !out || outLen == 0U) return;
    int pos = snprintf(out, outLen, "%02X", addr[0]);
    for (uint8_t i = 1; i < 8U && pos > 0 && (size_t)pos < outLen; ++i) {
        pos += snprintf(out + pos, outLen - (size_t)pos, ":%02X", addr[i]);
    }
}

#define FLOW_IO_ANALOG_ROUTE_ENTRY(ROUTE_ID, BRANCH_ID, SLOT_STR) \
    {ROUTE_ID, {(uint8_t)ConfigModuleId::Io, BRANCH_ID}, "io/input/a" SLOT_STR, "io/input/a" SLOT_STR, (uint8_t)MqttPublishPriority::Normal, nullptr}
#define FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(ROUTE_ID, BRANCH_ID, SLOT_STR) \
    {ROUTE_ID, {(uint8_t)ConfigModuleId::Io, BRANCH_ID}, "io/input/i" SLOT_STR, "io/input/i" SLOT_STR, (uint8_t)MqttPublishPriority::Normal, nullptr}
#define FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(ROUTE_ID, BRANCH_ID, SLOT_STR) \
    {ROUTE_ID, {(uint8_t)ConfigModuleId::Io, BRANCH_ID}, "io/output/d" SLOT_STR, "io/output/d" SLOT_STR, (uint8_t)MqttPublishPriority::Normal, nullptr}
static constexpr MqttConfigRouteProducer::Route kIoCfgRoutes[] = {
    {1, {(uint8_t)ConfigModuleId::Io, kCfgBranchIo}, "io", "io", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {2, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoDebug}, "io/debug", "io/debug", (uint8_t)MqttPublishPriority::Normal, nullptr},
    FLOW_IO_ANALOG_ROUTE_ENTRY(3, kCfgBranchIoA0, "00"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(4, kCfgBranchIoA1, "01"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(5, kCfgBranchIoA2, "02"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(6, kCfgBranchIoA3, "03"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(7, kCfgBranchIoA4, "04"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(8, kCfgBranchIoA5, "05"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(9, kCfgBranchIoD0, "00"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(10, kCfgBranchIoD1, "01"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(11, kCfgBranchIoD2, "02"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(12, kCfgBranchIoD3, "03"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(13, kCfgBranchIoD4, "04"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(14, kCfgBranchIoD5, "05"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(15, kCfgBranchIoD6, "06"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(16, kCfgBranchIoD7, "07"),
    {17, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI0}, "io/input/i00", "io/input/i00", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {18, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI1}, "io/input/i01", "io/input/i01", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {19, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI2}, "io/input/i02", "io/input/i02", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {20, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI3}, "io/input/i03", "io/input/i03", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {21, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI4}, "io/input/i04", "io/input/i04", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {44, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI5}, "io/input/i05", "io/input/i05", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {45, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI6}, "io/input/i06", "io/input/i06", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {46, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoI7}, "io/input/i07", "io/input/i07", (uint8_t)MqttPublishPriority::Normal, nullptr},
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(73, kCfgBranchIoI8, "08"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(74, kCfgBranchIoI9, "09"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(75, kCfgBranchIoI10, "10"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(76, kCfgBranchIoI11, "11"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(77, kCfgBranchIoI12, "12"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(78, kCfgBranchIoI13, "13"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(79, kCfgBranchIoI14, "14"),
    FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY(80, kCfgBranchIoI15, "15"),
    {22, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoBus}, "io/drivers/bus", "io/drivers/bus", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {23, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoDs18b20}, "io/drivers/ds18b20", "io/drivers/ds18b20", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {24, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoGpio}, "io/drivers/gpio", "io/drivers/gpio", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {25, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoAds1115}, "io/drivers/ads1115", "io/drivers/ads1115", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {26, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoAdsInt}, "io/drivers/ads1115_int", "io/drivers/ads1115_int", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {27, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoAdsExt}, "io/drivers/ads1115_ext", "io/drivers/ads1115_ext", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {29, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoSht40}, "io/drivers/sht40", "io/drivers/sht40", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {30, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoBmp280}, "io/drivers/bmp280", "io/drivers/bmp280", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {31, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoBme680}, "io/drivers/bme680", "io/drivers/bme680", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {32, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoIna226}, "io/drivers/ina226", "io/drivers/ina226", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {81, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoExp0}, "io/drivers/expander00", "io/drivers/expander00", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {82, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoExp1}, "io/drivers/expander01", "io/drivers/expander01", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {83, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoExp2}, "io/drivers/expander02", "io/drivers/expander02", (uint8_t)MqttPublishPriority::Normal, nullptr},
    {84, {(uint8_t)ConfigModuleId::Io, kCfgBranchIoExp3}, "io/drivers/expander03", "io/drivers/expander03", (uint8_t)MqttPublishPriority::Normal, nullptr},
    FLOW_IO_ANALOG_ROUTE_ENTRY(33, kCfgBranchIoA6, "06"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(34, kCfgBranchIoA7, "07"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(35, kCfgBranchIoA8, "08"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(36, kCfgBranchIoA9, "09"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(37, kCfgBranchIoA10, "10"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(38, kCfgBranchIoA11, "11"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(39, kCfgBranchIoA12, "12"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(40, kCfgBranchIoA13, "13"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(41, kCfgBranchIoA14, "14"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(42, kCfgBranchIoA15, "15"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(49, kCfgBranchIoD8, "08"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(50, kCfgBranchIoD9, "09"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(51, kCfgBranchIoD10, "10"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(52, kCfgBranchIoD11, "11"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(53, kCfgBranchIoD12, "12"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(54, kCfgBranchIoD13, "13"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(55, kCfgBranchIoD14, "14"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(56, kCfgBranchIoD15, "15"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(85, kCfgBranchIoD16, "16"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(86, kCfgBranchIoD17, "17"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(87, kCfgBranchIoD18, "18"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(88, kCfgBranchIoD19, "19"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(89, kCfgBranchIoD20, "20"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(90, kCfgBranchIoD21, "21"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(91, kCfgBranchIoD22, "22"),
    FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY(92, kCfgBranchIoD23, "23"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(57, kCfgBranchIoA16, "16"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(58, kCfgBranchIoA17, "17"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(59, kCfgBranchIoA18, "18"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(60, kCfgBranchIoA19, "19"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(61, kCfgBranchIoA20, "20"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(62, kCfgBranchIoA21, "21"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(63, kCfgBranchIoA22, "22"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(64, kCfgBranchIoA23, "23"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(65, kCfgBranchIoA24, "24"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(66, kCfgBranchIoA25, "25"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(67, kCfgBranchIoA26, "26"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(68, kCfgBranchIoA27, "27"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(69, kCfgBranchIoA28, "28"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(70, kCfgBranchIoA29, "29"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(71, kCfgBranchIoA30, "30"),
    FLOW_IO_ANALOG_ROUTE_ENTRY(72, kCfgBranchIoA31, "31"),
};
#undef FLOW_IO_ANALOG_ROUTE_ENTRY
#undef FLOW_IO_DIGITAL_INPUT_ROUTE_ENTRY
#undef FLOW_IO_DIGITAL_OUTPUT_ROUTE_ENTRY
static_assert((sizeof(kIoCfgRoutes) / sizeof(kIoCfgRoutes[0])) <= MqttConfigRouteProducer::MaxRoutes,
              "IOModule config routes exceed MqttConfigRouteProducer capacity");
}

static const char* ioEdgeModeLabelLocal(uint8_t edgeMode)
{
    switch (edgeMode) {
        case IO_EDGE_FALLING: return "falling";
        case IO_EDGE_BOTH: return "both";
        case IO_EDGE_RISING:
        default:
            return "rising";
    }
}

static int32_t counterDebounceConfigFromUsLocal(uint32_t value)
{
    if (value > (uint32_t)INT32_MAX) return INT32_MAX;
    return (int32_t)value;
}

static uint32_t counterDebounceUsFromConfigLocal(int32_t value)
{
    return (value <= 0) ? 0U : (uint32_t)value;
}

template <typename T>
T* allocPsramArray_(size_t count)
{
    void* mem = heap_caps_malloc(sizeof(T) * count, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_malloc(sizeof(T) * count, MALLOC_CAP_8BIT);
    if (!mem) return nullptr;

    T* out = static_cast<T*>(mem);
    for (size_t i = 0; i < count; ++i) {
        new (&out[i]) T();
    }
    return out;
}

void* allocPsramBytes_(size_t bytes)
{
    void* mem = heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_calloc(1, bytes, MALLOC_CAP_8BIT);
    return mem;
}

void IOModule::setOneWireBuses(OneWireBus* water, OneWireBus* air)
{
    oneWireWater_ = water;
    oneWireAir_ = air;
}

void IOModule::setBindingPorts(const IOBindingPortSpec* ports, uint8_t count)
{
    bindingPorts_ = ports;
    bindingPortCount_ = count;
}

void IOModule::setExpanders(const IOExpanderSpec* expanders, uint8_t count)
{
    expanders_ = expanders;
    expanderCount_ = count;
    for (uint8_t i = 0; i < IO_MAX_EXPANDERS; ++i) {
        expanderCfg_[i] = IOExpanderConfig{};
        runtimeExpanders_[i] = RuntimeExpander{};
    }
    if (!expanders_) return;
    for (uint8_t i = 0; i < count; ++i) {
        const IOExpanderSpec& spec = expanders[i];
        if (spec.expanderId >= IO_MAX_EXPANDERS) continue;
        expanderCfg_[spec.expanderId].enabled = spec.enabled;
        expanderCfg_[spec.expanderId].address = spec.address;
        expanderCfg_[spec.expanderId].maskDefault = spec.maskDefault;
        runtimeExpanders_[spec.expanderId].spec = &spec;
    }
}

bool IOModule::ensureConfigDescriptorStorage_()
{
    if (configDescriptors_) return true;

    const size_t internalBefore = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psramBefore = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void* mem = heap_caps_malloc(
        sizeof(IOConfigDescriptorStorage),
        MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT
    );
    bool psramBacked = (mem != nullptr);
#if !defined(BOARD_HAS_PSRAM)
    // Profiles without PSRAM retain a compatibility fallback. PSRAM-equipped
    // targets deliberately fail instead of silently consuming internal RAM.
    if (!mem) {
        mem = heap_caps_malloc(sizeof(IOConfigDescriptorStorage), MALLOC_CAP_8BIT);
    }
#endif
    if (!mem) {
        LOGE("I/O config descriptor allocation failed bytes=%u memory=psram",
             (unsigned)sizeof(IOConfigDescriptorStorage));
        return false;
    }

    configDescriptors_ = new (mem) IOConfigDescriptorStorage(analogCfg_, digitalInCfg_, digitalCfg_);
    const size_t internalAfter = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t psramAfter = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    LOGI("I/O config descriptors ready slots=%u/%u/%u bytes=%u memory=%s heap_delta internal=%ld psram=%ld",
         (unsigned)ANALOG_CFG_SLOTS,
         (unsigned)DIGITAL_INPUT_CFG_SLOTS,
         (unsigned)DIGITAL_CFG_SLOTS,
         (unsigned)sizeof(IOConfigDescriptorStorage),
         psramBacked ? "psram" : "internal",
         (long)internalAfter - (long)internalBefore,
         (long)psramAfter - (long)psramBefore
    );
    return true;
}

bool IOModule::ensureScalableStorage_()
{
    if (analogSlots_ && digitalSlots_ && digitalSensorEndpointPool_ &&
        digitalActuatorEndpointPool_ && gpioDriverPool_) {
        return true;
    }

    if (!analogSlots_) analogSlots_ = allocPsramArray_<AnalogSlot>(MAX_ANALOG_ENDPOINTS);
    if (!digitalSlots_) digitalSlots_ = allocPsramArray_<DigitalSlot>(MAX_DIGITAL_SLOTS);
    if (!digitalSensorEndpointPool_) {
        digitalSensorEndpointPool_ = static_cast<uint8_t (*)[sizeof(DigitalSensorEndpoint)]>(
            allocPsramBytes_(MAX_DIGITAL_INPUTS * sizeof(DigitalSensorEndpoint))
        );
    }
    if (!digitalActuatorEndpointPool_) {
        digitalActuatorEndpointPool_ = static_cast<uint8_t (*)[sizeof(DigitalActuatorEndpoint)]>(
            allocPsramBytes_(MAX_DIGITAL_OUTPUTS * sizeof(DigitalActuatorEndpoint))
        );
    }
    if (!gpioDriverPool_) {
        gpioDriverPool_ = static_cast<uint8_t (*)[sizeof(GpioDriver)]>(
            allocPsramBytes_(MAX_DIGITAL_SLOTS * sizeof(GpioDriver))
        );
    }

    const bool ok = analogSlots_ && digitalSlots_ && digitalSensorEndpointPool_ &&
                    digitalActuatorEndpointPool_ && gpioDriverPool_;
    if (ok) {
        LOGI("I/O scalable storage ready analog=%u digital_slots=%u digital_in=%u digital_out=%u",
             (unsigned)MAX_ANALOG_ENDPOINTS,
             (unsigned)MAX_DIGITAL_SLOTS,
             (unsigned)MAX_DIGITAL_INPUTS,
             (unsigned)MAX_DIGITAL_OUTPUTS);
    } else {
        LOGE("I/O scalable storage allocation failed");
    }
    return ok;
}

bool IOModule::ensureLastCycleState_()
{
    if (lastCycle_) return true;
    lastCycle_ = static_cast<IoCycleInfo*>(
        heap_caps_calloc(1, sizeof(IoCycleInfo), MALLOC_CAP_8BIT)
    );
    return lastCycle_ != nullptr;
}

bool IOModule::ensureAnalogPrecisionState_()
{
    if (analogPrecisionLast_) return true;
    analogPrecisionLast_ = static_cast<int32_t*>(
        heap_caps_calloc(ANALOG_CFG_SLOTS, sizeof(int32_t), MALLOC_CAP_8BIT)
    );
    return analogPrecisionLast_ != nullptr;
}

bool IOModule::defineAnalogInput(const IOAnalogDefinition& def)
{
    if (!ensureScalableStorage_()) return false;
    if (def.id[0] == '\0') return false;
    if (def.ioId == IO_ID_INVALID) return false;
    if (def.ioId < IO_ID_AI_BASE || def.ioId >= IO_ID_AI_MAX) return false;

    const uint8_t analogIdx = (uint8_t)(def.ioId - IO_ID_AI_BASE);
    if (analogSlots_[analogIdx].used) return false;

    AnalogSlot& slot = analogSlots_[analogIdx];
    slot.used = true;
    slot.ioId = def.ioId;
    slot.def = def;
    slot.def.ioId = slot.ioId;

    if (analogIdx < ANALOG_CFG_SLOTS) {
        strncpy(analogCfg_[analogIdx].name, def.id, sizeof(analogCfg_[analogIdx].name) - 1);
        analogCfg_[analogIdx].name[sizeof(analogCfg_[analogIdx].name) - 1] = '\0';
        analogCfg_[analogIdx].binding = def.binding;
        analogCfg_[analogIdx].c0 = def.c0;
        analogCfg_[analogIdx].c1 = def.c1;
        analogCfg_[analogIdx].secondaryC0 = def.secondaryC0;
        analogCfg_[analogIdx].secondaryC1 = def.secondaryC1;
        analogCfg_[analogIdx].precision = def.precision;
        setValueUnit(analogCfg_[analogIdx].unit, def.unit);
    }

    return true;
}

bool IOModule::applyAnalogInputDefaults(const IOAnalogDefinition& def)
{
    if (!ensureScalableStorage_()) return false;
    if (def.id[0] == '\0') return false;
    if (def.ioId == IO_ID_INVALID) return false;
    if (def.ioId < IO_ID_AI_BASE || def.ioId >= IO_ID_AI_MAX) return false;

    const uint8_t analogIdx = (uint8_t)(def.ioId - IO_ID_AI_BASE);
    AnalogSlot& slot = analogSlots_[analogIdx];
    if (!slot.used) return false;

    slot.def = def;
    slot.def.ioId = slot.ioId;

    if (analogIdx < ANALOG_CFG_SLOTS) {
        strncpy(analogCfg_[analogIdx].name, def.id, sizeof(analogCfg_[analogIdx].name) - 1);
        analogCfg_[analogIdx].name[sizeof(analogCfg_[analogIdx].name) - 1] = '\0';
        analogCfg_[analogIdx].binding = def.binding;
        analogCfg_[analogIdx].c0 = def.c0;
        analogCfg_[analogIdx].c1 = def.c1;
        analogCfg_[analogIdx].secondaryC0 = def.secondaryC0;
        analogCfg_[analogIdx].secondaryC1 = def.secondaryC1;
        analogCfg_[analogIdx].precision = def.precision;
        setValueUnit(analogCfg_[analogIdx].unit, def.unit);
    }

    return true;
}

bool IOModule::digitalLogicalUsed_(uint8_t kind, uint8_t logicalIdx) const
{
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        const DigitalSlot& s = digitalSlots_[i];
        if (!s.used) continue;
        if (s.kind != kind) continue;
        if (s.logicalIdx != logicalIdx) continue;
        return true;
    }
    return false;
}

bool IOModule::findDigitalSlotByLogical_(uint8_t kind, uint8_t logicalIdx, uint8_t& slotIdxOut) const
{
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        const DigitalSlot& s = digitalSlots_[i];
        if (!s.used) continue;
        if (s.kind != kind) continue;
        if (s.logicalIdx != logicalIdx) continue;
        slotIdxOut = i;
        return true;
    }
    return false;
}

bool IOModule::findDigitalSlotByIoId_(IoId id, uint8_t& slotIdxOut) const
{
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        const DigitalSlot& s = digitalSlots_[i];
        if (!s.used) continue;
        if (s.ioId != id) continue;
        slotIdxOut = i;
        return true;
    }
    return false;
}

void IOModule::beginIoCycle_(uint32_t nowMs)
{
    if (!ensureLastCycleState_()) return;
    ++lastCycle_->seq;
    lastCycle_->tsMs = nowMs;
    lastCycle_->changedCount = 0;
}

void IOModule::markIoCycleChanged_(IoId id)
{
    if (id == IO_ID_INVALID) return;
    if (!ensureLastCycleState_()) return;

    for (uint8_t i = 0; i < lastCycle_->changedCount; ++i) {
        if (lastCycle_->changedIds[i] == id) return;
    }

    if (lastCycle_->changedCount >= IO_MAX_CHANGED_IDS) return;
    lastCycle_->changedIds[lastCycle_->changedCount++] = id;
}

bool IOModule::defineDigitalInput(const IODigitalInputDefinition& def)
{
    if (!ensureScalableStorage_()) return false;
    if (def.id[0] == '\0') return false;
    if (def.ioId == IO_ID_INVALID) return false;
    if (def.ioId < IO_ID_DI_BASE || def.ioId >= IO_ID_DI_MAX) return false;

    const uint8_t logicalIdx = (uint8_t)(def.ioId - IO_ID_DI_BASE);
    if (digitalLogicalUsed_(DIGITAL_SLOT_INPUT, logicalIdx)) return false;

    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        DigitalSlot& s = digitalSlots_[i];
        if (s.used) continue;
        s.used = true;
        s.ioId = def.ioId;
        s.kind = DIGITAL_SLOT_INPUT;
        s.logicalIdx = logicalIdx;
        s.inDef = def;
        s.inDef.ioId = s.ioId;
        s.owner = this;
        if (logicalIdx < MAX_DIGITAL_INPUTS) {
            strncpy(digitalInCfg_[logicalIdx].name, def.id, sizeof(digitalInCfg_[logicalIdx].name) - 1);
            digitalInCfg_[logicalIdx].name[sizeof(digitalInCfg_[logicalIdx].name) - 1] = '\0';
            digitalInCfg_[logicalIdx].binding = def.binding;
            digitalInCfg_[logicalIdx].activeHigh = def.activeHigh;
            digitalInCfg_[logicalIdx].pullMode = def.pullMode;
            digitalInCfg_[logicalIdx].mode = def.mode;
            digitalInCfg_[logicalIdx].edgeMode = def.edgeMode;
            digitalInCfg_[logicalIdx].counterDebounceUs = counterDebounceConfigFromUsLocal(def.counterDebounceUs);
            digitalInCfg_[logicalIdx].flowUnit = def.flowUnit;
            digitalInCfg_[logicalIdx].c0 = def.c0;
            digitalInCfg_[logicalIdx].precision = def.precision;
        }
        return true;
    }

    return false;
}

bool IOModule::defineDigitalOutput(const IODigitalOutputDefinition& def)
{
    if (!ensureScalableStorage_()) return false;
    if (def.id[0] == '\0') return false;
    if (def.ioId == IO_ID_INVALID) return false;
    if (def.ioId < IO_ID_DO_BASE || def.ioId >= IO_ID_DO_MAX) return false;

    const uint8_t logicalIdx = (uint8_t)(def.ioId - IO_ID_DO_BASE);
    if (digitalLogicalUsed_(DIGITAL_SLOT_OUTPUT, logicalIdx)) return false;

    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        DigitalSlot& s = digitalSlots_[i];
        if (s.used) continue;
        s.used = true;
        s.ioId = def.ioId;
        s.kind = DIGITAL_SLOT_OUTPUT;
        s.logicalIdx = logicalIdx;
        s.outDef = def;
        s.outDef.ioId = s.ioId;
        s.owner = this;

        if (logicalIdx < DIGITAL_CFG_SLOTS) {
            const uint8_t cfgIdx = logicalIdx;
            strncpy(digitalCfg_[cfgIdx].name, def.id, sizeof(digitalCfg_[cfgIdx].name) - 1);
            digitalCfg_[cfgIdx].name[sizeof(digitalCfg_[cfgIdx].name) - 1] = '\0';
            digitalCfg_[cfgIdx].binding = def.binding;
            digitalCfg_[cfgIdx].activeHigh = def.activeHigh;
            digitalCfg_[cfgIdx].initialOn = def.initialOn;
            digitalCfg_[cfgIdx].retainOnWarmReboot = def.retainOnWarmReboot;
            digitalCfg_[cfgIdx].momentary = def.momentary;
            digitalCfg_[cfgIdx].pulseMs = (int32_t)def.pulseMs;
        }
        return true;
    }

    return false;
}

const char* IOModule::analogSlotName(uint8_t idx) const
{
    if (idx >= MAX_ANALOG_ENDPOINTS) return nullptr;
    if (!analogSlots_[idx].used) return nullptr;
    if (analogSlots_[idx].def.id[0] == '\0') return nullptr;
    return analogSlots_[idx].def.id;
}

bool IOModule::analogSlotUsed(uint8_t idx) const
{
    return idx < MAX_ANALOG_ENDPOINTS && analogSlots_[idx].used;
}

bool IOModule::analogSlotPublished(uint8_t idx) const
{
    return analogSlotPublished_(idx);
}

bool IOModule::digitalInputSlotUsed(uint8_t logicalIdx) const
{
    uint8_t slotIdx = 0xFF;
    return logicalIdx < MAX_DIGITAL_INPUTS && findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logicalIdx, slotIdx);
}

bool IOModule::digitalInputSlotPublished(uint8_t logicalIdx) const
{
    uint8_t slotIdx = 0xFF;
    if (logicalIdx >= MAX_DIGITAL_INPUTS) return false;
    if (!findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logicalIdx, slotIdx)) return false;

    const DigitalSlot& s = digitalSlots_[slotIdx];
    return s.used && s.kind == DIGITAL_SLOT_INPUT && s.endpoint;
}

uint8_t IOModule::digitalInputValueType(uint8_t logicalIdx) const
{
    uint8_t slotIdx = 0xFF;
    if (logicalIdx >= MAX_DIGITAL_INPUTS) return IO_VAL_BOOL;
    if (!findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logicalIdx, slotIdx)) return IO_VAL_BOOL;
    const DigitalSlot& s = digitalSlots_[slotIdx];
    return (s.inDef.mode != IO_DIGITAL_INPUT_STATE) ? IO_VAL_FLOAT : IO_VAL_BOOL;
}

int32_t IOModule::digitalInputPrecision(uint8_t logicalIdx) const
{
    if (logicalIdx >= MAX_DIGITAL_INPUTS) return 0;
    return sanitizeAnalogPrecision_(digitalInCfg_[logicalIdx].precision);
}

bool IOModule::digitalOutputSlotUsed(uint8_t logicalIdx) const
{
    uint8_t slotIdx = 0xFF;
    return logicalIdx < MAX_DIGITAL_OUTPUTS && findDigitalSlotByLogical_(DIGITAL_SLOT_OUTPUT, logicalIdx, slotIdx);
}

bool IOModule::digitalOutputSlotWritable(uint8_t logicalIdx) const
{
    uint8_t slotIdx = 0xFF;
    if (logicalIdx >= MAX_DIGITAL_OUTPUTS) return false;
    if (!findDigitalSlotByLogical_(DIGITAL_SLOT_OUTPUT, logicalIdx, slotIdx)) return false;

    const DigitalSlot& s = digitalSlots_[slotIdx];
    return s.used && s.kind == DIGITAL_SLOT_OUTPUT && s.provider.isBound();
}

int32_t IOModule::analogPrecision(uint8_t idx) const
{
    if (idx >= ANALOG_CFG_SLOTS) return 0;
    return sanitizeAnalogPrecision_(analogCfg_[idx].precision);
}

const char* IOModule::derivedValueName(uint8_t slot) const
{
    return valueConfig_ && slot < ValueIds::DerivedCapacity ? valueConfig_->definitions[slot].name : "";
}

bool IOModule::derivedValuePublished(uint8_t slot) const
{
    if (!runtimeReady_ || slot >= ValueIds::DerivedCapacity) return false;
    const ValueId id = ValueIds::Derived + slot;
    for (uint8_t i = 0; i < valueRouteCount_; ++i) {
        if (valueRoutes_[i] == id) return true;
    }
    return false;
}

uint32_t IOModule::takeAnalogConfigDirtyMask()
{
    const uint32_t mask = analogConfigDirtyMask_;
    analogConfigDirtyMask_ = 0;
    return mask;
}

const char* IOModule::endpointLabel(IoId id) const
{
    if (id >= IO_ID_AI_BASE && id < IO_ID_AI_BASE + ANALOG_CFG_SLOTS)
        return analogCfg_[id - IO_ID_AI_BASE].name;
    if (id >= IO_ID_DI_BASE && id < IO_ID_DI_BASE + DIGITAL_INPUT_CFG_SLOTS)
        return digitalInCfg_[id - IO_ID_DI_BASE].name;
    if (id < IO_ID_DO_BASE + DIGITAL_CFG_SLOTS) return digitalCfg_[id - IO_ID_DO_BASE].name;
    if (id >= IO_ID_AO_BASE && id < IO_ID_AO_BASE + MaxAnalogOutputs)
        return analogOutputs_[id - IO_ID_AO_BASE].meta.name;
    return nullptr;
}

bool IOModule::publicationAllowed_(IoId ioId) const
{
    return publicationStatus_(ioId).allowed();
}

IoPublicationStatus IOModule::publicationStatus_(IoId ioId) const
{
    if (!serviceRegistry_) return {};
    const auto* svc = serviceRegistry_->get<PoolConfigurationService>(ServiceId::PoolConfiguration);
    if (!svc || !svc->getSensorPublicationPolicy) return {};
    bool gated = false;
    PoolSensorPublicationPolicy policy{};
    for (uint8_t i = 0; i < uint8_t(PoolPublishedSensor::Count) && !gated; ++i) {
        gated = svc->getSensorPublicationPolicy(svc->ctx, PoolPublishedSensor(i), &policy) &&
            policy.circulationOnly && policy.ioId == ioId;
    }
    if (!gated) return {};
    if (poolSensorCanPublish(policy.circulationOnly, policy.filtrationOn, false)) return {};
    // Use a fresh converted flow rate, not the accumulated pulse count.
    // Both pulse-counter mode (1) and rate-only mode (2) can be configured
    // as flow meters; their ConvertedRate quality validates the reading.
    if (!dataStore_) return {IoPublicationReason::WaitingForCirculation};
    for (uint8_t i = 0; i < MAX_DIGITAL_INPUTS; ++i) {
        const uint8_t mode = digitalInCfg_[i].mode;
        if ((mode != IO_DIGITAL_INPUT_COUNTER &&
             mode != IO_DIGITAL_INPUT_PULSES_PER_MINUTE) ||
            !digitalInputSlotUsed(i)) continue;
        ValueSnapshot flow{};
        const bool valid = dataStore_->values.read(ValueIds::ConvertedRate + i, flow) &&
                           flow.quality == ValueQuality::Valid;
        const uint64_t nowMs = uint64_t(esp_timer_get_time()) / 1000ULL;
        if (poolFreshPositiveFlow(true, valid, flow.value.d, flow.timestampMs, nowMs))
            return {};
    }
    return {IoPublicationReason::WaitingForCirculation};
}

void IOModule::refreshPublicationGates_(uint32_t nowMs)
{
    if (!runtimeReady_ || !dataStore_ || !serviceRegistry_ ||
        (gateLastCheckMs_ != 0U && uint32_t(nowMs - gateLastCheckMs_) < 250U))
        return;
    gateLastCheckMs_ = nowMs ? nowMs : 1U;
    const auto* svc = serviceRegistry_->get<PoolConfigurationService>(ServiceId::PoolConfiguration);
    if (!svc || !svc->getSensorPublicationPolicy) return;
    // Apply the gate at the shared published-value source, not in each UI.
    // The raw AnalogSensorEndpoint still holds the physical sample for PoolLogic
    // regulation via IOServiceV2::readAnalogRaw.
    // Changing the selected sensor must also restore the old input.
    const auto updatePublished = [&](IoId id, bool publish) {
        if (id < IO_ID_AI_BASE || id >= IO_ID_AI_MAX) return;
        const uint8_t analog = uint8_t(id - IO_ID_AI_BASE);
        if (analog >= MAX_ANALOG_ENDPOINTS) return;
        AnalogSlot& slot = analogSlots_[analog];
        if (!slot.endpoint) return;
        const uint64_t timestampMs = uint64_t(esp_timer_get_time()) / 1000ULL;
        ValueNumber sample{}; sample.f = slot.lastRounded;
        const bool available = publish && slot.lastRoundedValid;
        (void)dataStore_->values.write(ValueIds::Analog + analog, sample,
                                       timestampMs,
                                       available ? ValueQuality::Valid : ValueQuality::Invalid);
        const uint8_t runtimeIndex = slot.endpoint->runtimeIndex;
        if (runtimeIndex < IO_MAX_ENDPOINTS) {
            if (available) (void)setIoEndpointFloat(*dataStore_, runtimeIndex, slot.lastRounded, nowMs);
            else (void)setIoEndpointInvalid(*dataStore_, runtimeIndex, IO_VALUE_FLOAT, nowMs);
            dataStore_->notifyChanged(DataKey(DATAKEY_IO_BASE + runtimeIndex));
        }
    };
    for (uint8_t i = 0; i < uint8_t(PoolPublishedSensor::Count); ++i) {
        PoolSensorPublicationPolicy policy{};
        if (!svc->getSensorPublicationPolicy(svc->ctx, PoolPublishedSensor(i), &policy) ||
            policy.ioId < IO_ID_AI_BASE || policy.ioId >= IO_ID_AI_MAX) continue;
        const bool allowed = publicationAllowed_(policy.ioId);
        PublicationGate& gate = publicationGates_[i];
        if (gate.ioId == policy.ioId && gate.allowed == allowed) continue;
        const IoId previousId = gate.ioId;
        gate = {policy.ioId, allowed};
        if (previousId != IO_ID_INVALID && previousId != policy.ioId)
            updatePublished(previousId, publicationAllowed_(previousId));
        updatePublished(policy.ioId, allowed);
    }
}

bool IOModule::buildInputSnapshot(char* out, size_t len, uint32_t& maxTsOut) const
{
    return buildGroupSnapshot_(out, len, true, maxTsOut);
}

bool IOModule::buildOutputSnapshot(char* out, size_t len, uint32_t& maxTsOut) const
{
    return buildGroupSnapshot_(out, len, false, maxTsOut);
}

bool IOModule::writeAnalogProviderRuntimeValue_(RuntimeUiId runtimeId,
                                                uint8_t source,
                                                uint8_t channel,
                                                IRuntimeUiWriter& writer) const
{
    const IOAnalogProvider* provider = analogProviderForSource_(source);
    if (!provider || !provider->isBound()) {
        return writer.writeUnavailable(runtimeId);
    }

    IOAnalogSample sample{};
    if (!provider->readSample(channel, sample)) {
        return writer.writeUnavailable(runtimeId);
    }
    // The BME688 driver exposes resistance in raw ohms. The direct runtime
    // gas metric is published in kΩ, consistently with the a12 analog value.
    const float published = (source == IO_SRC_BME680 && channel == 3U)
        ? sample.value / 1000.0f : sample.value;
    return writer.writeF32(runtimeId, published);
}

bool IOModule::writeRuntimeUiValue(uint8_t valueId, IRuntimeUiWriter& writer) const
{
    const RuntimeUiId runtimeId = makeRuntimeUiId(moduleId(), valueId);
    uint8_t runtimeIndex = 0xFF;

    if (valueId >= IO_RUNTIME_UI_DERIVED_BASE &&
        valueId < IO_RUNTIME_UI_DERIVED_BASE + ValueIds::DerivedCapacity) {
        if (!dataStore_) return writer.writeUnavailable(runtimeId);
        ValueSnapshot value{};
        if (!dataStore_->values.read(ValueIds::Derived + (valueId - IO_RUNTIME_UI_DERIVED_BASE), value) ||
            value.quality != ValueQuality::Valid) {
            return writer.writeUnavailable(runtimeId);
        }
        return writer.writeF64(runtimeId, value.value.d);
    }

    switch (valueId) {
        case RuntimeUiWaterCounter: {
            IoValue value{};
            const IoStatus st = ioReadValue_(
                ioIdFromSlot(digitalInputSlot(PoolInputSlots::WaterMeter)),
                &value
            );
            if (st != IO_OK || !value.valid) {
                return writer.writeUnavailable(runtimeId);
            }
            if (value.type == IO_VAL_FLOAT) return writer.writeF32(runtimeId, value.v.f);
            if (value.type == IO_VAL_INT32) return writer.writeI32(runtimeId, value.v.i32);
            return writer.writeUnavailable(runtimeId);
        }
        case RuntimeUiPsi:
            runtimeIndex = 2;
            break;
        case RuntimeUiBmp280Temp:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BMP280, 0U, writer);
        case RuntimeUiBme680Temp:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BME680, 0U, writer);
        case RuntimeUiBmp280Pressure:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BMP280, 1U, writer);
        case RuntimeUiSht40Temperature:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_SHT40, 0U, writer);
        case RuntimeUiSht40Humidity:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_SHT40, 1U, writer);
        case RuntimeUiBme680Humidity:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BME680, 1U, writer);
        case RuntimeUiBme680Pressure:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BME680, 2U, writer);
        case RuntimeUiBme680Gaz:
            return writeAnalogProviderRuntimeValue_(runtimeId, IO_SRC_BME680, 3U, writer);
        case RuntimeUiWaterTemp: {
            runtimeIndex = 4;
            const auto* service = serviceRegistry_
                ? serviceRegistry_->get<PoolConfigurationService>(ServiceId::PoolConfiguration)
                : nullptr;
            PoolSensorPublicationPolicy policy{};
            if (service && service->getSensorPublicationPolicy &&
                service->getSensorPublicationPolicy(service->ctx, PoolPublishedSensor::WaterTemperature, &policy) &&
                policy.ioId >= IO_ID_AI_BASE &&
                policy.ioId < IO_ID_AI_BASE + MAX_ANALOG_ENDPOINTS) {
                runtimeIndex = uint8_t(policy.ioId - IO_ID_AI_BASE);
            }
            break;
        }
        case RuntimeUiAirTemp:
            runtimeIndex = 5;
            break;
        case RuntimeUiPh:
            runtimeIndex = 1;
            break;
        case RuntimeUiOrp:
            runtimeIndex = 0;
            break;
        default:
            return false;
    }

    if (valueId == RuntimeUiWaterTemp &&
        !publicationAllowed_(IO_ID_AI_BASE + runtimeIndex))
        return writer.writeUnavailable(runtimeId);
    if (!dataStore_) return writer.writeUnavailable(runtimeId);

    ValueSnapshot value{};
    if (!dataStore_->values.read(ValueIds::Analog + runtimeIndex, value) || value.quality != ValueQuality::Valid)
        return writer.writeUnavailable(runtimeId);
    return writer.writeF32(runtimeId, value.value.f);
}

uint16_t IOModule::runtimeSnapshotCount() const
{
    if (!cfgData_.enabled) return 0;

    uint8_t count = 0;
    for (const auto& output : analogOutputs_) if (output.write) ++count;
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (analogRuntimeRoutePublished_(i)) ++count;
    }
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        if (digitalRuntimeRoutePublished_(i)) ++count;
    }
    return count + valueRouteCount_;
}

bool IOModule::runtimeSnapshotRouteFromIndex_(uint16_t snapshotIdx, uint8_t& routeTypeOut, uint8_t& slotIdxOut) const
{
    static constexpr uint8_t ROUTE_ANALOG = 0;
    static constexpr uint8_t ROUTE_DIGITAL_INPUT = 1;
    static constexpr uint8_t ROUTE_DIGITAL_OUTPUT = 2;

    if (!cfgData_.enabled) return false;

    uint8_t seen = 0;
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!analogRuntimeRoutePublished_(i)) continue;
        if (seen == snapshotIdx) {
            routeTypeOut = ROUTE_ANALOG;
            slotIdxOut = i;
            return true;
        }
        ++seen;
    }
    for (uint8_t logical = 0; logical < MAX_DIGITAL_INPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (!findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logical, slotIdx)) continue;
        if (!digitalRuntimeRoutePublished_(slotIdx)) continue;
        if (seen == snapshotIdx) {
            routeTypeOut = ROUTE_DIGITAL_INPUT;
            slotIdxOut = slotIdx;
            return true;
        }
        ++seen;
    }
    for (uint8_t logical = 0; logical < MAX_DIGITAL_OUTPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (!findDigitalSlotByLogical_(DIGITAL_SLOT_OUTPUT, logical, slotIdx)) continue;
        if (!digitalRuntimeRoutePublished_(slotIdx)) continue;
        if (seen == snapshotIdx) {
            routeTypeOut = ROUTE_DIGITAL_OUTPUT;
            slotIdxOut = slotIdx;
            return true;
        }
        ++seen;
    }
    for (uint8_t i = 0; i < MaxAnalogOutputs; ++i) {
        if (!analogOutputs_[i].write) continue;
        if (seen++ == snapshotIdx) { routeTypeOut = ROUTE_ANALOG_OUTPUT; slotIdxOut = i; return true; }
    }
    for (uint8_t i = 0; i < valueRouteCount_; ++i) {
        if (seen++ == snapshotIdx) { routeTypeOut = ROUTE_VALUE; slotIdxOut = i; return true; }
    }
    return false;
}

IoStatus IOModule::setOutputControlState_(IoId id, uint8_t owner, const ActuatorControlState* state, bool refreshCountdown)
{
    if (!state || id < IO_ID_DO_BASE || id >= IO_ID_DO_BASE + Limits::Io::MaxDigitalOutputs) return IO_ERR_INVALID_ARG;
    const auto index = id - IO_ID_DO_BASE;
    if (!owner || outputOwners_[index] != owner) return IO_ERR_OWNED;
    portENTER_CRITICAL(&outputControlMux_);
    const auto previous = outputControl_[index];
    outputControl_[index] = *state;
    portEXIT_CRITICAL(&outputControlMux_);
    if (!sameActuatorControl(previous, *state) || refreshCountdown) {
        uint8_t slot = 0;
        if (dataStore_ && findDigitalSlotByIoId_(id, slot) && digitalSlots_[slot].endpoint)
            dataStore_->notifyChanged(static_cast<DataKey>(DATAKEY_IO_BASE + digitalSlots_[slot].endpoint->runtimeIndex));
    }
    return IO_OK;
}

bool IOModule::buildEndpointSnapshot_(IOEndpoint* ep, char* out, size_t len, uint32_t& maxTsOut, bool invalidAsUndefined) const
{
    if (!ep || !out || !len || !(ep->capabilities() & IO_CAP_READ)) return false;
    (void)invalidAsUndefined;
    IOEndpointValue value{};
    if (!ep->read(value)) value.valid = false;
    SpiRamJsonDocument doc(1536);
    if (!doc.capacity()) return false;
    const char* id = ep->id();
    const char* label = endpointLabel(ep->numericId);
    doc["id"] = id ? id : "";
    doc["name"] = label && label[0] ? label : id ? id : "";
    if (ep->numericId >= IO_ID_AI_BASE && ep->numericId < IO_ID_AI_MAX) {
        const uint8_t analogIdx = ep->numericId - IO_ID_AI_BASE;
        const ValueId sourceValue = analogSourceValue(analogIdx);
        if (sourceValue != VALUE_INVALID) {
            doc["source_value"] = sourceValue;
            doc["estimated"] = true;
        }
        ValueSnapshot measurementSample{};
        ValueMetadata measurementMetadata{};
        const ValueId measurementValue = ValueIds::Analog + analogIdx;
        const bool hasMeasurement = dataStore_ &&
            dataStore_->values.read(measurementValue, measurementSample, &measurementMetadata);
        // Keep MQTT runtime sensor metadata aligned with the value registry
        // used by Home Assistant discovery (including INA226 a08 in W).
        if (hasMeasurement && measurementMetadata.displayUnit[0] != '\0') {
            doc["unit"] = measurementMetadata.displayUnit;
        }
        if (hasMeasurement &&
            measurementMetadata.hasDisplayRange &&
            validDisplayRange(measurementMetadata.displayMin, measurementMetadata.displayMax)) {
            doc["min"] = measurementMetadata.displayMin;
            doc["max"] = measurementMetadata.displayMax;
        }
    }
    const bool publicationAllowed = publicationAllowed_(ep->numericId);
    IoRuntimeStatus runtime{};
    if (ioRuntimeStatus_(ep->numericId, &runtime) == IO_OK) {
        doc["state"] = ioRuntimeStateName(runtime.state);
        doc["reason"] = ioRuntimeReasonName(runtime.reason);
    }
    doc["available"] = value.valid && publicationAllowed;
    // No value field at all while stopped: never publish a substitute 0 or null.
    if (publicationAllowed) {
        if (!value.valid) doc["value"] = nullptr;
        else if (value.valueType == IO_EP_VALUE_BOOL) doc["value"] = value.v.b;
        else if (value.valueType == IO_EP_VALUE_FLOAT) doc["value"] = value.v.f;
        else if (value.valueType == IO_EP_VALUE_INT32) doc["value"] = value.v.i;
        else doc["value"] = nullptr;
    }
    if (ep->numericId >= IO_ID_DO_BASE && ep->numericId < IO_ID_DO_BASE + Limits::Io::MaxDigitalOutputs) {
        portENTER_CRITICAL(&outputControlMux_);
        const auto control = outputControl_[ep->numericId - IO_ID_DO_BASE];
        portEXIT_CRITICAL(&outputControlMux_);
        writeActuatorControlJson(doc, control);
    }
    if (dataStore_ && ep->numericId >= IO_ID_DI_BASE && ep->numericId < IO_ID_DI_BASE + MAX_DIGITAL_INPUTS) {
        const uint8_t logical = ep->numericId - IO_ID_DI_BASE;
        ValueSnapshot count{}, rate{}, converted{};
        ValueMetadata metadata{};
        if (dataStore_->values.read(ValueIds::Digital + logical, count, &metadata) && metadata.type == ValueType::UInt64) {
            dataStore_->values.read(ValueIds::PulseRate + logical, rate);
            dataStore_->values.read(ValueIds::ConvertedRate + logical, converted);
            char countText[24];
            snprintf(countText, sizeof(countText), "%llu", (unsigned long long)count.value.u64);
            doc["count"] = countText;
            if (rate.quality == ValueQuality::Valid) doc["rate"] = rate.value.f;
            else doc["rate"] = nullptr;
            if (converted.quality == ValueQuality::Valid) doc["converted_rate"] = converted.value.d;
            else doc["converted_rate"] = nullptr;
            doc["count_id"] = ValueIds::Digital + logical;
            doc["rate_id"] = ValueIds::PulseRate + logical;
        } else if (digitalInCfg_[logical].mode == IO_DIGITAL_INPUT_PULSES_PER_MINUTE) {
            // No "count" member in this mode: publish only frequency and flow.
            dataStore_->values.read(ValueIds::PulseRate + logical, rate);
            dataStore_->values.read(ValueIds::ConvertedRate + logical, converted);
            doc["rate"] = rate.quality == ValueQuality::Valid ? rate.value.f : NAN;
            if (rate.quality != ValueQuality::Valid) doc["rate"] = nullptr;
            doc["converted_rate"] = converted.quality == ValueQuality::Valid ? converted.value.d : NAN;
            if (converted.quality != ValueQuality::Valid) doc["converted_rate"] = nullptr;
            doc["rate_id"] = ValueIds::PulseRate + logical;
            doc["flow_id"] = ValueIds::ConvertedRate + logical;
        }
    }
    doc["ts"] = millis();
    if (doc.overflowed() || measureJson(doc) >= len) return false;
    serializeJson(doc, out, len);
    // Control changes are independent of the physical output timestamp.
    maxTsOut = millis() ? millis() : 1U;
    return true;
}

const char* IOModule::runtimeSnapshotSuffix(uint16_t idx) const
{
    static constexpr uint8_t ROUTE_ANALOG = 0;
    static constexpr uint8_t ROUTE_DIGITAL_INPUT = 1;

    uint8_t routeType = 0;
    uint8_t slotIdx = 0xFF;
    if (!runtimeSnapshotRouteFromIndex_(idx, routeType, slotIdx)) return nullptr;

    static char suffix[24];
    if (routeType == ROUTE_VALUE) {
        snprintf(suffix, sizeof(suffix), "rt/value/%u", unsigned(valueRoutes_[slotIdx]));
        return suffix;
    }
    if (routeType == ROUTE_ANALOG_OUTPUT) {
        snprintf(suffix, sizeof(suffix), "rt/io/output/o%02u", unsigned(slotIdx));
        return suffix;
    }
    if (routeType == ROUTE_ANALOG) {
        snprintf(suffix, sizeof(suffix), "rt/io/input/a%02u", (unsigned)slotIdx);
    } else {
        const DigitalSlot& s = digitalSlots_[slotIdx];
        if (routeType == ROUTE_DIGITAL_INPUT) {
            snprintf(suffix, sizeof(suffix), "rt/io/input/i%02u", (unsigned)s.logicalIdx);
        } else {
            snprintf(suffix, sizeof(suffix), "rt/io/output/d%02u", (unsigned)s.logicalIdx);
        }
    }
    return suffix;
}

uint32_t IOModule::runtimeSnapshotRefreshMs(uint16_t idx) const
{
    static constexpr uint8_t ROUTE_ANALOG = 0;
    uint8_t routeType = 0, slot = 0;
    return runtimeSnapshotRouteFromIndex_(idx, routeType, slot) &&
        (routeType == ROUTE_ANALOG || routeType == ROUTE_VALUE)
        ? Limits::Mqtt::Timing::SensorRefreshMs : 0;
}

RuntimeRouteClass IOModule::runtimeSnapshotClass(uint16_t idx) const
{
    static constexpr uint8_t ROUTE_DIGITAL_OUTPUT = 2;

    uint8_t routeType = 0;
    uint8_t slotIdx = 0xFF;
    if (!runtimeSnapshotRouteFromIndex_(idx, routeType, slotIdx)) {
        return RuntimeRouteClass::NumericThrottled;
    }
    (void)slotIdx;
    return (routeType == ROUTE_DIGITAL_OUTPUT || routeType == ROUTE_ANALOG_OUTPUT)
        ? RuntimeRouteClass::ActuatorImmediate
        : RuntimeRouteClass::NumericThrottled;
}

bool IOModule::runtimeSnapshotAffectsKey(uint16_t idx, DataKey key) const
{

    static constexpr uint8_t ROUTE_ANALOG = 0;
    static constexpr uint8_t ROUTE_DIGITAL_INPUT = 1;
    static constexpr uint8_t ROUTE_DIGITAL_OUTPUT = 2;

    uint8_t routeType = 0;
    uint8_t slotIdx = 0xFF;
    if (!runtimeSnapshotRouteFromIndex_(idx, routeType, slotIdx)) return false;

    if (routeType == ROUTE_VALUE) return key == DataKeys::ValueBase + valueRoutes_[slotIdx];
    if (key >= DataKeys::ValueBase && key <= DataKeys::ReservedMax) {
        if (routeType != ROUTE_DIGITAL_INPUT) return false;
        const ValueId valueId = key - DataKeys::ValueBase;
        const auto logical = digitalSlots_[slotIdx].logicalIdx;
        return valueId == ValueIds::Digital + logical || valueId == ValueIds::PulseRate + logical ||
               valueId == ValueIds::Total + logical || valueId == ValueIds::ConvertedRate + logical;
    }
    IOEndpoint* ep = nullptr;
    if (routeType == ROUTE_ANALOG_OUTPUT) {
        ep = &analogOutputs_[slotIdx].endpoint;
    } else if (routeType == ROUTE_ANALOG) {
        ep = static_cast<IOEndpoint*>(analogSlots_[slotIdx].endpoint);
    } else if (routeType == ROUTE_DIGITAL_INPUT || routeType == ROUTE_DIGITAL_OUTPUT) {
        ep = digitalSlots_[slotIdx].endpoint;
    } else {
        return false;
    }
    if (!ep || !ep->id()) return false;

    uint8_t endpointIdx = 0;
    endpointIdx = ep->runtimeIndex;
    if (endpointIdx >= IO_MAX_ENDPOINTS) return false;
    return key == (DataKey)(DATAKEY_IO_BASE + endpointIdx);
}

bool IOModule::buildRuntimeSnapshot(uint16_t idx, char* out, size_t len, uint32_t& maxTsOut) const
{
    static constexpr uint8_t ROUTE_ANALOG = 0;
    static constexpr uint8_t ROUTE_DIGITAL_INPUT = 1;

    uint8_t routeType = 0;
    uint8_t slotIdx = 0xFF;
    if (!runtimeSnapshotRouteFromIndex_(idx, routeType, slotIdx)) return false;

    if (routeType == ROUTE_VALUE) {
        ValueSnapshot sample{};
        ValueMetadata metadata{};
        const ValueId id = valueRoutes_[slotIdx];
        if (!dataStore_ || !dataStore_->values.read(id, sample, &metadata)) return false;
        maxTsOut = sample.sequence ? sample.sequence : 1;
        return formatValueSnapshot(out, len, id, sample, metadata, true);
    }
    if (routeType == ROUTE_ANALOG_OUTPUT) return buildEndpointSnapshot_(&analogOutputs_[slotIdx].endpoint, out, len, maxTsOut);
    IOEndpoint* ep = nullptr;
    if (routeType == ROUTE_ANALOG) {
        ep = static_cast<IOEndpoint*>(analogSlots_[slotIdx].endpoint);
        return buildEndpointSnapshot_(ep, out, len, maxTsOut, analogSlotUsesUndefinedInvalidValue_(slotIdx));
    }
    ep = digitalSlots_[slotIdx].endpoint;
    return buildEndpointSnapshot_(ep, out, len, maxTsOut);
}

bool IOModule::buildGroupSnapshot_(char* out, size_t len, bool inputGroup, uint32_t& maxTsOut) const
{
    if (!out || len == 0) return false;

    size_t used = 0;
    int wrote = snprintf(out, len, "{");
    if (wrote < 0 || (size_t)wrote >= len) return false;
    used += (size_t)wrote;

    bool first = true;
    uint32_t maxTs = 0;
    for (uint8_t i = 0; i < registry_.count(); ++i) {
        IOEndpoint* ep = registry_.at(i);
        if (!ep) continue;
        if ((ep->capabilities() & IO_CAP_READ) == 0) continue;

        const char* id = ep->id();
        if (!id || id[0] == '\0') continue;
        const bool sensor = ep->type() == IO_EP_ANALOG_SENSOR || ep->type() == IO_EP_DIGITAL_SENSOR;
        if (inputGroup != sensor) continue;
        if (ep->type() == IO_EP_ANALOG_SENSOR &&
            (!analogSlotPublished_(ep->numericId - IO_ID_AI_BASE) ||
             !publicationAllowed_(ep->numericId))) continue;
        if (ep->type() == IO_EP_DIGITAL_SENSOR) {
            // Counter-mode inputs stay internal (local web only): never broadcast on MQTT.
            uint8_t slotIdx = 0xFF;
            if (findDigitalSlotByIoId_(ep->numericId, slotIdx) &&
                digitalSlots_[slotIdx].inDef.mode == IO_DIGITAL_INPUT_COUNTER) continue;
        }

        IOEndpointValue v{};
        bool ok = ep->read(v);
        if (!ok) v.valid = false;

        const char* label = endpointLabel(ep->numericId);
        wrote = snprintf(out + used, len - used, "%s\"%s\":{\"name\":\"%s\",\"available\":%s,\"value\":",
                         first ? "" : ",",
                         id,
                         (label && label[0] != '\0') ? label : id,
                         v.valid ? "true" : "false");
        if (wrote < 0 || (size_t)wrote >= (len - used)) return false;
        used += (size_t)wrote;
        first = false;

        if (!v.valid) {
            wrote = snprintf(out + used, len - used, "null");
        } else if (v.valueType == IO_EP_VALUE_BOOL) {
            wrote = snprintf(out + used, len - used, "%s", v.v.b ? "true" : "false");
        } else if (v.valueType == IO_EP_VALUE_FLOAT) {
            wrote = snprintf(out + used, len - used, "%.3f", (double)v.v.f);
        } else if (v.valueType == IO_EP_VALUE_INT32) {
            wrote = snprintf(out + used, len - used, "%ld", (long)v.v.i);
        } else {
            wrote = snprintf(out + used, len - used, "null");
        }
        if (wrote < 0 || (size_t)wrote >= (len - used)) return false;
        used += (size_t)wrote;

        wrote = snprintf(out + used, len - used, "}");
        if (wrote < 0 || (size_t)wrote >= (len - used)) return false;
        used += (size_t)wrote;

        if (v.timestampMs > maxTs) maxTs = v.timestampMs;
    }

    wrote = snprintf(out + used, len - used, ",\"ts\":%lu}", (unsigned long)millis());
    if (wrote < 0 || (size_t)wrote >= (len - used)) return false;

    maxTsOut = maxTs;
    return true;
}

bool IOModule::tickFastAds_(void* ctx, uint32_t nowMs)
{
    IOModule* self = static_cast<IOModule*>(ctx);
    if (!self || !self->runtimeReady_) return false;

    self->analogProviders_[IO_SRC_ADS_INTERNAL_SINGLE].tick(nowMs);
    self->analogProviders_[IO_SRC_ADS_EXTERNAL_DIFF].tick(nowMs);

    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!self->analogSlots_[i].used) continue;
        uint8_t src = self->analogSlots_[i].source;
        if (src == IO_SRC_ADS_INTERNAL_SINGLE || src == IO_SRC_ADS_EXTERNAL_DIFF) {
            self->processAnalogDefinition_(i, nowMs);
        }
    }
    return true;
}

bool IOModule::tickSlowDs_(void* ctx, uint32_t)
{
    IOModule* self = static_cast<IOModule*>(ctx);
    if (!self || !self->runtimeReady_) return false;

    using Step = Ds18b20Driver::PollStep;
    const uint32_t nowMs = millis();
    for (uint8_t offset = 0; offset < self->dsProbeCount_; ++offset) {
        const uint8_t index = (self->nextDsProbe_ + offset) % self->dsProbeCount_;
        DsProbe& probe = self->dsProbes_[index];
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint64_t startedUs = esp_timer_get_time();
#endif
        const Step step = probe.driver->poll(nowMs);
        if (step == Step::Idle) continue;

        const char* sensor = probe.source == IO_SRC_DS18_WATER ? "WATER" : "AIR";
        if (step == Step::Retry) {
            LOGD("DS18B20 %s raw_c=NA valid=0 retry=1 at_ms=%lu", sensor, (unsigned long)nowMs);
        } else if (step == Step::Read) {
            float rawC = 0.0f;
            const auto failures = probe.driver->failures();
            if (failures && probe.driver->readCelsius(rawC)) {
                LOGD("DS18B20 %s raw_c=NA held_c=%.4f failures=%u", sensor, (double)rawC, unsigned(failures));
            } else if (probe.driver->readCelsius(rawC)) {
                LOGD("DS18B20 %s raw_c=%.4f valid=1 at_ms=%lu", sensor, (double)rawC, (unsigned long)nowMs);
            } else {
                LOGD("DS18B20 %s raw_c=NA valid=0 at_ms=%lu", sensor, (unsigned long)nowMs);
            }
            for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
                const auto& slot = self->analogSlots_[i];
                if (slot.used && slot.source == probe.source) {
                    self->processAnalogDefinition_(i, nowMs);
                }
            }
        }
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint64_t elapsedUs = uint64_t(esp_timer_get_time()) - startedUs;
        probe.durations.record(elapsedUs);
        probe.startedUs = startedUs;
        if (elapsedUs > kWorkBudgetUs) incrementSaturated(probe.overBudget);
        probe.pendingReport = step;
#endif
        // Do not catch up by running both probes in the same IO cycle.
        self->nextDsProbe_ = (index + 1U) % self->dsProbeCount_;
        return true;
    }
    return false;
}

#if FLOW_PERFORMANCE_DIAGNOSTICS
void IOModule::reportDsPollTiming_(uint32_t nowMs)
{
    using Step = Ds18b20Driver::PollStep;
    constexpr uint32_t reportIntervalMs = 5000U;
    if (nowMs - dsPollLastReportMs_ < reportIntervalMs) return;
    for (uint8_t i = 0; i < dsProbeCount_; ++i) {
        DsProbe& probe = dsProbes_[i];
        if (probe.pendingReport == Step::Idle) continue;
        LOGI("DsPoll source=%u step=%s start_us=%llu last_us=%llu max_us=%llu steps=%lu over_io_budget=%lu",
             (unsigned)probe.source, probe.pendingReport == Step::Read ? "read" : (probe.pendingReport == Step::Retry ? "retry" : "convert"),
             (unsigned long long)probe.startedUs,
             (unsigned long long)probe.durations.lastUs,
             (unsigned long long)probe.durations.maxUs,
             (unsigned long)probe.durations.count,
             (unsigned long)probe.overBudget);
        probe.pendingReport = Step::Idle;
        dsPollLastReportMs_ = nowMs;
    }
}
#endif

bool IOModule::tickI2cAnalogs_(void* ctx, uint32_t nowMs)
{
    IOModule* self = static_cast<IOModule*>(ctx);
    if (!self || !self->runtimeReady_) return false;

    self->analogProviders_[IO_SRC_SHT40].tick(nowMs);
    self->analogProviders_[IO_SRC_BMP280].tick(nowMs);
    self->analogProviders_[IO_SRC_BME680].tick(nowMs);
    self->analogProviders_[IO_SRC_INA226].tick(nowMs);

    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!self->analogSlots_[i].used) continue;
        const uint8_t src = self->analogSlots_[i].source;
        if (src == IO_SRC_SHT40 || src == IO_SRC_BMP280 || src == IO_SRC_BME680 || src == IO_SRC_INA226) {
            self->processAnalogDefinition_(i, nowMs);
        }
    }
    return true;
}

bool IOModule::tickMqttInputs_(void* ctx, uint32_t nowMs)
{
    IOModule* self = static_cast<IOModule*>(ctx);
    if (!self || !self->runtimeReady_) return false;

    const MqttService* mqtt = self->serviceRegistry_
        ? self->serviceRegistry_->get<MqttService>(ServiceId::Mqtt) : nullptr;
    self->mqttInputs_.tick(nowMs, mqtt);
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (self->analogSlots_[i].used && self->analogSlots_[i].source == IO_SRC_MQTT_EXTERNAL) {
            self->processAnalogDefinition_(i, nowMs);
        }
    }
    return true;
}

bool IOModule::isMqttPort_(PhysicalPortId port) const
{
    const IOBindingPortSpec* spec = bindingPortSpec_(port);
    return spec && spec->kind == IO_PORT_KIND_MQTT_EXTERNAL;
}

bool IOModule::tickDigitalInputs_(void* ctx, uint32_t nowMs)
{
    IOModule* self = static_cast<IOModule*>(ctx);
    if (!self || !self->runtimeReady_) return false;

    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        if (!self->digitalSlots_[i].used) continue;
        if (self->digitalSlots_[i].kind != DIGITAL_SLOT_INPUT) continue;
        (void)self->processDigitalInputDefinition_(i, nowMs);
    }
    self->pollPulseOutputs_(nowMs);
    return true;
}

const IOAnalogProvider* IOModule::analogProviderForSource_(uint8_t source) const
{
    // Kernel-side routing stays on compact source ids; runtime setup binds one provider per physical device.
    return (source < IO_SRC_SLOT_COUNT) ? &analogProviders_[source] : nullptr;
}

bool IOModule::resolveConfiguredAnalogSource_(uint8_t idx, uint8_t& sourceOut) const
{
    if (idx >= ANALOG_CFG_SLOTS) return false;
    if (!analogSlots_[idx].used) return false;

    if (InternalAnalogSources::contains(analogSlots_[idx].sourceValue)) {
        sourceOut = IO_ANALOG_SOURCE_INVALID;
        return true;
    }
    uint8_t channel = 0U;
    uint8_t backend = IO_BACKEND_GPIO;
    uint8_t source = IO_ANALOG_SOURCE_INVALID;
    if (!resolveAnalogBinding_(analogSlots_[idx].binding.port, source, channel, backend)) return false;

    sourceOut = source;
    return true;
}

bool IOModule::analogSourceRequiresDriverEnable_(uint8_t source) const
{
    return source == IO_SRC_SHT40 ||
           source == IO_SRC_BMP280 ||
           source == IO_SRC_BME680 ||
           source == IO_SRC_INA226;
}

bool IOModule::analogSourceDriverEnabled_(uint8_t source) const
{
    switch (source) {
        case IO_SRC_SHT40:
            return cfgData_.sht40Enabled;
        case IO_SRC_BMP280:
            return cfgData_.bmp280Enabled;
        case IO_SRC_BME680:
            return cfgData_.bme680Enabled;
        case IO_SRC_INA226:
            return cfgData_.ina226Enabled;
        default:
            return true;
    }
}

bool IOModule::analogSlotPublished_(uint8_t idx) const
{
    if (idx >= MAX_ANALOG_ENDPOINTS) return false;
    return cfgData_.enabled && analogSlots_[idx].used && analogSlots_[idx].endpoint;
}

bool IOModule::analogRuntimeRoutePublished_(uint8_t idx) const
{
    if (idx >= MAX_ANALOG_ENDPOINTS) return false;
    if (!cfgData_.enabled || !analogSlots_[idx].used) return false;
    if (dataStore_ && !dataStore_->publishHa(ValueIds::Analog + idx)) return false;

    uint8_t source = IO_ANALOG_SOURCE_INVALID;
    if (!resolveConfiguredAnalogSource_(idx, source)) return false;

    if (!analogSourceRequiresDriverEnable_(source)) return true;
    return analogSourceDriverEnabled_(source);
}

bool IOModule::digitalRuntimeRoutePublished_(uint8_t slotIdx) const
{
    if (slotIdx >= MAX_DIGITAL_SLOTS) return false;
    const DigitalSlot& slot = digitalSlots_[slotIdx];
    if (!cfgData_.enabled || !slot.used) return false;

    if (slot.kind == DIGITAL_SLOT_INPUT) {
        if (slot.logicalIdx >= MAX_DIGITAL_INPUTS) return false;
        // Input states and counters are published exclusively by the data catalogue.
        return false;
    }
    if (slot.kind == DIGITAL_SLOT_OUTPUT) {
        if (slot.logicalIdx >= DIGITAL_CFG_SLOTS) return false;
        return slot.binding.port != IO_PORT_INVALID;
    }
    return false;
}

bool IOModule::analogSlotUsesUndefinedInvalidValue_(uint8_t idx) const
{
    uint8_t source = IO_ANALOG_SOURCE_INVALID;
    if (!resolveConfiguredAnalogSource_(idx, source)) return false;
    return analogSourceRequiresDriverEnable_(source) && analogSourceDriverEnabled_(source);
}

void IOModule::invalidateAnalogSlot_(AnalogSlot& slot, uint32_t nowMs)
{
    if (!slot.endpoint) return;
    if (!slot.lastRoundedValid) return;

    slot.endpoint->update(slot.lastRounded, false, nowMs);
    if (dataStore_) {
        ValueNumber sample; sample.f = slot.lastRounded;
        dataStore_->values.write(ValueIds::Analog + (slot.ioId - IO_ID_AI_BASE), sample,
                                esp_timer_get_time() / 1000ULL, ValueQuality::Invalid);
    }
    slot.lastRoundedValid = false;

    if (dataStore_) {
        uint8_t rtIdx = 0;
        if ((rtIdx = slot.endpoint->runtimeIndex) < IO_MAX_ENDPOINTS) {
            (void)setIoEndpointInvalid(*dataStore_, rtIdx, IO_VALUE_FLOAT, nowMs);
        }
    }
    markIoCycleChanged_(slot.ioId);
}

bool IOModule::processAnalogDefinition_(uint8_t idx, uint32_t nowMs)
{
    if (idx >= MAX_ANALOG_ENDPOINTS) return false;
    AnalogSlot& slot = analogSlots_[idx];
    if (!slot.used || !slot.endpoint) return false;

    IOAnalogSample sample{};
    const bool internal = slot.sourceValue != VALUE_INVALID;
    uint64_t timestampMs = uint64_t(esp_timer_get_time()) / 1000ULL;
    if (internal) {
        ValueSnapshot value{};
        if (!dataStore_ || !dataStore_->values.read(slot.sourceValue, value) ||
            !InternalAnalogSources::fresh(value, timestampMs)) {
            invalidateAnalogSlot_(slot, nowMs);
            return false;
        }
        sample.value = value.value.f;
        sample.seq = value.sequence;
        sample.hasSeq = true;
        timestampMs = value.timestampMs;
    } else {
        const IOAnalogProvider* provider = analogProviderForSource_(slot.source);
        const uint8_t readChannel =
            (slot.source == IO_SRC_DS18_WATER || slot.source == IO_SRC_DS18_AIR) ? 0U : slot.channel;
        if (!provider || !provider->isBound() || !provider->readSample(readChannel, sample)) {
            invalidateAnalogSlot_(slot, nowMs);
            return false;
        }
    }
    float raw = sample.value;
    int16_t rawBinary = sample.raw;
    uint32_t sampleSeq = sample.seq;
    bool hasSampleSeq = sample.hasSeq;

    // Providers expose an optional sequence so multi-channel sensors only update endpoints on fresh acquisitions.
    if (hasSampleSeq) {
        if (slot.lastSampleSeqValid && sampleSeq == slot.lastSampleSeq) return false;
        slot.lastSampleSeq = sampleSeq;
        slot.lastSampleSeqValid = true;
    }

    float filtered = internal ? raw : slot.median.update(raw);
    float calibrated = internal ? raw : (slot.def.c0 * filtered) + slot.def.c1;
    // Keep hardware samples and C0/C1 calibration in their original ohm
    // scale. Convert only kΩ-configured BME688 gas outputs, after calibration
    // and before rounding/publication to Web, MQTT, HA and derived values.
    if (!internal && slot.source == IO_SRC_BME680 && slot.channel == 3U &&
        idx < ANALOG_CFG_SLOTS && strcmp(analogCfg_[idx].unit, "kΩ") == 0) {
        calibrated /= 1000.0f;
    }
    float rounded = ioRoundToPrecision(calibrated, slot.def.precision);

    // Trace pH/ORP/PSI calculation chain with configurable periodic ticker.
    bool isAdsSource = (slot.source == IO_SRC_ADS_INTERNAL_SINGLE) ||
                       (slot.source == IO_SRC_ADS_EXTERNAL_DIFF);
    if (cfgData_.traceEnabled && isAdsSource && idx < 3) {
        uint32_t periodMs =
            (cfgData_.tracePeriodMs > 0) ? (uint32_t)cfgData_.tracePeriodMs : Limits::IoTracePeriodMs;
        uint32_t& lastMs = analogCalcLogLastMs_[idx];
        if (lastMs == 0U || (uint32_t)(nowMs - lastMs) >= periodMs) {
            const char* sensor = (idx == 0) ? "ORP" : ((idx == 1) ? "pH" : "PSI");
            const char sourceMark = (slot.source == IO_SRC_ADS_INTERNAL_SINGLE) ? 'I' : 'E';
            LOGD("Calc %c %-3s raw_bin=%7d raw_V=%10.6f median_V=%10.6f coeff=%9.3f rounded=%9.3f",
                 sourceMark,
                 sensor,
                 (int)rawBinary,
                 (double)raw,
                 (double)filtered,
                 (double)calibrated,
                 (double)rounded);
            lastMs = nowMs;
        }
    }

    // One authoritative exposure decision for the shared value registry,
    // live HTTP runtime snapshots, HMI/Nextion and other external consumers.
    // Keep the endpoint's raw sample for local closed-loop PoolLogic control.
    const bool publish = publicationAllowed_(slot.ioId);
    if (slot.source == IO_SRC_DS18_WATER || slot.source == IO_SRC_DS18_AIR) {
        LOGD("DS18B20 %s io=%u filtered_c=%.4f value_c=%.4f publish=%u",
             slot.source == IO_SRC_DS18_WATER ? "WATER" : "AIR", (unsigned)slot.ioId,
             (double)filtered, (double)rounded, (unsigned)publish);
    }
    slot.endpoint->update(rounded, true, uint32_t(timestampMs));
    if (dataStore_) {
        ValueNumber sample; sample.f = rounded;
        dataStore_->values.write(ValueIds::Analog + idx, sample, timestampMs,
                                 publish ? ValueQuality::Valid : ValueQuality::Invalid);
    }

    if (!slot.lastRoundedValid || rounded != slot.lastRounded) {
        slot.lastRounded = rounded;
        slot.lastRoundedValid = true;
        if (dataStore_) {
            uint8_t rtIdx = 0;
            if ((rtIdx = slot.endpoint->runtimeIndex) < IO_MAX_ENDPOINTS) {
                if (publish) (void)setIoEndpointFloat(*dataStore_, rtIdx, rounded, nowMs);
                else (void)setIoEndpointInvalid(*dataStore_, rtIdx, IO_VALUE_FLOAT, nowMs);
            }
        }
        markIoCycleChanged_(slot.ioId);
        if (slot.def.onValueChanged) {
            slot.def.onValueChanged(slot.def.onValueCtx, rounded);
        }
    }

    return true;
}

bool IOModule::processDigitalInputDefinition_(uint8_t slotIdx, uint32_t nowMs)
{
    if (slotIdx >= MAX_DIGITAL_SLOTS) return false;
    DigitalSlot& slot = digitalSlots_[slotIdx];
    if (!slot.used || slot.kind != DIGITAL_SLOT_INPUT || !slot.endpoint) return false;
    if (slot.endpoint->type() != IO_EP_DIGITAL_SENSOR) return false;

    DigitalSensorEndpoint* inputEp = static_cast<DigitalSensorEndpoint*>(slot.endpoint);

    if (slot.inDef.mode == IO_DIGITAL_INPUT_COUNTER) {
        if (!slot.provider.isBound() || !pulseStorageReady_ || !dataStore_) return false;
        auto* driver = static_cast<IDigitalCounterDriver*>(slot.provider.ctx);
        uint64_t raw = 0;
        if (!driver || !driver->readCount(raw)) return false;
        const auto& cfg = digitalInCfg_[slot.logicalIdx];
        if (slot.counterResetSeen != cfg.counterReset) {
            slot.pulse.reset(raw, slot.pulse.generation + 1, nowMs);
            slot.counterResetSeen = cfg.counterReset;
        }
        const bool valid = slot.pulse.sample(raw, nowMs);
        const ValueId countId = ValueIds::Digital + slot.logicalIdx;
        const uint64_t stamp = esp_timer_get_time() / 1000ULL;
        auto& values = dataStore_->values;
        const int8_t flowPrecision = (int8_t)sanitizeAnalogPrecision_(cfg.precision);
        if (slot.appliedFlowPrecision != flowPrecision) {
            values.setPrecision(ValueIds::ConvertedRate + slot.logicalIdx, flowPrecision);
            slot.appliedFlowPrecision = flowPrecision;
        }
        const bool calibrationValid = isfinite(cfg.c0) && cfg.c0 >= 0;
        values.setAffine(ValueIds::Total + slot.logicalIdx, cfg.c0, 0);
        values.setAffine(ValueIds::ConvertedRate + slot.logicalIdx, cfg.c0, 0);
        ValueNumber count; count.u64 = slot.pulse.count;
        values.write(countId, count, stamp, valid ? ValueQuality::Valid : ValueQuality::Invalid, slot.pulse.generation);
        ValueNumber rate; rate.f = slot.pulse.rate;
        values.write(ValueIds::PulseRate + slot.logicalIdx, rate, stamp,
                     slot.pulse.rateValid ? ValueQuality::Valid : ValueQuality::Unknown, slot.pulse.generation);
        ValueSnapshot total{};
        values.read(ValueIds::Total + slot.logicalIdx, total);
        const float scaled = ioRoundToPrecision(static_cast<float>(total.value.d), sanitizeAnalogPrecision_(cfg.precision));
        IOEndpointValue previous{};
        const bool changed = !inputEp->read(previous) || previous.v.f != scaled || previous.valid != valid;
        inputEp->updateFloat(scaled, valid && calibrationValid, nowMs);
        slot.lastValid = valid && calibrationValid;
        if (changed) {
            if (slot.lastValid) setIoEndpointFloat(*dataStore_, inputEp->runtimeIndex, scaled, nowMs);
            else setIoEndpointInvalid(*dataStore_, inputEp->runtimeIndex, IO_VALUE_FLOAT, nowMs);
            markIoCycleChanged_(slot.ioId);
        }
        return valid;
    }

    if (slot.inDef.mode == IO_DIGITAL_INPUT_PULSES_PER_MINUTE) {
        // The HW PCNT peripheral counts edges. No cumulative software counter,
        // checkpoint, reset token or NVS writes exist in rate-only mode.
        if (!slot.provider.isBound() || !dataStore_) return false;
        auto* driver = static_cast<IDigitalCounterDriver*>(slot.provider.ctx);
        uint64_t raw = 0;
        if (!driver || !driver->readCount(raw)) return false;
        const auto& cfg = digitalInCfg_[slot.logicalIdx];
        auto& measurement = slot.pulseRateOnly;
        const bool validRate = measurement.sample(raw, nowMs);
        if (!measurement.refreshed) return validRate; // One evaluation per second.
        // Preserve the runtime engineering unit captured at startup until reboot.
        // HA discovery is one-shot in production; applying the new config unit
        // to the numeric result before re-announcing it would mislabel the flow.
        const uint8_t activeUnit = slot.appliedFlowUnit;
        const bool validK = isfinite(cfg.c0) && cfg.c0 > 0.0f;
        const bool validUnit = pulseFlowUnitValid(activeUnit);
        const double converted = pulseFlowConvert((double)measurement.pulsesPerMinute,
                                                  (double)cfg.c0, activeUnit);
        // ioRoundToPrecision receives a float and must not overflow to Inf.
        const bool valid = validRate && validK && validUnit && isfinite(converted) &&
                           converted <= 3.402823466e38;
        const uint64_t stamp = esp_timer_get_time() / 1000ULL;
        auto& values = dataStore_->values;
        const int8_t flowPrecision = (int8_t)sanitizeAnalogPrecision_(cfg.precision);
        if (slot.appliedFlowPrecision != flowPrecision) {
            values.setPrecision(ValueIds::ConvertedRate + slot.logicalIdx, flowPrecision);
            slot.appliedFlowPrecision = flowPrecision;
        }
        ValueNumber rate{};
        rate.f = measurement.pulsesPerMinute;
        values.write(ValueIds::PulseRate + slot.logicalIdx, rate, stamp,
                     validRate ? ValueQuality::Valid : ValueQuality::Invalid);
        ValueNumber flow{};
        flow.d = converted;
        values.write(ValueIds::ConvertedRate + slot.logicalIdx, flow, stamp,
                     valid ? ValueQuality::Valid : ValueQuality::Invalid);
        const float display = ioRoundToPrecision(static_cast<float>(converted),
                                  sanitizeAnalogPrecision_(cfg.precision));
        IOEndpointValue previous{};
        const bool changed = !inputEp->read(previous) || previous.v.f != display || previous.valid != valid;
        inputEp->updateFloat(display, valid, nowMs);
        slot.lastValid = valid;
        if (changed) {
            if (valid) setIoEndpointFloat(*dataStore_, inputEp->runtimeIndex, display, nowMs);
            else setIoEndpointInvalid(*dataStore_, inputEp->runtimeIndex, IO_VALUE_FLOAT, nowMs);
            markIoCycleChanged_(slot.ioId);
        }
        return valid;
    }

    if (!slot.provider.isBound()) return false;

    bool on = false;
    if (!slot.provider.read(on)) {
        // Transition to invalid only once; avoid timestamp churn while input remains unreadable.
        if (slot.lastValid) {
            inputEp->update(false, false, nowMs);
            if (dataStore_) dataStore_->values.write(ValueIds::DigitalState + slot.logicalIdx, {},
                esp_timer_get_time() / 1000ULL, ValueQuality::Invalid);
            slot.lastValid = false;
        }
        return false;
    }

    if (dataStore_) {
        ValueNumber sample; sample.b = on;
        dataStore_->values.write(ValueIds::DigitalState + slot.logicalIdx, sample, esp_timer_get_time() / 1000ULL);
    }
    const bool changed = (!slot.lastValid) || (slot.lastValue != on);
    if (changed) {
        inputEp->update(on, true, nowMs);
        slot.lastValue = on;
        slot.lastValid = true;
        if (dataStore_) {
            uint8_t rtIdx = 0;
            if ((rtIdx = slot.endpoint->runtimeIndex) < IO_MAX_ENDPOINTS) {
                (void)setIoEndpointBool(*dataStore_, rtIdx, on, nowMs);
            }
        }
        markIoCycleChanged_(slot.ioId);
        if (slot.inDef.onValueChanged) {
            slot.inDef.onValueChanged(slot.inDef.onValueCtx, on);
        }
    }

    return true;
}

void IOModule::traceDigitalCounters_(uint32_t nowMs)
{
    if (!cfgData_.traceEnabled || !runtimeReady_) return;
    if (counterTraceLastMs_ != 0U && (uint32_t)(nowMs - counterTraceLastMs_) < 1000U) return;
    counterTraceLastMs_ = nowMs;

    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        DigitalSlot& slot = digitalSlots_[i];
        if (!slot.used || slot.kind != DIGITAL_SLOT_INPUT) continue;
        if (slot.inDef.mode != IO_DIGITAL_INPUT_COUNTER) continue;
        if (!slot.provider.isBound()) continue;

        IDigitalCounterDriver* counterDriver = static_cast<IDigitalCounterDriver*>(slot.provider.ctx);
        if (!counterDriver) continue;

        IODigitalCounterDebugStats stats{};
        if (!counterDriver->readDebugStats(stats)) continue;
        LOGD("Counter dbg i%02u pin=%u accepted=%llu raw_hw=%llu polls=%lu dropped_db=%lu active_high=%u edge_mode=%u",
             (unsigned)slot.logicalIdx,
             (unsigned)stats.pin,
             (unsigned long long)stats.pulseCount,
             (unsigned long long)stats.irqCalls,
             (unsigned long)stats.transitions,
             (unsigned long)stats.ignoredDebounce,
             (unsigned)stats.activeHigh,
             (unsigned)stats.edgeMode);
        LOGD("Pulse i%02u logical=%llu rate=%.4f checkpoint=%llu writes=%lu failures=%lu values=%u",
             unsigned(slot.logicalIdx), (unsigned long long)slot.pulse.count, double(slot.pulse.rate),
             (unsigned long long)pulsePersisted_.count[slot.logicalIdx],
             (unsigned long)pulseCheckpointWrites_, (unsigned long)pulseCheckpointFailures_,
             unsigned(dataStore_ ? dataStore_->values.used() : 0));
    }
}

int32_t IOModule::sanitizeAnalogPrecision_(int32_t precision) const
{
    if (precision < 0) return 0;
    if (precision > 6) return 6;
    return precision;
}

void IOModule::forceAnalogSnapshotPublish_(uint8_t analogIdx, uint32_t nowMs)
{
    if (analogIdx >= MAX_ANALOG_ENDPOINTS) return;
    AnalogSlot& slot = analogSlots_[analogIdx];
    if (!slot.used || !slot.endpoint) return;
    if (slot.sourceValue != VALUE_INVALID) {
        slot.lastSampleSeqValid = false;
        processAnalogDefinition_(analogIdx, nowMs);
        return;
    }

    IOEndpointValue v{};
    if (!slot.endpoint->read(v) || !v.valid || v.valueType != IO_EP_VALUE_FLOAT) return;

    float republished = ioRoundToPrecision(v.v.f, slot.def.precision);
    slot.endpoint->update(republished, true, nowMs);
    if (dataStore_) {
        if (publicationAllowed_(slot.ioId))
            (void)setIoEndpointFloat(*dataStore_, slot.endpoint->runtimeIndex, republished, nowMs);
        else
            (void)setIoEndpointInvalid(*dataStore_, slot.endpoint->runtimeIndex, IO_VALUE_FLOAT, nowMs);
    }
}

void IOModule::refreshAnalogConfigState_()
{
    if (!ensureAnalogPrecisionState_()) return;

    // Apply calibration edits for the selected candidate without changing the boot route.
    if (runtimeReady_) {
        for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
            if (i >= MAX_ANALOG_ENDPOINTS) continue;
            if (!analogSlots_[i].used) continue;
            auto& slot = analogSlots_[i];
            const auto& config = analogCfg_[i];
            const bool secondary = slot.binding.selection == IOBindingSelection::Secondary;
            if (slot.binding.port != (secondary ? config.binding.secondaryPort : config.binding.primaryPort)) continue;
            slot.def.c0 = secondary ? config.secondaryC0 : config.c0;
            slot.def.c1 = secondary ? config.secondaryC1 : config.c1;
        }
    }

    if (!analogPrecisionLastInit_) {
        for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
            int32_t p = sanitizeAnalogPrecision_(analogCfg_[i].precision);
            analogPrecisionLast_[i] = p;
        }
        analogPrecisionLastInit_ = true;
        return;
    }

    bool changed = false;
    uint32_t changedMask = 0;
    for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
        int32_t p = sanitizeAnalogPrecision_(analogCfg_[i].precision);
        if (analogPrecisionLast_[i] == p) continue;
        analogPrecisionLast_[i] = p;
        if (runtimeReady_ && i < MAX_ANALOG_ENDPOINTS && analogSlots_[i].used) {
            analogSlots_[i].def.precision = p;
            if (dataStore_) dataStore_->values.setPrecision(ValueIds::Analog + i, int8_t(p));
        }
        changedMask |= (uint32_t)(1u << i);
        changed = true;
    }

    if (changed) {
        LOGI("Input precision changed -> publish runtime snapshot");
        const uint32_t nowMs = millis();
        for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
            if ((changedMask & (uint32_t)(1u << i)) == 0) continue;
            forceAnalogSnapshotPublish_(i, nowMs);
        }
        analogConfigDirtyMask_ |= changedMask;
    }
}

uint8_t IOModule::ioCount_() const
{
    uint8_t count = 0;
    for (const auto& output : analogOutputs_) if (output.write) ++count;
    for (uint8_t logical = 0; logical < MAX_DIGITAL_OUTPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (findDigitalSlotByLogical_(DIGITAL_SLOT_OUTPUT, logical, slotIdx)) ++count;
    }
    for (uint8_t logical = 0; logical < MAX_DIGITAL_INPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logical, slotIdx)) ++count;
    }
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (analogSlots_[i].used) ++count;
    }
    return count;
}

IoStatus IOModule::ioIdAt_(uint8_t index, IoId* outId) const
{
    if (!outId) return IO_ERR_INVALID_ARG;
    uint8_t seen = 0;
    for (const auto& output : analogOutputs_) {
        if (!output.write) continue;
        if (seen++ == index) { *outId = output.meta.id; return IO_OK; }
    }

    for (uint8_t logical = 0; logical < MAX_DIGITAL_OUTPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (!findDigitalSlotByLogical_(DIGITAL_SLOT_OUTPUT, logical, slotIdx)) continue;
        if (seen == index) {
            *outId = digitalSlots_[slotIdx].ioId;
            return IO_OK;
        }
        ++seen;
    }

    for (uint8_t logical = 0; logical < MAX_DIGITAL_INPUTS; ++logical) {
        uint8_t slotIdx = 0xFF;
        if (!findDigitalSlotByLogical_(DIGITAL_SLOT_INPUT, logical, slotIdx)) continue;
        if (seen == index) {
            *outId = digitalSlots_[slotIdx].ioId;
            return IO_OK;
        }
        ++seen;
    }

    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!analogSlots_[i].used) continue;
        if (seen == index) {
            *outId = analogSlots_[i].ioId;
            return IO_OK;
        }
        ++seen;
    }

    return IO_ERR_UNKNOWN_ID;
}

IoStatus IOModule::ioMeta_(IoId id, IoEndpointMeta* outMeta) const
{
    if (!outMeta) return IO_ERR_INVALID_ARG;
    *outMeta = IoEndpointMeta{};
    outMeta->id = id;
    if (id >= IO_ID_AO_BASE && id < IO_ID_AO_BASE + MaxAnalogOutputs) {
        const auto& output = analogOutputs_[id - IO_ID_AO_BASE];
        if (!output.write) return IO_ERR_UNKNOWN_ID;
        *outMeta = output.meta; return IO_OK;
    }

    uint8_t slotIdx = 0xFF;
    if (findDigitalSlotByIoId_(id, slotIdx)) {
        const DigitalSlot& s = digitalSlots_[slotIdx];
        if (!s.used) return IO_ERR_UNKNOWN_ID;

        outMeta->kind = (s.kind == DIGITAL_SLOT_OUTPUT) ? IO_KIND_DIGITAL_OUT : IO_KIND_DIGITAL_IN;
        outMeta->valueType = (s.kind == DIGITAL_SLOT_OUTPUT)
            ? IO_VAL_BOOL
            : ((s.inDef.mode != IO_DIGITAL_INPUT_STATE) ? IO_VAL_FLOAT : IO_VAL_BOOL);
        outMeta->backend = s.backend;
        outMeta->channel = s.channel;
        outMeta->bindingPort = s.binding.port;
        outMeta->bindingResolution = s.binding;
        outMeta->bindingConfig = s.kind == DIGITAL_SLOT_OUTPUT
            ? digitalCfg_[s.logicalIdx].binding : digitalInCfg_[s.logicalIdx].binding;

        if (s.kind == DIGITAL_SLOT_INPUT) {
            uint8_t pin = 0U;
            uint8_t backend = IO_BACKEND_GPIO;
            uint8_t channel = 0U;
            IOExpanderId expanderId = IO_EXPANDER_INVALID;
            if (resolveDigitalInputBinding_(outMeta->bindingPort, pin, backend, channel, expanderId)) {
                outMeta->backend = backend;
                outMeta->channel = channel;
            }
        } else {
            uint8_t pin = 0U;
            uint8_t backend = IO_BACKEND_GPIO;
            uint8_t channel = 0U;
            IOExpanderId expanderId = IO_EXPANDER_INVALID;
            bool usesPcfOut = false;
            bool usesTcaOut = false;
            bool usesMcpOut = false;
            if (resolveDigitalOutputBinding_(outMeta->bindingPort,
                                             pin,
                                             backend,
                                             channel,
                                             expanderId,
                                             usesPcfOut,
                                             usesTcaOut,
                                             usesMcpOut)) {
                outMeta->backend = backend;
                outMeta->channel = channel;
            }
        }
        outMeta->capabilities = s.endpoint ? IO_CAP_R : 0;
        if (s.kind == DIGITAL_SLOT_OUTPUT && s.provider.isBound()) {
            outMeta->capabilities |= IO_CAP_W;
        }
        if (s.kind == DIGITAL_SLOT_INPUT && s.inDef.mode != IO_DIGITAL_INPUT_STATE && s.logicalIdx < MAX_DIGITAL_INPUTS) {
            outMeta->precision = sanitizeAnalogPrecision_(digitalInCfg_[s.logicalIdx].precision);
        }

        const char* name = nullptr;
        if (s.kind == DIGITAL_SLOT_OUTPUT && s.logicalIdx < DIGITAL_CFG_SLOTS) {
            name = digitalCfg_[s.logicalIdx].name;
        } else if (s.kind == DIGITAL_SLOT_INPUT) {
            if (s.logicalIdx < MAX_DIGITAL_INPUTS && digitalInCfg_[s.logicalIdx].name[0] != '\0') {
                name = digitalInCfg_[s.logicalIdx].name;
            } else {
                name = s.inDef.id;
            }
        }
        if (!name || name[0] == '\0') name = s.endpointId;
        if (!name) name = "";
        strncpy(outMeta->name, name, sizeof(outMeta->name) - 1);
        outMeta->name[sizeof(outMeta->name) - 1] = '\0';
        return IO_OK;
    }

    if (id >= IO_ID_AI_BASE && id < IO_ID_AI_MAX) {
        const uint8_t analogIdx = (uint8_t)(id - IO_ID_AI_BASE);
        const AnalogSlot& s = analogSlots_[analogIdx];
        if (!s.used) return IO_ERR_UNKNOWN_ID;
        outMeta->sourceValue = s.sourceValue;
        outMeta->configuredSourceValue = analogCfg_[analogIdx].sourceValue;

        outMeta->kind = IO_KIND_ANALOG_IN;
        outMeta->valueType = IO_VAL_FLOAT;
        outMeta->capabilities = s.endpoint ? IO_CAP_R : 0;
        outMeta->channel = s.channel;
        outMeta->backend = s.backend;
        outMeta->bindingPort = s.binding.port;
        outMeta->bindingResolution = s.binding;
        outMeta->bindingConfig = analogCfg_[analogIdx].binding;
        uint8_t source = IO_ANALOG_SOURCE_INVALID;
        uint8_t channel = 0U;
        uint8_t backend = IO_BACKEND_GPIO;
        if (resolveAnalogBinding_(outMeta->bindingPort, source, channel, backend)) {
            outMeta->channel = channel;
            outMeta->backend = backend;
        }
        outMeta->precision = s.def.precision;
        outMeta->minValid = 0.0f;
        outMeta->maxValid = 0.0f;

        const char* name = (analogIdx < ANALOG_CFG_SLOTS) ? analogCfg_[analogIdx].name : nullptr;
        if (!name || name[0] == '\0') name = s.def.id;
        if (!name) name = "";
        strncpy(outMeta->name, name, sizeof(outMeta->name) - 1);
        outMeta->name[sizeof(outMeta->name) - 1] = '\0';
        return IO_OK;
    }

    return IO_ERR_UNKNOWN_ID;
}

IoStatus IOModule::ioRuntimeStatus_(IoId id, IoRuntimeStatus* outStatus) const
{
    const IoStatus result = ioAcquisitionRuntimeStatus_(id, outStatus);
    if (result != IO_OK || id < IO_ID_AI_BASE || id >= IO_ID_AI_MAX) return result;
    const auto& slot = analogSlots_[id - IO_ID_AI_BASE];
    IOEndpointValue sample{};
    const bool valid = slot.endpoint && slot.endpoint->read(sample) && sample.valid;
    *outStatus = ioPublishedSensorStatus(*outStatus, publicationStatus_(id), valid);
    return IO_OK;
}

IoStatus IOModule::ioAcquisitionRuntimeStatus_(IoId id, IoRuntimeStatus* outStatus) const
{
    if (id >= IO_ID_AO_BASE && id < IO_ID_AO_BASE + MaxAnalogOutputs) {
        if (!outStatus) return IO_ERR_INVALID_ARG;
        if (!analogOutputs_[id - IO_ID_AO_BASE].write) return IO_ERR_UNKNOWN_ID;
        *outStatus = IoRuntimeStatus{}; outStatus->id = id;
        outStatus->state = cfgData_.enabled ? IO_RUNTIME_ACTIVE : IO_RUNTIME_MANUALLY_DISABLED;
        return IO_OK;
    }
    if (!outStatus) return IO_ERR_INVALID_ARG;
    *outStatus = IoRuntimeStatus{};
    outStatus->id = id;

    IoEndpointMeta meta{};
    const IoStatus metaStatus = ioMeta_(id, &meta);
    if (metaStatus != IO_OK) return metaStatus;

    if (!cfgData_.enabled) {
        outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
        outStatus->reason = IO_RUNTIME_REASON_IO_MODULE_DISABLED;
        return IO_OK;
    }

    if (meta.sourceValue != VALUE_INVALID) {
        ValueSnapshot value{};
        const bool valid = dataStore_ && dataStore_->values.read(meta.sourceValue, value) &&
            InternalAnalogSources::fresh(value, uint64_t(esp_timer_get_time()) / 1000ULL);
        outStatus->state = valid ? IO_RUNTIME_ACTIVE : IO_RUNTIME_ERROR;
        outStatus->reason = valid ? IO_RUNTIME_REASON_NONE : IO_RUNTIME_REASON_READ_FAILED;
        return IO_OK;
    }

    if (meta.bindingPort == IO_PORT_INVALID) {
        const auto& resolution = meta.bindingResolution;
        const bool disabled = (resolution.primaryPresence == IOPortPresence::Disabled ||
                               resolution.secondaryPresence == IOPortPresence::Disabled) &&
            (resolution.primaryPresence == IOPortPresence::Disabled || resolution.primaryPresence == IOPortPresence::Unconfigured) &&
            (resolution.secondaryPresence == IOPortPresence::Disabled || resolution.secondaryPresence == IOPortPresence::Unconfigured);
        if (disabled) {
            outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
            outStatus->reason = meta.kind == IO_KIND_ANALOG_IN
                ? IO_RUNTIME_REASON_DRIVER_DISABLED : IO_RUNTIME_REASON_EXPANDER_DISABLED;
        } else if (resolution.reason == IOBindingReason::Unconfigured) {
            outStatus->state = IO_RUNTIME_SLEEPING;
            outStatus->reason = IO_RUNTIME_REASON_UNBOUND;
        } else {
            outStatus->state = IO_RUNTIME_ERROR;
            outStatus->reason = resolution.reason == IOBindingReason::NoEligiblePort
                ? IO_RUNTIME_REASON_HARDWARE_NOT_DETECTED : IO_RUNTIME_REASON_BINDING_RESOLUTION_FAILED;
        }
        return IO_OK;
    }

    const IOBindingPortSpec* port = bindingPortSpec_(meta.bindingPort);
    if (!port) {
        outStatus->state = IO_RUNTIME_SLEEPING;
        outStatus->reason = IO_RUNTIME_REASON_UNBOUND;
        return IO_OK;
    }

    const bool usesExpander =
        port->kind == IO_PORT_KIND_PCF8574_OUTPUT ||
        port->kind == IO_PORT_KIND_TCA9554_OUTPUT ||
        port->kind == IO_PORT_KIND_MCP23017_INPUT ||
        port->kind == IO_PORT_KIND_MCP23017_OUTPUT;
    if (usesExpander) {
        outStatus->expanderId = port->expanderId;
        if (!expanderEnabled_(port->expanderId)) {
            outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
            outStatus->reason = IO_RUNTIME_REASON_EXPANDER_DISABLED;
            return IO_OK;
        }
    }

    if (meta.kind == IO_KIND_ANALOG_IN) {
        const uint8_t analogIdx = (uint8_t)(id - IO_ID_AI_BASE);
        uint8_t source = IO_ANALOG_SOURCE_INVALID;
        if (!resolveConfiguredAnalogSource_(analogIdx, source)) {
            outStatus->state = IO_RUNTIME_SLEEPING;
            outStatus->reason = IO_RUNTIME_REASON_UNBOUND;
            return IO_OK;
        }
        if (analogSourceRequiresDriverEnable_(source) && !analogSourceDriverEnabled_(source)) {
            outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
            outStatus->reason = IO_RUNTIME_REASON_DRIVER_DISABLED;
            return IO_OK;
        }
        if (analogSlots_[analogIdx].endpoint && analogProviders_[source].isBound()) {
            outStatus->state = IO_RUNTIME_ACTIVE;
            return IO_OK;
        }
    } else {
        uint8_t slotIdx = 0xFFU;
        if (findDigitalSlotByIoId_(id, slotIdx) && digitalSlots_[slotIdx].endpoint) {
            outStatus->state = IO_RUNTIME_ACTIVE;
            return IO_OK;
        }
    }

    outStatus->state = IO_RUNTIME_ERROR;
    if (usesExpander && port->expanderId < IO_MAX_EXPANDERS &&
        runtimeExpanders_[port->expanderId].beginAttempted &&
        !runtimeExpanders_[port->expanderId].beginOk) {
        outStatus->reason = IO_RUNTIME_REASON_HARDWARE_NOT_DETECTED;
    } else {
        outStatus->reason = IO_RUNTIME_REASON_DRIVER_INIT_FAILED;
    }
    return IO_OK;
}

IoStatus IOModule::ioBindingPortStatus_(PhysicalPortId portId, IoRuntimeStatus* outStatus) const
{
    if (!outStatus) return IO_ERR_INVALID_ARG;
    *outStatus = IoRuntimeStatus{};

    const IOBindingPortSpec* port = bindingPortSpec_(portId);
    if (!port) return IO_ERR_UNKNOWN_ID;

    if (!cfgData_.enabled) {
        outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
        outStatus->reason = IO_RUNTIME_REASON_IO_MODULE_DISABLED;
        return IO_OK;
    }

    const bool usesExpander =
        port->kind == IO_PORT_KIND_PCF8574_OUTPUT ||
        port->kind == IO_PORT_KIND_TCA9554_OUTPUT ||
        port->kind == IO_PORT_KIND_MCP23017_INPUT ||
        port->kind == IO_PORT_KIND_MCP23017_OUTPUT;
    if (!usesExpander) {
        outStatus->state = IO_RUNTIME_SLEEPING;
        return IO_OK;
    }

    outStatus->expanderId = port->expanderId;
    if (!expanderEnabled_(port->expanderId)) {
        outStatus->state = IO_RUNTIME_MANUALLY_DISABLED;
        outStatus->reason = IO_RUNTIME_REASON_EXPANDER_DISABLED;
        return IO_OK;
    }
    if (port->expanderId < IO_MAX_EXPANDERS &&
        runtimeExpanders_[port->expanderId].beginAttempted &&
        !runtimeExpanders_[port->expanderId].beginOk) {
        outStatus->state = IO_RUNTIME_ERROR;
        outStatus->reason = IO_RUNTIME_REASON_HARDWARE_NOT_DETECTED;
        return IO_OK;
    }

    outStatus->state = IO_RUNTIME_SLEEPING;
    return IO_OK;
}

IoStatus IOModule::ioReadValue_(IoId id, IoValue* outValue) const
{
    if (id >= IO_ID_AO_BASE && id < IO_ID_AO_BASE + MaxAnalogOutputs) {
        if (!outValue) return IO_ERR_INVALID_ARG;
        const auto& output = analogOutputs_[id - IO_ID_AO_BASE];
        if (!output.write) return IO_ERR_UNKNOWN_ID;
        const auto& value = output.endpoint.value();
        *outValue = IoValue{}; outValue->valid = value.valid; outValue->type = IO_VAL_FLOAT;
        outValue->v.f = value.v.f; outValue->tsMs = value.timestampMs;
        return cfgData_.enabled ? IO_OK : IO_ERR_DISABLED;
    }
    if (!outValue) return IO_ERR_INVALID_ARG;
    *outValue = IoValue{};

    IoRuntimeStatus runtime{};
    const IoStatus runtimeResult = ioRuntimeStatus_(id, &runtime);
    if (runtimeResult != IO_OK) return runtimeResult;
    if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) return IO_ERR_DISABLED;
    if (runtime.state == IO_RUNTIME_ERROR) return IO_ERR_HW;
    if (runtime.state != IO_RUNTIME_ACTIVE) return IO_ERR_NOT_READY;

    uint8_t slotIdx = 0xFF;
    if (findDigitalSlotByIoId_(id, slotIdx)) {
        const DigitalSlot& s = digitalSlots_[slotIdx];
        if (!s.used || !s.endpoint) return IO_ERR_NOT_READY;

        IOEndpointValue v{};
        if (!s.endpoint->read(v) || !v.valid) return IO_ERR_NOT_READY;

        outValue->valid = 1U;
        outValue->tsMs = v.timestampMs;
        outValue->cycleSeq = lastCycle_ ? lastCycle_->seq : 0U;
        if (v.valueType == IO_EP_VALUE_BOOL) {
            outValue->type = IO_VAL_BOOL;
            outValue->v.b = v.v.b ? 1U : 0U;
            return IO_OK;
        }
        if (v.valueType == IO_EP_VALUE_INT32) {
            outValue->type = IO_VAL_INT32;
            outValue->v.i32 = v.v.i;
            return IO_OK;
        }
        if (v.valueType == IO_EP_VALUE_FLOAT) {
            outValue->type = IO_VAL_FLOAT;
            outValue->v.f = v.v.f;
            return IO_OK;
        }
        return IO_ERR_TYPE_MISMATCH;
    }

    if (id >= IO_ID_AI_BASE && id < IO_ID_AI_MAX) {
        const uint8_t analogIdx = (uint8_t)(id - IO_ID_AI_BASE);
        const AnalogSlot& s = analogSlots_[analogIdx];
        if (!s.used || !s.endpoint) return IO_ERR_NOT_READY;
        // Public typed I/O reads must obey the same source-level gate as the
        // shared DataStore; internal readAnalog remains unchanged for control.
        if (!publicationAllowed_(id)) return IO_ERR_NOT_READY;

        IOEndpointValue v{};
        if (!s.endpoint->read(v) || !v.valid || v.valueType != IO_EP_VALUE_FLOAT) return IO_ERR_NOT_READY;

        outValue->valid = 1U;
        outValue->type = IO_VAL_FLOAT;
        outValue->tsMs = v.timestampMs;
        outValue->cycleSeq = lastCycle_ ? lastCycle_->seq : 0U;
        outValue->v.f = v.v.f;
        return IO_OK;
    }

    return IO_ERR_UNKNOWN_ID;
}

IoStatus IOModule::ioReadDigital_(IoId id, uint8_t* outOn, uint32_t* outTsMs, IoSeq* outSeq) const
{
    if (!outOn) return IO_ERR_INVALID_ARG;

    IoRuntimeStatus runtime{};
    const IoStatus runtimeResult = ioRuntimeStatus_(id, &runtime);
    if (runtimeResult != IO_OK) return runtimeResult;
    if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) return IO_ERR_DISABLED;
    if (runtime.state == IO_RUNTIME_ERROR) return IO_ERR_HW;
    if (runtime.state != IO_RUNTIME_ACTIVE) return IO_ERR_NOT_READY;

    uint8_t slotIdx = 0xFF;
    if (!findDigitalSlotByIoId_(id, slotIdx)) return IO_ERR_UNKNOWN_ID;
    const DigitalSlot& s = digitalSlots_[slotIdx];
    if (!s.used || !s.endpoint) return IO_ERR_NOT_READY;

    IOEndpointValue v{};
    if (!s.endpoint->read(v) || !v.valid) return IO_ERR_NOT_READY;
    if (v.valueType != IO_EP_VALUE_BOOL) return IO_ERR_TYPE_MISMATCH;

    *outOn = v.v.b ? 1U : 0U;
    if (outTsMs) *outTsMs = v.timestampMs;
    if (outSeq) *outSeq = lastCycle_ ? lastCycle_->seq : 0U;
    return IO_OK;
}

IoStatus IOModule::ioWriteDigital_(IoId id, uint8_t on, uint32_t tsMs, uint8_t owner)
{
    if (id >= IO_ID_DO_BASE && id < IO_ID_DO_BASE + MAX_DIGITAL_OUTPUTS &&
        outputOwners_[id - IO_ID_DO_BASE] != owner) return IO_ERR_OWNED;
    IoEndpointMeta requestedMeta{};
    if (ioMeta_(id, &requestedMeta) == IO_OK && requestedMeta.bindingPort) {
        for (uint8_t i = 0; i < MAX_DIGITAL_OUTPUTS; ++i) {
            if (!outputOwners_[i] || outputOwners_[i] == owner) continue;
            IoEndpointMeta held{};
            if (ioMeta_(IO_ID_DO_BASE + i, &held) == IO_OK && held.bindingPort == requestedMeta.bindingPort)
                return IO_ERR_OWNED;
        }
    }
    IoRuntimeStatus runtime{};
    const IoStatus runtimeResult = ioRuntimeStatus_(id, &runtime);
    if (runtimeResult != IO_OK) return runtimeResult;
    if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) return IO_ERR_DISABLED;
    if (runtime.state == IO_RUNTIME_ERROR) return IO_ERR_HW;
    if (runtime.state != IO_RUNTIME_ACTIVE) return IO_ERR_NOT_READY;

    uint8_t slotIdx = 0xFF;
    if (!findDigitalSlotByIoId_(id, slotIdx)) return IO_ERR_UNKNOWN_ID;
    DigitalSlot& s = digitalSlots_[slotIdx];
    if (!s.used) return IO_ERR_UNKNOWN_ID;
    if (s.kind != DIGITAL_SLOT_OUTPUT) return IO_ERR_READ_ONLY;
    if (!s.endpoint) return IO_ERR_NOT_READY;

    IOEndpointValue in{};
    in.timestampMs = (tsMs == 0) ? millis() : tsMs;
    in.valueType = IO_EP_VALUE_BOOL;
    in.v.b = (on != 0U);
    in.valid = true;
    if (!s.endpoint->write(in)) return IO_ERR_HW;

    if (dataStore_) {
        uint8_t rtIdx = 0;
        if ((rtIdx = s.endpoint->runtimeIndex) < IO_MAX_ENDPOINTS) {
            ValueNumber state{}; state.b = in.v.b;
            dataStore_->values.write(SerialEquipmentValues::id(s.logicalIdx, EquipmentMetric::OutputState), state, esp_timer_get_time() / 1000ULL);
            (void)setIoEndpointBool(*dataStore_, rtIdx, in.v.b, in.timestampMs);
        }
    }

    markIoCycleChanged_(s.ioId);
    return IO_OK;
}

IoStatus IOModule::ioReadAnalog_(IoId id, float* outValue, uint32_t* outTsMs, IoSeq* outSeq) const
{
    // Canonical service-level exposure gate: covers web, RF, external module
    // reads and future consumers, without affecting PoolLogic raw acquisition.
    if (id >= IO_ID_AI_BASE && id < IO_ID_AI_MAX &&
        !publicationAllowed_(id)) return IO_ERR_NOT_READY;
    return ioReadAnalogRaw_(id, outValue, outTsMs, outSeq);
}

IoStatus IOModule::ioReadAnalogRaw_(IoId id, float* outValue, uint32_t* outTsMs, IoSeq* outSeq) const
{
    if (!outValue) return IO_ERR_INVALID_ARG;
    if (id < IO_ID_AI_BASE || id >= IO_ID_AI_MAX) return IO_ERR_UNKNOWN_ID;

    IoRuntimeStatus runtime{};
    const IoStatus runtimeResult = ioAcquisitionRuntimeStatus_(id, &runtime);
    if (runtimeResult != IO_OK) return runtimeResult;
    if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) return IO_ERR_DISABLED;
    if (runtime.state == IO_RUNTIME_ERROR) return IO_ERR_HW;
    if (runtime.state != IO_RUNTIME_ACTIVE) return IO_ERR_NOT_READY;

    const uint8_t analogIdx = (uint8_t)(id - IO_ID_AI_BASE);
    const AnalogSlot& s = analogSlots_[analogIdx];
    if (!s.used || !s.endpoint) return IO_ERR_NOT_READY;

    IOEndpointValue v{};
    if (!s.endpoint->read(v) || !v.valid || v.valueType != IO_EP_VALUE_FLOAT) return IO_ERR_NOT_READY;

    *outValue = v.v.f;
    if (outTsMs) *outTsMs = v.timestampMs;
    if (outSeq) *outSeq = lastCycle_ ? lastCycle_->seq : 0U;
    return IO_OK;
}

IoStatus IOModule::ioTick_(uint32_t nowMs)
{
    refreshAnalogConfigState_();

    if (!cfgData_.enabled) return IO_ERR_NOT_READY;
    if (!runtimeReady_) return IO_ERR_NOT_READY;

    beginIoCycle_(nowMs);
    scheduler_.tick(nowMs);
    traceDigitalCounters_(nowMs);
    return IO_OK;
}

IoStatus IOModule::ioLastCycle_(IoCycleInfo* outCycle) const
{
    if (!outCycle) return IO_ERR_INVALID_ARG;
    *outCycle = lastCycle_ ? *lastCycle_ : IoCycleInfo{};
    return IO_OK;
}

IoStatus IOModule::ioSensorStatus_(IoId id, IoSensorStatus* outStatus) const
{
    if (!outStatus) return IO_ERR_INVALID_ARG;
    *outStatus = IoSensorStatus{};
    outStatus->id = id;

    if (!cfgData_.enabled) {
        outStatus->invalidReasons = IO_SENSOR_INVALID_DISABLED;
        return IO_OK;
    }

    IoRuntimeStatus runtime{};
    const IoStatus runtimeResult = ioAcquisitionRuntimeStatus_(id, &runtime);
    if (runtimeResult == IO_OK && runtime.state == IO_RUNTIME_MANUALLY_DISABLED) {
        outStatus->enabled = 0U;
        outStatus->invalidReasons = IO_SENSOR_INVALID_DISABLED | IO_SENSOR_INVALID_DRIVER_DISABLED;
        return IO_OK;
    }

    if (id >= IO_ID_AI_BASE && id < IO_ID_AI_MAX) {
        const uint8_t analogIdx = (uint8_t)(id - IO_ID_AI_BASE);
        outStatus->kind = IO_KIND_ANALOG_IN;

        if (!analogSlots_[analogIdx].used) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_UNKNOWN_ID;
            return IO_ERR_UNKNOWN_ID;
        }

        if (analogIdx < ANALOG_CFG_SLOTS && analogSlots_[analogIdx].sourceValue == VALUE_INVALID && analogSlots_[analogIdx].binding.port == IO_PORT_INVALID) {
            outStatus->enabled = 0U;
            outStatus->invalidReasons = IO_SENSOR_INVALID_DISABLED | IO_SENSOR_INVALID_NO_BINDING;
            return IO_OK;
        }

        if (!analogSlotPublished_(analogIdx)) {
            outStatus->enabled = 0U;
            outStatus->invalidReasons = IO_SENSOR_INVALID_DISABLED;

            if (analogIdx < ANALOG_CFG_SLOTS) {
                if (analogSlots_[analogIdx].binding.port == IO_PORT_INVALID) {
                    outStatus->invalidReasons |= IO_SENSOR_INVALID_NO_BINDING;
                } else {
                    uint8_t source = IO_ANALOG_SOURCE_INVALID;
                    if (!resolveConfiguredAnalogSource_(analogIdx, source)) {
                        outStatus->invalidReasons |= IO_SENSOR_INVALID_NO_BINDING;
                    } else if (analogSourceRequiresDriverEnable_(source) && !analogSourceDriverEnabled_(source)) {
                        outStatus->invalidReasons |= IO_SENSOR_INVALID_DRIVER_DISABLED;
                    }
                }
            }

            return IO_OK;
        }

        outStatus->enabled = 1U;
        if (analogSlots_[analogIdx].sourceValue != VALUE_INVALID && runtime.state != IO_RUNTIME_ACTIVE) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NO_VALUE;
            return IO_OK;
        }
        if (!analogSlots_[analogIdx].endpoint) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_READY;
            return IO_OK;
        }

        IOEndpointValue v{};
        if (!analogSlots_[analogIdx].endpoint->read(v)) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_READY;
            return IO_OK;
        }
        if (!v.valid) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NO_VALUE;
            outStatus->tsMs = v.timestampMs;
            return IO_OK;
        }
        if (v.valueType != IO_EP_VALUE_FLOAT) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_TYPE;
            outStatus->tsMs = v.timestampMs;
            return IO_OK;
        }

        outStatus->valid = 1U;
        outStatus->invalidReasons = IO_SENSOR_INVALID_NONE;
        outStatus->tsMs = v.timestampMs;
        return IO_OK;
    }

    if (id >= IO_ID_DI_BASE && id < IO_ID_DI_MAX) {
        outStatus->kind = IO_KIND_DIGITAL_IN;

        uint8_t slotIdx = 0xFF;
        if (!findDigitalSlotByIoId_(id, slotIdx)) {
            outStatus->enabled = 0U;
            outStatus->invalidReasons = IO_SENSOR_INVALID_DISABLED;
            outStatus->invalidReasons |= IO_SENSOR_INVALID_UNKNOWN_ID;
            return IO_OK;
        }

        const DigitalSlot& s = digitalSlots_[slotIdx];
        if (!s.used || s.kind != DIGITAL_SLOT_INPUT) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_SENSOR;
            return IO_ERR_TYPE_MISMATCH;
        }

        outStatus->enabled = 1U;
        if (!s.endpoint) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_READY;
            return IO_OK;
        }

        IOEndpointValue v{};
        if (!s.endpoint->read(v)) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_READY;
            return IO_OK;
        }
        if (!v.valid) {
            outStatus->invalidReasons = IO_SENSOR_INVALID_NO_VALUE;
            outStatus->tsMs = v.timestampMs;
            return IO_OK;
        }

        outStatus->valid = 1U;
        outStatus->invalidReasons = IO_SENSOR_INVALID_NONE;
        outStatus->tsMs = v.timestampMs;
        return IO_OK;
    }

    if (id >= IO_ID_DO_BASE && id < IO_ID_DO_MAX) {
        outStatus->kind = IO_KIND_DIGITAL_OUT;
        outStatus->invalidReasons = IO_SENSOR_INVALID_NOT_SENSOR;
        return IO_ERR_TYPE_MISMATCH;
    }

    outStatus->invalidReasons = IO_SENSOR_INVALID_UNKNOWN_ID;
    return IO_ERR_UNKNOWN_ID;
}

IoStatus IOModule::ioListInvalidSensors_(IoId* outIds, uint8_t maxIds, uint8_t* outCount) const
{
    if (!outCount) return IO_ERR_INVALID_ARG;
    *outCount = 0U;

    uint8_t written = 0U;
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        IoSensorStatus st{};
        if (ioSensorStatus_((IoId)(IO_ID_AI_BASE + i), &st) != IO_OK) continue;
        if (!st.enabled || st.valid) continue;
        if (outIds && written < maxIds) outIds[written++] = st.id;
        if (*outCount < 0xFFU) ++(*outCount);
    }

    for (uint8_t logical = 0; logical < MAX_DIGITAL_INPUTS; ++logical) {
        IoSensorStatus st{};
        if (ioSensorStatus_((IoId)(IO_ID_DI_BASE + logical), &st) != IO_OK) continue;
        if (!st.enabled || st.valid) continue;
        if (outIds && written < maxIds) outIds[written++] = st.id;
        if (*outCount < 0xFFU) ++(*outCount);
    }

    return IO_OK;
}

const IOBindingPortSpec* IOModule::bindingPortSpec_(PhysicalPortId portId) const
{
    if (portId == IO_PORT_INVALID || !bindingPorts_ || bindingPortCount_ == 0) return nullptr;
    for (uint8_t i = 0; i < bindingPortCount_; ++i) {
        if (bindingPorts_[i].portId == portId) return &bindingPorts_[i];
    }
    return nullptr;
}

const IOExpanderSpec* IOModule::expanderSpec_(IOExpanderId expanderId) const
{
    if (expanderId == IO_EXPANDER_INVALID || expanderId >= IO_MAX_EXPANDERS) return nullptr;
    if (runtimeExpanders_[expanderId].spec) return runtimeExpanders_[expanderId].spec;
    if (!expanders_) return nullptr;
    for (uint8_t i = 0; i < expanderCount_; ++i) {
        if (expanders_[i].expanderId == expanderId) return &expanders_[i];
    }
    return nullptr;
}

IOExpanderConfig* IOModule::expanderConfig_(IOExpanderId expanderId)
{
    if (expanderId == IO_EXPANDER_INVALID || expanderId >= IO_MAX_EXPANDERS) return nullptr;
    return &expanderCfg_[expanderId];
}

const IOExpanderConfig* IOModule::expanderConfig_(IOExpanderId expanderId) const
{
    if (expanderId == IO_EXPANDER_INVALID || expanderId >= IO_MAX_EXPANDERS) return nullptr;
    return &expanderCfg_[expanderId];
}

bool IOModule::expanderEnabled_(IOExpanderId expanderId) const
{
    const IOExpanderConfig* cfg = expanderConfig_(expanderId);
    return cfg ? cfg->enabled : false;
}

bool IOModule::expanderUsable_(IOExpanderId expanderId) const
{
    if (expanderId == IO_EXPANDER_INVALID || expanderId >= IO_MAX_EXPANDERS) return false;
    return runtimeExpanders_[expanderId].configValid && expanderEnabled_(expanderId);
}

uint8_t IOModule::expanderAddress_(IOExpanderId expanderId) const
{
    return expanderId < IO_MAX_EXPANDERS ? expanderI2cAddresses_[expanderId] : 0;
}

uint8_t IOModule::expanderMaskDefault_(IOExpanderId expanderId) const
{
    const IOExpanderConfig* cfg = expanderConfig_(expanderId);
    return cfg ? cfg->maskDefault : 0;
}

bool IOModule::expanderOutputsInverted_(IOExpanderId expanderId) const
{
    const IOExpanderSpec* spec = expanderSpec_(expanderId);
    return spec ? spec->outputsInverted : false;
}

bool IOModule::validateExpanderTopology_()
{
    bool topologyValid = true;
    bool expanderIdSeen[IO_MAX_EXPANDERS] = {false};

    for (uint8_t i = 0; i < IO_MAX_EXPANDERS; ++i) {
        runtimeExpanders_[i].configValid = false;
    }

    if (expanderCount_ > 0U && !expanders_) {
        LOGE("IO expander topology is missing");
        return false;
    }

    for (uint8_t i = 0; i < expanderCount_; ++i) {
        const IOExpanderSpec& spec = expanders_[i];
        if (spec.expanderId >= IO_MAX_EXPANDERS) {
            LOGE("Invalid IO expander id=%u", (unsigned)spec.expanderId);
            topologyValid = false;
            continue;
        }
        if (expanderIdSeen[spec.expanderId]) {
            LOGE("Duplicate IO expander id=%u", (unsigned)spec.expanderId);
            runtimeExpanders_[spec.expanderId].configValid = false;
            topologyValid = false;
            continue;
        }
        expanderIdSeen[spec.expanderId] = true;
        runtimeExpanders_[spec.expanderId].spec = &spec;
        runtimeExpanders_[spec.expanderId].configValid =
            spec.kind == IO_EXPANDER_KIND_PCF8574 ||
            spec.kind == IO_EXPANDER_KIND_TCA9554 ||
            spec.kind == IO_EXPANDER_KIND_MCP23017;
        if (!runtimeExpanders_[spec.expanderId].configValid) {
            LOGE("Invalid IO expander kind=%u for id=%u",
                 (unsigned)spec.kind,
                 (unsigned)spec.expanderId);
            topologyValid = false;
        }
    }

    for (uint8_t i = 0; i < bindingPortCount_; ++i) {
        const IOBindingPortSpec& port = bindingPorts_[i];
        if (port.portId == IO_PORT_INVALID) {
            LOGE("Invalid binding port at index=%u", (unsigned)i);
            topologyValid = false;
            continue;
        }

        for (uint8_t previous = 0; previous < i; ++previous) {
            const IOBindingPortSpec& other = bindingPorts_[previous];
            if (other.portId == port.portId) {
                LOGE("Duplicate binding port id=%u", (unsigned)port.portId);
                topologyValid = false;
            }
        }

        uint8_t requiredKind = IO_EXPANDER_KIND_NONE;
        uint8_t maxChannel = 0;
        if (port.kind == IO_PORT_KIND_PCF8574_OUTPUT) {
            requiredKind = IO_EXPANDER_KIND_PCF8574;
            maxChannel = 7U;
        } else if (port.kind == IO_PORT_KIND_TCA9554_OUTPUT) {
            requiredKind = IO_EXPANDER_KIND_TCA9554;
            maxChannel = 7U;
        } else if (port.kind == IO_PORT_KIND_MCP23017_INPUT ||
                   port.kind == IO_PORT_KIND_MCP23017_OUTPUT) {
            requiredKind = IO_EXPANDER_KIND_MCP23017;
            maxChannel = 15U;
        }
        if (requiredKind == IO_EXPANDER_KIND_NONE) continue;

        const IOExpanderSpec* expander = expanderSpec_(port.expanderId);
        if (!expander || expander->kind != requiredKind || port.channel > maxChannel) {
            LOGE("Invalid binding port=%u kind=%u channel=%u expander=%u",
                 (unsigned)port.portId,
                 (unsigned)port.kind,
                 (unsigned)port.channel,
                 (unsigned)port.expanderId);
            topologyValid = false;
            continue;
        }

        for (uint8_t previous = 0; previous < i; ++previous) {
            const IOBindingPortSpec& other = bindingPorts_[previous];
            if (other.expanderId == port.expanderId &&
                other.channel == port.channel &&
                (other.kind == IO_PORT_KIND_PCF8574_OUTPUT ||
                 other.kind == IO_PORT_KIND_TCA9554_OUTPUT ||
                 other.kind == IO_PORT_KIND_MCP23017_INPUT ||
                 other.kind == IO_PORT_KIND_MCP23017_OUTPUT)) {
                LOGE("Duplicate expander resource expander=%u channel=%u ports=%u/%u",
                     (unsigned)port.expanderId,
                     (unsigned)port.channel,
                     (unsigned)other.portId,
                     (unsigned)port.portId);
                topologyValid = false;
            }
        }
    }

    return topologyValid;
}

bool IOModule::resolveAnalogBinding_(PhysicalPortId portId, uint8_t& sourceOut, uint8_t& channelOut, uint8_t& backendOut) const
{
    const IOBindingPortSpec* spec = bindingPortSpec_(portId);
    if (!spec) return false;

    // `sourceOut` identifies the shared physical provider, while `channelOut` selects the logical measurement.
    switch (spec->kind) {
        case IO_PORT_KIND_ADS_INTERNAL_SINGLE:
            sourceOut = IO_SRC_ADS_INTERNAL_SINGLE;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_ADS1115_INT;
            return true;
        case IO_PORT_KIND_ADS_EXTERNAL_DIFF:
            sourceOut = IO_SRC_ADS_EXTERNAL_DIFF;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_ADS1115_EXT_DIFF;
            return true;
        case IO_PORT_KIND_DS18_WATER:
            sourceOut = IO_SRC_DS18_WATER;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_DS18B20;
            return true;
        case IO_PORT_KIND_DS18_AIR:
            sourceOut = IO_SRC_DS18_AIR;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_DS18B20;
            return true;
        case IO_PORT_KIND_SHT40:
            sourceOut = IO_SRC_SHT40;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_SHT40;
            return channelOut <= 1U;
        case IO_PORT_KIND_BMP280:
            sourceOut = IO_SRC_BMP280;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_BMP280;
            return channelOut <= 1U;
        case IO_PORT_KIND_BME680:
            sourceOut = IO_SRC_BME680;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_BME680;
            return channelOut <= 3U;
        case IO_PORT_KIND_INA226:
            sourceOut = IO_SRC_INA226;
            channelOut = spec->channel;
            backendOut = IO_BACKEND_INA226;
            return channelOut <= 4U;
        case IO_PORT_KIND_MQTT_EXTERNAL:
            sourceOut = IO_SRC_MQTT_EXTERNAL;
            channelOut = 0U; // Bound to the logical slot when the provider is read.
            backendOut = IO_BACKEND_MQTT_EXTERNAL;
            return true;
        default:
            return false;
    }
}

bool IOModule::resolveDigitalInputBinding_(PhysicalPortId portId,
                                           uint8_t& pinOut,
                                           uint8_t& backendOut,
                                           uint8_t& channelOut,
                                           IOExpanderId& expanderOut) const
{
    const IOBindingPortSpec* spec = bindingPortSpec_(portId);
    if (!spec) return false;

    if (spec->kind == IO_PORT_KIND_GPIO_INPUT) {
        pinOut = spec->channel;
        backendOut = IO_BACKEND_GPIO;
        channelOut = spec->channel;
        expanderOut = IO_EXPANDER_INVALID;
        return true;
    }
    if (spec->kind == IO_PORT_KIND_MCP23017_INPUT) {
        if (spec->channel > 15U) return false;
        pinOut = 0U;
        backendOut = IO_BACKEND_MCP23017;
        channelOut = spec->channel;
        expanderOut = spec->expanderId;
        return true;
    }
    if (spec->kind == IO_PORT_KIND_MQTT_EXTERNAL) {
        pinOut = 0U;
        backendOut = IO_BACKEND_MQTT_EXTERNAL;
        channelOut = 0U;
        expanderOut = IO_EXPANDER_INVALID;
        return true;
    }
    return false;
}

bool IOModule::resolveDigitalOutputBinding_(PhysicalPortId portId,
                                            uint8_t& pinOut,
                                            uint8_t& backendOut,
                                            uint8_t& channelOut,
                                            IOExpanderId& expanderOut,
                                            bool& usesPcfOut,
                                            bool& usesTcaOut,
                                            bool& usesMcpOut) const
{
    const IOBindingPortSpec* spec = bindingPortSpec_(portId);
    if (!spec) return false;

    if (spec->kind == IO_PORT_KIND_GPIO_OUTPUT) {
        pinOut = spec->channel;
        backendOut = IO_BACKEND_GPIO;
        channelOut = spec->channel;
        expanderOut = IO_EXPANDER_INVALID;
        usesPcfOut = false;
        usesTcaOut = false;
        usesMcpOut = false;
        return true;
    }
    if (spec->kind == IO_PORT_KIND_PCF8574_OUTPUT) {
        pinOut = 0U;
        backendOut = IO_BACKEND_PCF8574;
        channelOut = spec->channel;
        expanderOut = spec->expanderId;
        usesPcfOut = true;
        usesTcaOut = false;
        usesMcpOut = false;
        return true;
    }
    if (spec->kind == IO_PORT_KIND_TCA9554_OUTPUT) {
        pinOut = 0U;
        backendOut = IO_BACKEND_TCA9554;
        channelOut = spec->channel;
        expanderOut = spec->expanderId;
        usesPcfOut = false;
        usesTcaOut = true;
        usesMcpOut = false;
        return true;
    }
    if (spec->kind == IO_PORT_KIND_MCP23017_OUTPUT) {
        if (spec->channel > 15U) return false;
        pinOut = 0U;
        backendOut = IO_BACKEND_MCP23017;
        channelOut = spec->channel;
        expanderOut = spec->expanderId;
        usesPcfOut = false;
        usesTcaOut = false;
        usesMcpOut = true;
        return true;
    }
    return false;
}

bool IOModule::resolveDsBusAddress_(OneWireBus* bus, const char* runtimeKey, uint8_t outAddr[8])
{
    if (!bus || !runtimeKey || !outAddr) return false;

    // A present probe can miss one search: give it several before concluding.
    constexpr uint8_t kMaxAttempts = 5U;
    constexpr uint32_t kRetryDelayMs = 10U;

    bus->begin();

    uint8_t cached[8]{};
    size_t len = 0U;
    const bool readOk = cfgSvc_ && cfgSvc_->readRuntimeBlob
        ? cfgSvc_->readRuntimeBlob(cfgSvc_->ctx, runtimeKey, cached, 8U, &len)
        : (cfgStore_ && cfgStore_->readRuntimeBlob(runtimeKey, cached, 8U, &len));
    const bool haveCached = readOk && len == 8U;

    uint8_t found[8]{};
    bool foundValid = false;
    uint8_t attempts = 0U;
    while (attempts < kMaxAttempts) {
        if (attempts++ > 0U) {
            vTaskDelay(pdMS_TO_TICKS(kRetryDelayMs));
            bus->rescan();
        }
        if (haveCached && bus->hasAddress(cached)) {
            memcpy(found, cached, sizeof(found));
            foundValid = true;
            break;
        }
        uint8_t candidate[8]{};
        if (bus->deviceCount() != 1U || !bus->getAddress(0, candidate)) continue;
        memcpy(found, candidate, sizeof(found));
        foundValid = true;
        // Another address replaces the known probe only after every attempt.
        if (!haveCached || memcmp(found, cached, sizeof(found)) == 0) break;
    }

    if (foundValid) {
        const bool changed = !haveCached || memcmp(found, cached, sizeof(found)) != 0;
        memcpy(outAddr, found, sizeof(found));
        char rom[24]{};
        formatDs18Address_(found, rom, sizeof(rom));
        if (haveCached && changed) {
            char previous[24]{};
            formatDs18Address_(cached, previous, sizeof(previous));
            LOGW("DS18B20 probe replaced key=%s GPIO=%d previous=%s", runtimeKey, bus->pin(), previous);
        }
        LOGI("DS18B20 resolved by scan key=%s GPIO=%d rom=%s count=%u",
             runtimeKey, bus->pin(), rom, (unsigned)attempts);
        if (changed && cfgSvc_ && cfgSvc_->writeRuntimeBlobAsync) {
            (void)cfgSvc_->writeRuntimeBlobAsync(cfgSvc_->ctx, runtimeKey, outAddr, 8U);
        }
        return true;
    }

    const uint8_t count = bus->deviceCount();
    if (count != 1U) {
        LOGW("DS18B20 scan unresolved key=%s GPIO=%d devices=%u expected=1 count=%u",
             runtimeKey,
             bus->pin(),
             (unsigned)count,
             (unsigned)attempts);
        for (uint8_t i = 0; i < count; ++i) {
            uint8_t found[8]{};
            if (!bus->getAddress(i, found)) continue;
            char rom[24]{};
            formatDs18Address_(found, rom, sizeof(rom));
            LOGW("DS18B20 scan key=%s GPIO=%d index=%u rom=%s",
                 runtimeKey,
                 bus->pin(),
                 (unsigned)i,
                 rom);
        }
        return false;
    }
    LOGW("DS18B20 scan failed to read address key=%s GPIO=%d count=%u",
         runtimeKey,
         bus->pin(),
         (unsigned)attempts);
    return false;
}

bool IOModule::configureRuntime_()
{
    if (runtimeReady_) return true;
    for (auto& address : analogI2cAddresses_) address = 0;
    for (auto& address : expanderI2cAddresses_) address = 0;
    if (!cfgData_.enabled) return false;
    LOGD("I/O init topology analog=%u digital_in=%u digital_out=%u",
         (unsigned)MAX_ANALOG_ENDPOINTS, (unsigned)MAX_DIGITAL_INPUTS, (unsigned)MAX_DIGITAL_OUTPUTS);
    if (!validateExpanderTopology_()) {
        LOGE("I/O topology validation failed");
        return false;
    }

    if (!dataStore_) {
        LOGD("I/O init stopped: DataStore unavailable");
        return false;
    }
    LOGD("I/O init topology valid; loading pulse checkpoint");
    pulseStorageReady_ = loadPulseCheckpoint_();
    if (!pulseStorageReady_) LOGE("Pulse checkpoint unavailable or corrupt; counters disabled");
    bool needAnalogSource[IO_SRC_SLOT_COUNT] = {false};

    // Discover all candidate devices before selecting or activating any endpoint.
    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!analogSlots_[i].used) continue;
        if (analogCfg_[i].sourceValue != VALUE_INVALID) continue;
        const auto& binding = analogCfg_[i].binding;
        for (PhysicalPortId port : {binding.primaryPort, binding.secondaryPort}) {
            uint8_t source, channel, backend;
            if (resolveAnalogBinding_(port, source, channel, backend)) needAnalogSource[source] = true;
        }
    }
    bool needI2c = false;
    for (uint8_t source = 0; source < IO_SRC_COUNT; ++source) { // Physical sources only.
        if (source != IO_SRC_DS18_WATER && source != IO_SRC_DS18_AIR)
            needI2c |= needAnalogSource[source];
    }
    needI2c |= cfgData_.sht40Enabled || cfgData_.bmp280Enabled || cfgData_.bme680Enabled || cfgData_.ina226Enabled;
    for (uint8_t i = 0; i < IO_MAX_EXPANDERS; ++i) needI2c |= expanderUsable_(i);
    if (needI2c) {
        if (i2cBus_) i2cBus_->begin(cfgData_.i2cSda, cfgData_.i2cScl);
        resolveI2cAddresses_(needAnalogSource);
    }
    auto detectProbe = [&](uint8_t source, OneWireBus* bus, const char* key, uint8_t* rom, bool& found) {
        if (!needAnalogSource[source] || found || !bus) return;
        found = resolveDsBusAddress_(bus, key, rom);
        analogPresence_[source] = found ? IOPortPresence::Present :
            (bus->deviceCount() == 0 ? IOPortPresence::Absent : IOPortPresence::DetectionFailed);
    };
    oneWireWaterAddrValid_ = oneWireAirAddrValid_ = false;
    for (unsigned attempt = 1; attempt <= 3; ++attempt) {
        if (attempt > 1) {
            delay(500);
            if (needAnalogSource[IO_SRC_DS18_WATER] && oneWireWater_ && !oneWireWaterAddrValid_) oneWireWater_->rescan();
            if (needAnalogSource[IO_SRC_DS18_AIR] && oneWireAir_ && !oneWireAirAddrValid_) oneWireAir_->rescan();
        }
        detectProbe(IO_SRC_DS18_WATER, oneWireWater_, NvsKeys::Io::DsRomWater, oneWireWaterAddr_, oneWireWaterAddrValid_);
        detectProbe(IO_SRC_DS18_AIR, oneWireAir_, NvsKeys::Io::DsRomAir, oneWireAirAddr_, oneWireAirAddrValid_);
        LOGI("DS18B20 boot attempt=%u water=%u air=%u", attempt, unsigned(oneWireWaterAddrValid_), unsigned(oneWireAirAddrValid_));
        if ((!needAnalogSource[IO_SRC_DS18_WATER] || oneWireWaterAddrValid_) &&
            (!needAnalogSource[IO_SRC_DS18_AIR] || oneWireAirAddrValid_)) break;
    }
    if (needI2c) awaitI2cStartupReadiness_();
    resolveBootBindings_();
    validateResolvedResources_();
    for (auto& needed : needAnalogSource) needed = false;

    for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i) {
        if (!analogSlots_[i].used) continue;
        analogSlots_[i].sourceValue = analogCfg_[i].sourceValue;
        analogSlots_[i].ioId = (IoId)(IO_ID_AI_BASE + i);
        analogSlots_[i].source = IO_ANALOG_SOURCE_INVALID;
        analogSlots_[i].channel = 0U;
        analogSlots_[i].backend = IO_BACKEND_GPIO;
        analogSlots_[i].lastSampleSeqValid = false;
        analogSlots_[i].lastSampleSeq = 0;
        analogSlots_[i].lastRoundedValid = false;
        analogSlots_[i].lastRounded = 0.0f;

        if (i < ANALOG_CFG_SLOTS) {
            snprintf(analogSlots_[i].def.id, sizeof(analogSlots_[i].def.id), "a%02u", (unsigned)i);
            analogSlots_[i].def.binding = analogCfg_[i].binding;
            analogSlots_[i].def.c0 = analogSlots_[i].binding.selection == IOBindingSelection::Secondary
                ? analogCfg_[i].secondaryC0 : analogCfg_[i].c0;
            analogSlots_[i].def.c1 = analogSlots_[i].binding.selection == IOBindingSelection::Secondary
                ? analogCfg_[i].secondaryC1 : analogCfg_[i].c1;
            analogSlots_[i].def.precision = analogCfg_[i].precision;

            uint8_t source = IO_ANALOG_SOURCE_INVALID;
            uint8_t channel = 0U;
            uint8_t backend = IO_BACKEND_GPIO;
            if (resolveAnalogBinding_(analogSlots_[i].binding.port, source, channel, backend)) {
                analogSlots_[i].source = source;
                analogSlots_[i].channel = channel;
                analogSlots_[i].backend = backend;
                if (source == IO_SRC_MQTT_EXTERNAL) {
                    // The provider is addressed by logical analog slot.
                    analogSlots_[i].channel = i;
                    if (!mqttInputs_.add(IOMqttInputBridge::Kind::Analog, i, analogCfg_[i].mqtt))
                        LOGW("MQTT input a%02u: table full", (unsigned)i);
                }
            } else if (analogSlots_[i].binding.port != IO_PORT_INVALID) {
                LOGW("Analog %s unresolved binding_port=%u",
                     analogSlots_[i].def.id,
                     (unsigned)analogSlots_[i].binding.port);
            }

            if (i < 3 && analogSlots_[i].source != IO_ANALOG_SOURCE_INVALID) {
                LOGI("Analog map %s binding_port=%u source=%u channel=%u",
                     analogSlots_[i].def.id,
                     (unsigned)analogSlots_[i].binding.port,
                     (unsigned)analogSlots_[i].source,
                     (unsigned)analogSlots_[i].channel);
            }
        }

        const bool internal = InternalAnalogSources::contains(analogSlots_[i].sourceValue);
        if (!internal && analogSlots_[i].source >= IO_SRC_SLOT_COUNT) continue;
        if (internal) analogSlots_[i].backend = IO_BACKEND_INTERNAL_VALUE;
        else needAnalogSource[analogSlots_[i].source] = true;

        ValueMetadata analogMeta{};
        analogMeta.precision = analogSlots_[i].def.precision;
        const char* displayUnit = internal
            ? InternalAnalogSources::unit(analogSlots_[i].sourceValue)
            : analogCfg_[i].unit;
        // Generic analog slots can have an empty unit. Inherit the physical
        // sensor's unit for humidity and pressure, but never replace an
        // explicitly configured unit.
        if (!internal && (!displayUnit || displayUnit[0] == '\0')) {
            const uint8_t backend = analogSlots_[i].backend;
            const uint8_t channel = analogSlots_[i].channel;
            if (channel == 1U &&
                (backend == IO_BACKEND_SHT40 || backend == IO_BACKEND_BME680)) {
                displayUnit = "%";
            } else if ((backend == IO_BACKEND_BMP280 && channel == 1U) ||
                       (backend == IO_BACKEND_BME680 && channel == 2U)) {
                // Both drivers convert pressure from Pa to hPa on sampling.
                displayUnit = "hPa";
            }
        }
        setValueUnit(analogMeta.displayUnit, displayUnit);
        if (!dataStore_->values.define(ValueIds::Analog + i, analogMeta)) return false;
        dataStore_->values.setName(ValueIds::Analog + i, analogCfg_[i].name);
        analogSlots_[i].endpoint = allocAnalogEndpoint_(analogSlots_[i].def.id);
        if (!analogSlots_[i].endpoint) continue;
        if (!registry_.add(analogSlots_[i].endpoint, analogSlots_[i].ioId)) {
            LOGE("I/O registry full while adding analog endpoint id=%s count=%u capacity=%u",
                 analogSlots_[i].def.id,
                 (unsigned)registry_.count(),
                 (unsigned)IO_REGISTRY_MAX_ENDPOINTS);
            return false;
        }
    }

    bool tcaPreserveStartup[IO_MAX_EXPANDERS] = {false};
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        const auto& slot = digitalSlots_[i];
        if (!slot.used || slot.kind != DIGITAL_SLOT_OUTPUT) continue;
        const auto* port = bindingPortSpec_(slot.binding.port);
        if (port && port->kind == IO_PORT_KIND_TCA9554_OUTPUT &&
            !outputOwners_[slot.logicalIdx] && digitalCfg_[slot.logicalIdx].retainOnWarmReboot) {
            tcaPreserveStartup[port->expanderId] = true;
        }
    }

    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        if (!digitalSlots_[i].used) continue;
        DigitalSlot& s = digitalSlots_[i];
        s.owner = this;
        s.ioId = (s.kind == DIGITAL_SLOT_OUTPUT)
                   ? (IoId)(IO_ID_DO_BASE + s.logicalIdx)
                   : (IoId)(IO_ID_DI_BASE + s.logicalIdx);

        if (s.kind == DIGITAL_SLOT_INPUT) {
            const uint8_t cfgIdx = s.logicalIdx;
            if (cfgIdx < MAX_DIGITAL_INPUTS) {
                if (digitalInCfg_[cfgIdx].name[0] != '\0') {
                    strncpy(s.inDef.id, digitalInCfg_[cfgIdx].name, sizeof(s.inDef.id) - 1);
                    s.inDef.id[sizeof(s.inDef.id) - 1] = '\0';
                }
                s.inDef.binding = digitalInCfg_[cfgIdx].binding;
                s.inDef.activeHigh = digitalInCfg_[cfgIdx].activeHigh;
                uint8_t pull = digitalInCfg_[cfgIdx].pullMode;
                if (pull > IO_PULL_DOWN) pull = IO_PULL_NONE;
                s.inDef.pullMode = pull;
                s.inDef.mode = digitalInCfg_[cfgIdx].mode;
                s.inDef.edgeMode = digitalInCfg_[cfgIdx].edgeMode;
                s.inDef.counterDebounceUs = counterDebounceUsFromConfigLocal(digitalInCfg_[cfgIdx].counterDebounceUs);
            }

            snprintf(s.endpointId, sizeof(s.endpointId), "i%02u", (unsigned)s.logicalIdx);
            uint8_t pin = 0U;
            uint8_t backend = IO_BACKEND_GPIO;
            uint8_t channel = 0U;
            IOExpanderId expanderId = IO_EXPANDER_INVALID;
            if (!resolveDigitalInputBinding_(s.binding.port, pin, backend, channel, expanderId)) {
                if (s.binding.port != IO_PORT_INVALID) {
                    LOGW("Digital input %s unresolved binding_port=%u",
                         s.endpointId,
                         (unsigned)s.binding.port);
                }
                continue;
            }
            s.backend = backend;
            s.channel = channel;
            s.expanderId = expanderId;
            // Both edge-counting modes need a GPIO-backed PCNT driver.
            // An I2C expander's pin driver must never be cast as a counter.
            if (s.inDef.mode != IO_DIGITAL_INPUT_STATE && backend != IO_BACKEND_GPIO) {
                LOGW("Digital input %s mode=%u requires GPIO PCNT backend=%u",
                     s.endpointId, (unsigned)s.inDef.mode, (unsigned)backend);
                continue;
            }
            if (backend == IO_BACKEND_MQTT_EXTERNAL) {
                if (!mqttInputs_.add(IOMqttInputBridge::Kind::State, s.logicalIdx, digitalInCfg_[s.logicalIdx].mqtt)) {
                    LOGW("MQTT input %s: table full", s.endpointId);
                    continue;
                }
                s.provider = mqttInputs_.stateProvider(s.logicalIdx);
                if (!s.provider.isBound()) continue;
            } else {
                IDigitalPinDriver* driver = nullptr;
                IDigitalCounterDriver* counterDriver = nullptr;
                if (backend == IO_BACKEND_MCP23017) {
                    Mcp23017Driver* mcp = beginMcpExpander_(s.expanderId);
                    if (!mcp) {
                        LOGW("Digital input %s requires MCP23017 expander=%u but it is unavailable",
                             s.endpointId,
                             (unsigned)s.expanderId);
                        continue;
                    }
                    driver = allocMcpBitDriver_(s.endpointId, mcp, channel, s.inDef.activeHigh, false, s.inDef.pullMode);
                } else {
                    counterDriver = allocGpioDriver_(
                        s.endpointId,
                        pin,
                        false,
                        s.inDef.activeHigh,
                        s.inDef.pullMode,
                        s.inDef.mode != IO_DIGITAL_INPUT_STATE,
                        s.inDef.edgeMode,
                        s.inDef.counterDebounceUs,
                        s.inDef.mode == IO_DIGITAL_INPUT_PULSES_PER_MINUTE ||
                        (s.inDef.mode == IO_DIGITAL_INPUT_COUNTER && s.logicalIdx == 1U)
                    );
                    driver = counterDriver;
                }
                if (!driver) {
                    LOGW("Digital input %s driver alloc failed pin=%u binding_port=%u mode=%u debounce_us=%lu",
                         s.endpointId,
                         (unsigned)pin,
                         (unsigned)s.binding.port,
                         (unsigned)s.inDef.mode,
                         (unsigned long)s.inDef.counterDebounceUs);
                    continue;
                }

                if (s.inDef.mode == IO_DIGITAL_INPUT_COUNTER && !pulseStorageReady_) continue;
                s.provider = makeDigitalProvider(driver);
                if (!s.provider.begin()) {
                    LOGW("Digital input %s driver begin failed id=%s pin=%u binding_port=%u mode=%u debounce_us=%lu",
                         s.endpointId,
                         driver->id() ? driver->id() : "?",
                         (unsigned)pin,
                         (unsigned)s.binding.port,
                         (unsigned)s.inDef.mode,
                         (unsigned long)s.inDef.counterDebounceUs);
                    continue;
                }
            }

            const uint8_t valueType = (s.inDef.mode != IO_DIGITAL_INPUT_STATE) ? IO_EP_VALUE_FLOAT : IO_EP_VALUE_BOOL;
            s.endpoint = allocDigitalSensorEndpoint_(s.endpointId, valueType);
            if (!s.endpoint) continue;
            if (s.inDef.mode == IO_DIGITAL_INPUT_COUNTER) {
                s.pulse.restore(pulsePersisted_.count[s.logicalIdx], pulsePersisted_.generation[s.logicalIdx], millis());
                s.counterResetSeen = digitalInCfg_[s.logicalIdx].counterReset;
                if (s.counterResetSeen != pulsePersisted_.resetToken[s.logicalIdx])
                    s.pulse.reset(0, s.pulse.generation + 1, millis());
                const ValueMetadata countMeta{ValueType::UInt64, AggregationMode::Counter, ValueUnit::Pulse};
                ValueMetadata rateMeta{ValueType::Float, AggregationMode::Rate, ValueUnit::PulsePerMinute};
                setValueUnit(rateMeta.displayUnit, "imp/min");
                rateMeta.precision = kPulseRateDisplayPrecision;
                const double scale = digitalInCfg_[s.logicalIdx].c0;
                if (!dataStore_->values.define(ValueIds::Digital + s.logicalIdx, countMeta) ||
                    !dataStore_->values.define(ValueIds::PulseRate + s.logicalIdx, rateMeta) ||
                    !dataStore_->values.defineAffine(ValueIds::Total + s.logicalIdx, ValueIds::Digital + s.logicalIdx, scale, 0, AggregationMode::Counter) ||
                    !dataStore_->values.defineAffine(ValueIds::ConvertedRate + s.logicalIdx, ValueIds::PulseRate + s.logicalIdx, scale, 0, AggregationMode::Rate)) return false;
                // Mode 1 derived values have no precision by default. Apply the
                // configured decimal count to iXX.flow without rounding its stored value.
                s.appliedFlowPrecision = (int8_t)sanitizeAnalogPrecision_(digitalInCfg_[s.logicalIdx].precision);
                dataStore_->values.setPrecision(ValueIds::ConvertedRate + s.logicalIdx, s.appliedFlowPrecision);
            } else if (s.inDef.mode == IO_DIGITAL_INPUT_PULSES_PER_MINUTE) {
                // Rate-only path: not even a ValueIds::Digital count is defined.
                ValueMetadata rateMeta{ValueType::Float, AggregationMode::Rate, ValueUnit::PulsePerMinute};
                setValueUnit(rateMeta.displayUnit, "imp/min");
                rateMeta.precision = kPulseRateDisplayPrecision;
                rateMeta.maxAgeMs = 3000U;
                ValueMetadata flowMeta{ValueType::Double, AggregationMode::Rate};
                const auto& cfg = digitalInCfg_[s.logicalIdx];
                setValueUnit(flowMeta.displayUnit, pulseFlowUnitText(cfg.flowUnit));
                flowMeta.maxAgeMs = 3000U;  // Invalid if I/O sampling stops.
                flowMeta.precision = sanitizeAnalogPrecision_(cfg.precision);
                if (!dataStore_->values.define(ValueIds::PulseRate + s.logicalIdx, rateMeta) ||
                    !dataStore_->values.define(ValueIds::ConvertedRate + s.logicalIdx, flowMeta))
                    return false;
                s.appliedFlowPrecision = flowMeta.precision;
                s.appliedFlowUnit = cfg.flowUnit;
                // Reuse the physical input's configured name on its flow value.
                // E.g. I05 "Flow Meter" remains selectable on TFT and Web when
                // i05.state (mode 0) is replaced by i05.flow (mode 2).
                if (cfg.name[0] != '\0')
                    dataStore_->values.setName(ValueIds::ConvertedRate + s.logicalIdx, cfg.name);
            } else {
                ValueMetadata stateMeta{}; stateMeta.type = ValueType::Bool; stateMeta.maxAgeMs = 5000;
                if (!dataStore_->values.define(ValueIds::DigitalState + s.logicalIdx, stateMeta)) return false;
                dataStore_->values.setName(ValueIds::DigitalState + s.logicalIdx, digitalInCfg_[s.logicalIdx].name);
            }
            if (!registry_.add(s.endpoint, s.ioId)) {
                LOGE("I/O registry full while adding digital input id=%s count=%u capacity=%u",
                     s.endpointId,
                     (unsigned)registry_.count(),
                     (unsigned)IO_REGISTRY_MAX_ENDPOINTS);
                return false;
            }
            (void)processDigitalInputDefinition_(i, millis());
            continue;
        }

        const uint8_t cfgIdx = s.logicalIdx;
        if (cfgIdx < DIGITAL_CFG_SLOTS) {
            snprintf(s.outDef.id, sizeof(s.outDef.id), "d%02u", (unsigned)cfgIdx);
            s.outDef.binding = digitalCfg_[cfgIdx].binding;
            s.outDef.activeHigh = digitalCfg_[cfgIdx].activeHigh;
            s.outDef.initialOn = digitalCfg_[cfgIdx].initialOn;
            s.outDef.retainOnWarmReboot = digitalCfg_[cfgIdx].retainOnWarmReboot;
            s.outDef.momentary = digitalCfg_[cfgIdx].momentary;
            // Early reservations precede port initialization. The separate
            // equipment startup policy still comes from digitalCfg_.
            if (outputOwners_[cfgIdx]) {
                s.outDef.initialOn = false;
                s.outDef.retainOnWarmReboot = false;
            }
            int32_t p = digitalCfg_[cfgIdx].pulseMs;
            if (p <= 0) p = 500;
            if (p > 60000) p = 60000;
            s.outDef.pulseMs = (uint16_t)p;
        } else {
            snprintf(s.outDef.id, sizeof(s.outDef.id), "d%02u", (unsigned)s.logicalIdx);
        }

        strncpy(s.endpointId, s.outDef.id, sizeof(s.endpointId) - 1);
        s.endpointId[sizeof(s.endpointId) - 1] = '\0';

        uint8_t pin = 0U;
        uint8_t backend = IO_BACKEND_GPIO;
        uint8_t channel = 0U;
        IOExpanderId expanderId = IO_EXPANDER_INVALID;
        bool usesPcfOut = false;
        bool usesTcaOut = false;
        bool usesMcpOut = false;
        if (!resolveDigitalOutputBinding_(s.binding.port, pin, backend, channel, expanderId, usesPcfOut, usesTcaOut, usesMcpOut)) {
            if (s.binding.port != IO_PORT_INVALID) {
                LOGW("Digital output %s unresolved binding_port=%u",
                     s.endpointId,
                     (unsigned)s.binding.port);
            }
            continue;
        }
        s.backend = backend;
        s.channel = channel;
        s.expanderId = expanderId;
        if (s.outDef.retainOnWarmReboot && !usesTcaOut) {
            LOGW("Digital output %s retain_on_warm_reboot ignored: backend is not TCA9554", s.endpointId);
        }

        IDigitalPinDriver* driver = nullptr;
        const bool effectiveActiveHigh = (usesPcfOut || usesTcaOut || usesMcpOut)
            ? (s.outDef.activeHigh != expanderOutputsInverted_(s.expanderId))
            : s.outDef.activeHigh;
        if (usesPcfOut) {
            IMaskOutputDriver* pcf = beginMaskExpander_(s.expanderId, IO_EXPANDER_KIND_PCF8574, false);
            if (!pcf) {
                LOGW("Digital output %s requires PCF8574 expander=%u but it is unavailable",
                     s.endpointId,
                     (unsigned)s.expanderId);
                continue;
            }
            driver = allocPcfBitDriver_(s.outDef.id, static_cast<Pcf8574Driver*>(pcf), channel, effectiveActiveHigh);
        } else if (usesTcaOut) {
            IMaskOutputDriver* tca = beginMaskExpander_(s.expanderId,
                                                        IO_EXPANDER_KIND_TCA9554,
                                                        s.expanderId < IO_MAX_EXPANDERS && tcaPreserveStartup[s.expanderId]);
            if (!tca) {
                LOGW("Digital output %s requires TCA9554 expander=%u but it is unavailable",
                     s.endpointId,
                     (unsigned)s.expanderId);
                continue;
            }
            driver = allocTcaBitDriver_(s.outDef.id, static_cast<Tca9554Driver*>(tca), channel, effectiveActiveHigh);
        } else if (usesMcpOut) {
            Mcp23017Driver* mcp = beginMcpExpander_(s.expanderId);
            if (!mcp) {
                LOGW("Digital output %s requires MCP23017 expander=%u but it is unavailable",
                     s.endpointId,
                     (unsigned)s.expanderId);
                continue;
            }
            driver = allocMcpBitDriver_(s.outDef.id, mcp, channel, effectiveActiveHigh, true);
        } else {
            driver = allocGpioDriver_(s.outDef.id, pin, true, effectiveActiveHigh);
        }
        if (!driver) continue;

        s.provider = makeDigitalProvider(driver);
        if (!s.provider.begin()) continue;
        s.pulseArmed = false;
        s.pulseDeadlineMs = 0;

        s.endpoint = static_cast<IOEndpoint*>(allocDigitalActuatorEndpoint_(
            s.outDef.id,
            &IOModule::writeDigitalOut_,
            &s
        ));
        if (!s.endpoint) continue;
        if (!registry_.add(s.endpoint, s.ioId)) {
            LOGE("I/O registry full while adding digital output id=%s count=%u capacity=%u",
                 s.endpointId,
                 (unsigned)registry_.count(),
                 (unsigned)IO_REGISTRY_MAX_ENDPOINTS);
            return false;
        }

        bool actualOn = s.outDef.initialOn;
        const bool preserveStartup =
            usesTcaOut && s.outDef.retainOnWarmReboot;
        if (preserveStartup) {
            if (!s.provider.read(actualOn)) {
                LOGW("Digital output %s startup state adoption failed", s.endpointId);
            }
        } else {
            (void)s.provider.write(s.outDef.initialOn);
            actualOn = s.outDef.initialOn;
        }

        const uint32_t nowMs = millis();
        static_cast<DigitalActuatorEndpoint*>(s.endpoint)->adoptValue(actualOn, nowMs);
        if (dataStore_) {
            uint8_t rtIdx = 0;
            if ((rtIdx = s.endpoint->runtimeIndex) < IO_MAX_ENDPOINTS) {
                dataStore_->values.setName(SerialEquipmentValues::id(s.logicalIdx, EquipmentMetric::OutputState), digitalCfg_[s.logicalIdx].name);
                ValueNumber state{}; state.b = actualOn;
                dataStore_->values.write(SerialEquipmentValues::id(s.logicalIdx, EquipmentMetric::OutputState), state, esp_timer_get_time() / 1000ULL);
                (void)setIoEndpointBool(*dataStore_, rtIdx, actualOn, nowMs);
            }
        }
        markIoCycleChanged_(s.ioId);
    }

    Ads1115DriverConfig adsInternalCfg{};
    adsInternalCfg.address = analogI2cAddresses_[IO_SRC_ADS_INTERNAL_SINGLE];
    adsInternalCfg.gain = (uint8_t)cfgData_.adsGain;
    adsInternalCfg.dataRate = (uint8_t)cfgData_.adsRate;
    adsInternalCfg.pollMs = (cfgData_.adsPollMs < 20) ? 20 : (uint32_t)cfgData_.adsPollMs;
    adsInternalCfg.differentialPairs = false;

    Ads1115DriverConfig adsExternalCfg = adsInternalCfg;
    adsExternalCfg.address = analogI2cAddresses_[IO_SRC_ADS_EXTERNAL_DIFF];
    adsExternalCfg.differentialPairs = true;

    if (needAnalogSource[IO_SRC_ADS_INTERNAL_SINGLE] && analogI2cAddresses_[IO_SRC_ADS_INTERNAL_SINGLE] != 0) {
        IAnalogSourceDriver* driver = allocAdsDriver_("ads_internal", i2cBus_, adsInternalCfg);
        if (!driver) {
            LOGW("ADS internal pool exhausted");
        } else
        if (!makeAnalogProvider(driver).begin()) {
            LOGW("ADS internal not detected at 0x%02X", analogI2cAddresses_[IO_SRC_ADS_INTERNAL_SINGLE]);
        } else {
            analogProviders_[IO_SRC_ADS_INTERNAL_SINGLE] = makeAnalogProvider(driver);
            if (analogI2cAddresses_[IO_SRC_ADS_INTERNAL_SINGLE] == 0x49) {
                LOGI("ADS1115 found at 0x49 (internal)");
            }
        }
    }

    if (needAnalogSource[IO_SRC_ADS_EXTERNAL_DIFF] && analogI2cAddresses_[IO_SRC_ADS_EXTERNAL_DIFF] != 0) {
        IAnalogSourceDriver* driver = allocAdsDriver_("ads_external", i2cBus_, adsExternalCfg);
        if (!driver) {
            LOGW("ADS external pool exhausted");
        } else
        if (!makeAnalogProvider(driver).begin()) {
            LOGW("ADS external not detected at 0x%02X", analogI2cAddresses_[IO_SRC_ADS_EXTERNAL_DIFF]);
        } else {
            analogProviders_[IO_SRC_ADS_EXTERNAL_DIFF] = makeAnalogProvider(driver);
            if (analogI2cAddresses_[IO_SRC_ADS_EXTERNAL_DIFF] == 0x49) {
                LOGI("ADS1115 found at 0x49 (external)");
            }
        }
    }

    const Ds18b20DriverConfig dsCfg{cfgData_.dsPollMs > 0 ? uint32_t(cfgData_.dsPollMs) : 0U};
    const uint32_t dsPeriodMs = dsCfg.periodMs();
    const struct {
        IOAnalogSource source;
        OneWireBus* bus;
        const uint8_t* address;
        const char* name;
    } dsBindings[kDsProbeCapacity] = {
        {IO_SRC_DS18_WATER, oneWireWater_, oneWireWaterAddrValid_ ? oneWireWaterAddr_ : nullptr, "ds18_water"},
        {IO_SRC_DS18_AIR, oneWireAir_, oneWireAirAddrValid_ ? oneWireAirAddr_ : nullptr, "ds18_air"},
    };
    for (const auto& binding : dsBindings) {
        if (!needAnalogSource[binding.source] || !binding.bus) continue;
        if (!binding.address) {
            LOGW("No resolvable DS18B20 found source=%u OneWire GPIO=%d",
                 (unsigned)binding.source, binding.bus->pin());
            continue;
        }
        auto* driver = allocDsDriver_(binding.name, binding.bus, binding.address, dsCfg);
        if (!driver) {
            LOGW("DS18 driver pool exhausted source=%u", (unsigned)binding.source);
            continue;
        }
        const auto provider = makeAnalogProvider(driver);
        if (provider.begin()) {
            analogProviders_[binding.source] = provider;
            DsProbe& probe = dsProbes_[dsProbeCount_++];
            probe.driver = driver;
            probe.source = binding.source;
        }
    }

    if (needAnalogSource[IO_SRC_SHT40]) {
        if (!cfgData_.sht40Enabled) {
            LOGW("SHT40 required by analog slots but disabled");
        } else if (analogI2cAddresses_[IO_SRC_SHT40] != 0) {
            Sht40DriverConfig shtCfg{};
            shtCfg.address = analogI2cAddresses_[IO_SRC_SHT40];
            shtCfg.pollMs = (cfgData_.sht40PollMs < 250) ? 250U : (uint32_t)cfgData_.sht40PollMs;

            IAnalogSourceDriver* driver = allocSht40Driver_("sht40", i2cBus_, shtCfg);
            if (!driver) {
                LOGW("SHT40 pool exhausted");
            } else {
                IOAnalogProvider provider = makeAnalogProvider(driver);
                if (provider.begin()) {
                    analogProviders_[IO_SRC_SHT40] = provider;
                }
            }
        }
    }

    if (needAnalogSource[IO_SRC_BMP280]) {
        if (!cfgData_.bmp280Enabled) {
            LOGW("BMP280 required by analog slots but disabled");
        } else if (analogI2cAddresses_[IO_SRC_BMP280] != 0) {
            Bmp280DriverConfig bmpCfg{};
            bmpCfg.address = analogI2cAddresses_[IO_SRC_BMP280];
            bmpCfg.pollMs = (cfgData_.bmp280PollMs < 100) ? 100U : (uint32_t)cfgData_.bmp280PollMs;

            IAnalogSourceDriver* driver = allocBmp280Driver_("bmp280", i2cBus_, bmpCfg);
            if (!driver) {
                LOGW("BMP280 pool exhausted");
            } else {
                IOAnalogProvider provider = makeAnalogProvider(driver);
                if (provider.begin()) {
                    analogProviders_[IO_SRC_BMP280] = provider;
                }
            }
        }
    }

    if (needAnalogSource[IO_SRC_BME680]) {
        if (!cfgData_.bme680Enabled) {
            LOGW("BME680 required by analog slots but disabled");
        } else if (analogI2cAddresses_[IO_SRC_BME680] != 0) {
            Bme680DriverConfig bmeCfg{};
            bmeCfg.address = analogI2cAddresses_[IO_SRC_BME680];
            bmeCfg.pollMs = (cfgData_.bme680PollMs < 250) ? 250U : (uint32_t)cfgData_.bme680PollMs;

            IAnalogSourceDriver* driver = allocBme680Driver_("bme680", i2cBus_, bmeCfg);
            if (!driver) {
                LOGW("BME680 pool exhausted");
            } else {
                IOAnalogProvider provider = makeAnalogProvider(driver);
                if (provider.begin()) {
                    analogProviders_[IO_SRC_BME680] = provider;
                }
            }
        }
    }

    if (needAnalogSource[IO_SRC_INA226]) {
        if (!cfgData_.ina226Enabled) {
            LOGW("INA226 required by analog slots but disabled");
        } else if (analogI2cAddresses_[IO_SRC_INA226] != 0) {
            Ina226DriverConfig inaCfg{};
            inaCfg.address = analogI2cAddresses_[IO_SRC_INA226];
            inaCfg.pollMs = (cfgData_.ina226PollMs < 100) ? 100U : (uint32_t)cfgData_.ina226PollMs;
            inaCfg.shuntOhms = (cfgData_.ina226ShuntOhms > 0.0f) ? cfgData_.ina226ShuntOhms : 0.1f;

            IAnalogSourceDriver* driver = allocIna226Driver_("ina226", i2cBus_, inaCfg);
            if (!driver) {
                LOGW("INA226 pool exhausted");
            } else {
                IOAnalogProvider provider = makeAnalogProvider(driver);
                if (provider.begin()) {
                    analogProviders_[IO_SRC_INA226] = provider;
                }
            }
        }
    }

    IOScheduledJob internalJob{};
    internalJob.id = "internal_analog";
    internalJob.periodMs = 250;
    internalJob.ctx = this;
    internalJob.fn = [](void* ctx, uint32_t nowMs) {
        auto* self = static_cast<IOModule*>(ctx);
        if (!self->runtimeReady_) return false;
        for (uint8_t i = 0; i < MAX_ANALOG_ENDPOINTS; ++i)
            if (self->analogSlots_[i].sourceValue != VALUE_INVALID) self->processAnalogDefinition_(i, nowMs);
        return true;
    };
    if (!scheduler_.add(internalJob)) return false;

    IOScheduledJob adsJob{};
    adsJob.id = "ads_fast";
    adsJob.periodMs = (cfgData_.adsPollMs < 20) ? 20 : (uint32_t)cfgData_.adsPollMs;
    adsJob.fn = &IOModule::tickFastAds_;
    adsJob.ctx = this;
    scheduler_.add(adsJob);

    const bool needI2cAnalogJob = needAnalogSource[IO_SRC_SHT40]
        || needAnalogSource[IO_SRC_BMP280]
        || needAnalogSource[IO_SRC_BME680]
        || needAnalogSource[IO_SRC_INA226];
    IOScheduledJob i2cAnalogJob{};
    if (needI2cAnalogJob) {
        i2cAnalogJob.id = "i2c_analog";
        i2cAnalogJob.periodMs = 20U;
        i2cAnalogJob.fn = &IOModule::tickI2cAnalogs_;
        i2cAnalogJob.ctx = this;
        scheduler_.add(i2cAnalogJob);
    }

    if (mqttInputs_.count() != 0U) {
        analogProviders_[IO_SRC_MQTT_EXTERNAL] = mqttInputs_.analogProvider();
        IOScheduledJob mqttJob{};
        mqttJob.id = "mqtt_in";
        mqttJob.periodMs = 250U;
        mqttJob.fn = &IOModule::tickMqttInputs_;
        mqttJob.ctx = this;
        // Never abort I/O startup for this optional source: inputs simply stay unavailable.
        if (!scheduler_.add(mqttJob)) LOGW("MQTT inputs job unavailable");
    }

    IOScheduledJob dinJob{};
    dinJob.id = "din_poll";
    dinJob.periodMs = (cfgData_.digitalPollMs < 20) ? 20 : (uint32_t)cfgData_.digitalPollMs;
    dinJob.fn = &IOModule::tickDigitalInputs_;
    dinJob.ctx = this;
    scheduler_.add(dinJob);

    if (dsProbeCount_ != 0U) {
        const uint32_t nowMs = millis();
        for (uint8_t i = 0; i < dsProbeCount_; ++i) {
            dsProbes_[i].driver->scheduleFirstConversion(nowMs, i * (dsPeriodMs / 2U));
        }
        // Check probe deadlines each IO cycle, after the other acquisition jobs.
        IOScheduledJob dsJob{};
        dsJob.id = "ds_slow";
        dsJob.periodMs = 1U;
        dsJob.fn = &IOModule::tickSlowDs_;
        dsJob.ctx = this;
        if (!scheduler_.add(dsJob)) return false;
    }

    for (auto& output : analogOutputs_) {
        if (output.write && !registry_.add(&output.endpoint, output.meta.id)) return false;
    }
    if (valueConfig_ && !valueConfig_->resolve(dataStore_->values)) {
        // A corrupt/obsolete saved graph must not stop physical acquisition.
        // The complete graph is rejected; no per-expression fallback is installed.
        LOGE("Derived values unavailable: invalid graph or source; physical IO remains active");
    }
    for (ValueId id = ValueIds::Derived; id < ValueIds::Derived + ValueIds::DerivedCapacity; ++id) {
        ValueSnapshot value;
        if (dataStore_->publishHa(id) && dataStore_->values.read(id, value)) valueRoutes_[valueRouteCount_++] = id;
    }
    runtimeReady_ = true;
    LOGI("I/O ready (ads=%ldms ds=%lums ds_probes=%u i2c_ai=%s din=%ldms endpoints=%u)",
         (long)adsJob.periodMs, (unsigned long)dsPeriodMs, (unsigned)dsProbeCount_,
         needI2cAnalogJob ? "20ms" : "off", (long)dinJob.periodMs,
         (unsigned)registry_.count());

    return true;
}

void IOModule::pollPulseOutputs_(uint32_t nowMs)
{
    for (uint8_t i = 0; i < MAX_DIGITAL_SLOTS; ++i) {
        DigitalSlot& s = digitalSlots_[i];
        if (!s.used || s.kind != DIGITAL_SLOT_OUTPUT) continue;
        if (!s.outDef.momentary || !s.pulseArmed || !s.provider.isBound()) continue;
        if ((int32_t)(nowMs - s.pulseDeadlineMs) < 0) continue;
        (void)s.provider.write(false);
        s.pulseArmed = false;
    }
}

AnalogSensorEndpoint* IOModule::allocAnalogEndpoint_(const char* endpointId)
{
    if (!analogEndpointPool_) {
        analogEndpointPool_ = static_cast<AnalogSensorEndpoint*>(
            heap_caps_malloc(sizeof(AnalogSensorEndpoint) * MAX_ANALOG_ENDPOINTS, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (!analogEndpointPool_) {
            analogEndpointPool_ = static_cast<AnalogSensorEndpoint*>(
                heap_caps_malloc(sizeof(AnalogSensorEndpoint) * MAX_ANALOG_ENDPOINTS, MALLOC_CAP_8BIT)
            );
        }
        if (!analogEndpointPool_) return nullptr;
    }
    if (analogEndpointPoolUsed_ >= MAX_ANALOG_ENDPOINTS) return nullptr;
    void* mem = &analogEndpointPool_[analogEndpointPoolUsed_++];
    return new (mem) AnalogSensorEndpoint(endpointId);
}

DigitalSensorEndpoint* IOModule::allocDigitalSensorEndpoint_(const char* endpointId, uint8_t valueType)
{
    if (digitalSensorEndpointPoolUsed_ >= MAX_DIGITAL_INPUTS) return nullptr;
    void* mem = digitalSensorEndpointPool_[digitalSensorEndpointPoolUsed_++];
    return new (mem) DigitalSensorEndpoint(endpointId, valueType);
}

DigitalActuatorEndpoint* IOModule::allocDigitalActuatorEndpoint_(const char* endpointId, DigitalWriteFn writeFn, void* writeCtx)
{
    if (digitalActuatorEndpointPoolUsed_ >= MAX_DIGITAL_OUTPUTS) return nullptr;
    void* mem = digitalActuatorEndpointPool_[digitalActuatorEndpointPoolUsed_++];
    return new (mem) DigitalActuatorEndpoint(endpointId, writeFn, writeCtx);
}

IDigitalCounterDriver* IOModule::allocGpioDriver_(const char* driverId,
                                                  uint8_t pin,
                                                  bool output,
                                                  bool activeHigh,
                                                  uint8_t inputPullMode,
                                                  bool counterEnabled,
                                                  uint8_t edgeMode,
                                                  uint32_t counterDebounceUs,
                                                  bool hardwareFilterOnly)
{
    if (counterEnabled && !output) {
        if (gpioCounterDriverPoolUsed_ >= MAX_DIGITAL_INPUTS) return nullptr;
        void* mem = gpioCounterDriverPool_[gpioCounterDriverPoolUsed_++];
        return new (mem) PcntCounterDriver(driverId, pin, activeHigh, inputPullMode, edgeMode, counterDebounceUs, hardwareFilterOnly);
    }

    if (gpioDriverPoolUsed_ >= MAX_DIGITAL_SLOTS) return nullptr;
    void* mem = gpioDriverPool_[gpioDriverPoolUsed_++];
    return new (mem) GpioDriver(driverId, pin, output, activeHigh, inputPullMode, false, 0);
}

IAnalogSourceDriver* IOModule::allocAdsDriver_(const char* driverId, I2CBus* bus, const Ads1115DriverConfig& cfg)
{
    if (adsDriverPoolUsed_ >= 2) return nullptr;
    void* mem = adsDriverPool_[adsDriverPoolUsed_++];
    return new (mem) Ads1115Driver(driverId, bus, cfg);
}

Ds18b20Driver* IOModule::allocDsDriver_(const char* driverId, OneWireBus* bus, const uint8_t address[8], const Ds18b20DriverConfig& cfg)
{
    if (dsDriverPoolUsed_ >= kDsProbeCapacity) return nullptr;
    void* mem = dsDriverPool_[dsDriverPoolUsed_++];
    return new (mem) Ds18b20Driver(driverId, bus, address, cfg);
}

IAnalogSourceDriver* IOModule::allocSht40Driver_(const char* driverId, I2CBus* bus, const Sht40DriverConfig& cfg)
{
    if (sht40DriverPoolUsed_ >= 1) return nullptr;
    void* mem = sht40DriverPool_[sht40DriverPoolUsed_++];
    return new (mem) Sht40Driver(driverId, bus, cfg);
}

IAnalogSourceDriver* IOModule::allocBmp280Driver_(const char* driverId, I2CBus* bus, const Bmp280DriverConfig& cfg)
{
    if (bmp280DriverPoolUsed_ >= 1) return nullptr;
    void* mem = bmp280DriverPool_[bmp280DriverPoolUsed_++];
    return new (mem) Bmp280Driver(driverId, bus, cfg);
}

IAnalogSourceDriver* IOModule::allocBme680Driver_(const char* driverId, I2CBus* bus, const Bme680DriverConfig& cfg)
{
    if (bme680DriverPoolUsed_ >= 1) return nullptr;
    void* mem = bme680DriverPool_[bme680DriverPoolUsed_++];
    return new (mem) Bme680Driver(driverId, bus, cfg);
}

IAnalogSourceDriver* IOModule::allocIna226Driver_(const char* driverId, I2CBus* bus, const Ina226DriverConfig& cfg)
{
    if (ina226DriverPoolUsed_ >= 1) return nullptr;
    void* mem = ina226DriverPool_[ina226DriverPoolUsed_++];
    return new (mem) Ina226Driver(driverId, bus, cfg);
}

IDigitalPinDriver* IOModule::allocPcfBitDriver_(const char* driverId, Pcf8574Driver* parent, uint8_t bit, bool activeHigh)
{
    if (pcfBitDriverPoolUsed_ >= MAX_DIGITAL_OUTPUTS) return nullptr;
    void* mem = heap_caps_malloc(sizeof(Pcf8574BitDriver), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_malloc(sizeof(Pcf8574BitDriver), MALLOC_CAP_8BIT);
    if (!mem) return nullptr;
    ++pcfBitDriverPoolUsed_;
    return new (mem) Pcf8574BitDriver(driverId, parent, bit, activeHigh);
}

IDigitalPinDriver* IOModule::allocTcaBitDriver_(const char* driverId, Tca9554Driver* parent, uint8_t bit, bool activeHigh)
{
    if (tcaBitDriverPoolUsed_ >= MAX_DIGITAL_OUTPUTS) return nullptr;
    void* mem = heap_caps_malloc(sizeof(Tca9554BitDriver), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_malloc(sizeof(Tca9554BitDriver), MALLOC_CAP_8BIT);
    if (!mem) return nullptr;
    ++tcaBitDriverPoolUsed_;
    return new (mem) Tca9554BitDriver(driverId, parent, bit, activeHigh);
}

IDigitalPinDriver* IOModule::allocMcpBitDriver_(const char* driverId,
                                                Mcp23017Driver* parent,
                                                uint8_t bit,
                                                bool activeHigh,
                                                bool output,
                                                uint8_t inputPullMode)
{
    if (mcpBitDriverPoolUsed_ >= MAX_DIGITAL_SLOTS) return nullptr;
    void* mem = heap_caps_malloc(sizeof(Mcp23017BitDriver), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!mem) mem = heap_caps_malloc(sizeof(Mcp23017BitDriver), MALLOC_CAP_8BIT);
    if (!mem) return nullptr;
    ++mcpBitDriverPoolUsed_;
    return new (mem) Mcp23017BitDriver(driverId, parent, bit, activeHigh, output, inputPullMode);
}

IMaskOutputDriver* IOModule::beginMaskExpander_(IOExpanderId expanderId, uint8_t expectedKind, bool preserveHardwareState)
{
    if (expanderId >= IO_MAX_EXPANDERS) return nullptr;
    const IOExpanderSpec* spec = expanderSpec_(expanderId);
    if (!spec || spec->kind != expectedKind) return nullptr;
    if (!expanderUsable_(expanderId)) return nullptr;

    RuntimeExpander& rt = runtimeExpanders_[expanderId];
    rt.spec = spec;
    if (rt.beginAttempted) {
        if (!rt.beginOk) return nullptr;
        if (expectedKind == IO_EXPANDER_KIND_PCF8574) return rt.pcf;
        if (expectedKind == IO_EXPANDER_KIND_TCA9554) return rt.tca;
        return nullptr;
    }

    rt.beginAttempted = true;
    const uint8_t address = expanderAddress_(expanderId);
    if (!address) return nullptr;
    if (expectedKind == IO_EXPANDER_KIND_PCF8574) {
        rt.pcf = static_cast<Pcf8574Driver*>(allocPcfDriver_("pcf8574", i2cBus_, address));
        if (!rt.pcf) return nullptr;
        rt.beginOk = makeMaskProvider(rt.pcf).begin();
        if (!rt.beginOk) {
            LOGW("PCF8574 expander=%u not detected at 0x%02X", (unsigned)expanderId, address);
            return nullptr;
        }
        return rt.pcf;
    }
    if (expectedKind == IO_EXPANDER_KIND_TCA9554) {
        rt.tca = static_cast<Tca9554Driver*>(allocTcaDriver_("tca9554", i2cBus_, address));
        if (!rt.tca) return nullptr;
        rt.beginOk = preserveHardwareState ? rt.tca->beginPreserveHardwareState()
                                           : makeMaskProvider(rt.tca).begin();
        if (!rt.beginOk) {
            LOGW("TCA9554 expander=%u not detected at 0x%02X", (unsigned)expanderId, address);
            return nullptr;
        }
        return rt.tca;
    }
    return nullptr;
}

Mcp23017Driver* IOModule::beginMcpExpander_(IOExpanderId expanderId)
{
    if (expanderId >= IO_MAX_EXPANDERS) return nullptr;
    const IOExpanderSpec* spec = expanderSpec_(expanderId);
    if (!spec || spec->kind != IO_EXPANDER_KIND_MCP23017) return nullptr;
    if (!expanderUsable_(expanderId)) return nullptr;

    RuntimeExpander& rt = runtimeExpanders_[expanderId];
    rt.spec = spec;
    if (rt.beginAttempted) return rt.beginOk ? rt.mcp : nullptr;

    rt.beginAttempted = true;
    const uint8_t address = expanderAddress_(expanderId);
    if (!address) return nullptr;
    rt.mcp = allocMcpDriver_("mcp23017", i2cBus_, address);
    if (!rt.mcp) return nullptr;
    rt.beginOk = rt.mcp->begin();
    if (!rt.beginOk) {
        LOGW("MCP23017 expander=%u not detected at 0x%02X", (unsigned)expanderId, address);
        return nullptr;
    }
    return rt.mcp;
}

IMaskOutputDriver* IOModule::allocPcfDriver_(const char* driverId, I2CBus* bus, uint8_t address)
{
    if (pcfDriverPoolUsed_ >= IO_MAX_EXPANDERS) return nullptr;
    void* mem = pcfDriverPool_[pcfDriverPoolUsed_++];
    return new (mem) Pcf8574Driver(driverId, bus, address);
}

IMaskOutputDriver* IOModule::allocTcaDriver_(const char* driverId, I2CBus* bus, uint8_t address)
{
    if (tcaDriverPoolUsed_ >= IO_MAX_EXPANDERS) return nullptr;
    void* mem = tcaDriverPool_[tcaDriverPoolUsed_++];
    return new (mem) Tca9554Driver(driverId, bus, address);
}

Mcp23017Driver* IOModule::allocMcpDriver_(const char* driverId, I2CBus* bus, uint8_t address)
{
    if (mcpDriverPoolUsed_ >= IO_MAX_EXPANDERS) return nullptr;
    void* mem = mcpDriverPool_[mcpDriverPoolUsed_++];
    return new (mem) Mcp23017Driver(driverId, bus, address);
}

bool IOModule::writeDigitalOut_(void* ctx, bool on)
{
    IOModule::DigitalSlot* s = static_cast<IOModule::DigitalSlot*>(ctx);
    if (!s || !s->provider.isBound()) return false;
    if (!s->used || s->kind != DIGITAL_SLOT_OUTPUT) return false;

    if (!s->outDef.momentary) {
        bool ok = s->provider.write(on);
        if (ok && s->owner) s->owner->markIoCycleChanged_(s->ioId);
        return ok;
    }

    // Momentary outputs always generate a physical pulse on each command.
    if (!s->provider.write(true)) return false;
    uint32_t pulse = (s->outDef.pulseMs == 0) ? 500u : (uint32_t)s->outDef.pulseMs;
    const uint32_t nowMs = millis();
    s->pulseDeadlineMs = nowMs + pulse;
    s->pulseArmed = true;
    if (s->owner) s->owner->markIoCycleChanged_(s->ioId);
    return true;
}

void IOModule::init(ConfigStore& cfg, ServiceRegistry& services)
{
    serviceRegistry_ = &services;
    constexpr uint8_t kCfgModuleId = (uint8_t)ConfigModuleId::Io;
    if (!ensureScalableStorage_() || !ensureConfigDescriptorStorage_()) return;

    cfgStore_ = &cfg;
    cfgSvc_ = services.get<ConfigStoreService>(ServiceId::ConfigStore);
    logHub_ = services.get<LogHubService>(ServiceId::LogHub);
    const I2cBusService* i2cBusSvc = services.get<I2cBusService>(ServiceId::I2cBus);
    i2cBus_ = i2cBusSvc ? i2cBusSvc->bus : nullptr;
    if (!i2cBus_) {
        LOGE("service unavailable: %s", toString(ServiceId::I2cBus));
    }
    const DataStoreService* dsSvc = services.get<DataStoreService>(ServiceId::DataStore);
    dataStore_ = dsSvc ? dsSvc->store : nullptr;
    if (!services.add(ServiceId::Io, &ioSvc_)) {
        LOGE("service registration failed: %s", toString(ServiceId::Io));
    }
    if (!services.add(ServiceId::ModbusMaster, &modbusMaster_.service())) {
        LOGE("service registration failed: %s", toString(ServiceId::ModbusMaster));
    }

    valueConfig_ = allocPsramArray_<ValueConfig>(1);
    if (!valueConfig_) { LOGE("Value definition allocation failed"); return; }
    valueConfig_->registerConfig(cfg, kCfgModuleId);
    if (!cfg.registerValidator([](void* context, const ConfigCandidate& candidate) {
            auto* self = static_cast<IOModule*>(context);
            return self->validateBindingConfig_(candidate) && self->validateValueConfig_(candidate);
        }, this)) {
        LOGE("Value configuration validator registration failed");
        return;
    }
    cfg.registerVar(enabledVar_, kCfgModuleId, kCfgBranchIo);
    cfg.registerVar(i2cSdaVar_, kCfgModuleId, kCfgBranchIoBus);
    cfg.registerVar(i2cSclVar_, kCfgModuleId, kCfgBranchIoBus);
    cfg.registerVar(adsPollVar_, kCfgModuleId, kCfgBranchIoAds1115);
    cfg.registerVar(dsPollVar_, kCfgModuleId, kCfgBranchIoDs18b20);
    cfg.registerVar(digitalPollVar_, kCfgModuleId, kCfgBranchIoGpio);
    cfg.registerVar(adsInternalAddrVar_, kCfgModuleId, kCfgBranchIoAdsInt);
    cfg.registerVar(adsInternalSecondaryAddrVar_, kCfgModuleId, kCfgBranchIoAdsInt);
    cfg.registerVar(adsExternalAddrVar_, kCfgModuleId, kCfgBranchIoAdsExt);
    cfg.registerVar(adsExternalSecondaryAddrVar_, kCfgModuleId, kCfgBranchIoAdsExt);
    cfg.registerVar(adsGainVar_, kCfgModuleId, kCfgBranchIoAds1115);
    cfg.registerVar(adsRateVar_, kCfgModuleId, kCfgBranchIoAds1115);
    cfg.registerVar(sht40EnabledVar_, kCfgModuleId, kCfgBranchIoSht40);
    cfg.registerVar(sht40AddressVar_, kCfgModuleId, kCfgBranchIoSht40);
    cfg.registerVar(sht40SecondaryAddressVar_, kCfgModuleId, kCfgBranchIoSht40);
    cfg.registerVar(sht40PollVar_, kCfgModuleId, kCfgBranchIoSht40);
    cfg.registerVar(bmp280EnabledVar_, kCfgModuleId, kCfgBranchIoBmp280);
    cfg.registerVar(bmp280AddressVar_, kCfgModuleId, kCfgBranchIoBmp280);
    cfg.registerVar(bmp280SecondaryAddressVar_, kCfgModuleId, kCfgBranchIoBmp280);
    cfg.registerVar(bmp280PollVar_, kCfgModuleId, kCfgBranchIoBmp280);
    cfg.registerVar(bme680EnabledVar_, kCfgModuleId, kCfgBranchIoBme680);
    cfg.registerVar(bme680AddressVar_, kCfgModuleId, kCfgBranchIoBme680);
    cfg.registerVar(bme680SecondaryAddressVar_, kCfgModuleId, kCfgBranchIoBme680);
    cfg.registerVar(bme680PollVar_, kCfgModuleId, kCfgBranchIoBme680);
    cfg.registerVar(ina226EnabledVar_, kCfgModuleId, kCfgBranchIoIna226);
    cfg.registerVar(ina226AddressVar_, kCfgModuleId, kCfgBranchIoIna226);
    cfg.registerVar(ina226SecondaryAddressVar_, kCfgModuleId, kCfgBranchIoIna226);
    cfg.registerVar(ina226PollVar_, kCfgModuleId, kCfgBranchIoIna226);
    cfg.registerVar(ina226ShuntOhmsVar_, kCfgModuleId, kCfgBranchIoIna226);
#define FLOW_IO_REGISTER_EXPANDER_CFG(INDEX, BRANCH) \
    cfg.registerVar(exp##INDEX##EnabledVar_, kCfgModuleId, BRANCH); \
    cfg.registerVar(exp##INDEX##AddressVar_, kCfgModuleId, BRANCH); \
    cfg.registerVar(exp##INDEX##SecondaryAddressVar_, kCfgModuleId, BRANCH); \
    cfg.registerVar(exp##INDEX##MaskDefaultVar_, kCfgModuleId, BRANCH);
    FLOW_IO_REGISTER_EXPANDER_CFG(0, kCfgBranchIoExp0)
    FLOW_IO_REGISTER_EXPANDER_CFG(1, kCfgBranchIoExp1)
    FLOW_IO_REGISTER_EXPANDER_CFG(2, kCfgBranchIoExp2)
    FLOW_IO_REGISTER_EXPANDER_CFG(3, kCfgBranchIoExp3)
#undef FLOW_IO_REGISTER_EXPANDER_CFG
    cfg.registerVar(traceEnabledVar_, kCfgModuleId, kCfgBranchIoDebug);
    cfg.registerVar(tracePeriodVar_, kCfgModuleId, kCfgBranchIoDebug);

    prepareBindingMigration_(cfg);
    for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
        IOConfigDescriptorStorage::AnalogSlot& vars = configDescriptors_->analog[i];
        const uint8_t branch = analogCfgBranch_(i);
        // Analog inputs always use their physical bindings. Do not register the
        // former source selector, so persisted internal sources cannot be loaded.
        analogCfg_[i].sourceValue = VALUE_INVALID;
        cfg.registerVar(vars.nameVar, kCfgModuleId, branch);
        cfg.registerVar(vars.bindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.secondaryBindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.c0Var, kCfgModuleId, branch);
        cfg.registerVar(vars.c1Var, kCfgModuleId, branch);
        cfg.registerVar(vars.secondaryC0Var, kCfgModuleId, branch);
        cfg.registerVar(vars.secondaryC1Var, kCfgModuleId, branch);
        cfg.registerVar(vars.precisionVar, kCfgModuleId, branch);
        cfg.registerVar(vars.unitVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttTopicVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttKeyVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttTimeoutVar, kCfgModuleId, branch);
    }

    for (uint8_t i = 0; i < DIGITAL_INPUT_CFG_SLOTS; ++i) {
        IOConfigDescriptorStorage::DigitalInputSlot& vars = configDescriptors_->digitalInputs[i];
        const uint8_t branch = digitalInputCfgBranch_(i);
        cfg.registerVar(vars.nameVar, kCfgModuleId, branch);
        cfg.registerVar(vars.bindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.secondaryBindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.activeHighVar, kCfgModuleId, branch);
        cfg.registerVar(vars.pullModeVar, kCfgModuleId, branch);
        cfg.registerVar(vars.edgeModeVar, kCfgModuleId, branch);
        cfg.registerVar(vars.counterDebounceVar, kCfgModuleId, branch);
        cfg.registerVar(vars.c0Var, kCfgModuleId, branch);
        cfg.registerVar(vars.precisionVar, kCfgModuleId, branch);
        cfg.registerVar(vars.modeVar, kCfgModuleId, branch);
        cfg.registerVar(vars.flowUnitVar, kCfgModuleId, branch);
        cfg.registerVar(vars.counterResetVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttTopicVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttKeyVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttTimeoutVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttOnVar, kCfgModuleId, branch);
        cfg.registerVar(vars.mqttOffVar, kCfgModuleId, branch);
    }

    for (uint8_t i = 0; i < DIGITAL_CFG_SLOTS; ++i) {
        IOConfigDescriptorStorage::DigitalOutputSlot& vars = configDescriptors_->digitalOutputs[i];
        const uint8_t branch = digitalOutputCfgBranch_(i);
        cfg.registerVar(vars.nameVar, kCfgModuleId, branch);
        cfg.registerVar(vars.bindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.secondaryBindingVar, kCfgModuleId, branch);
        cfg.registerVar(vars.activeHighVar, kCfgModuleId, branch);
        cfg.registerVar(vars.initialOnVar, kCfgModuleId, branch);
        cfg.registerVar(vars.retainWarmVar, kCfgModuleId, branch);
        cfg.registerVar(vars.momentaryVar, kCfgModuleId, branch);
        cfg.registerVar(vars.pulseVar, kCfgModuleId, branch);
    }

    LOGI("I/O config registered");
    if (ensureAnalogPrecisionState_()) {
        for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
            analogPrecisionLast_[i] = sanitizeAnalogPrecision_(analogCfg_[i].precision);
        }
        analogPrecisionLastInit_ = true;
    } else {
        analogPrecisionLastInit_ = false;
        LOGE("failed to allocate analog precision state");
    }
    analogConfigDirtyMask_ = 0;

    (void)logHub_;
}

void IOModule::onConfigLoaded(ConfigStore& cfg, ServiceRegistry& services)
{
    const auto* commands = services.get<CommandService>(ServiceId::Command);
    if (!commands || !commands->registerHandler ||
        !commands->registerHandler(commands->ctx, "io.counter.reset", &IOModule::cmdResetCounter_, this)) {
        LOGE("Failed to register io.counter.reset");
    }
    if (!commands || !commands->registerHandler ||
        !commands->registerHandler(commands->ctx, "io.counter.set", &IOModule::cmdSetCounter_, this)) {
        LOGE("Failed to register io.counter.set");
    }
    cfgStore_ = &cfg;
    cfgSvc_ = services.get<ConfigStoreService>(ServiceId::ConfigStore);

    // The historical a02 factory metadata said PSI, but its calibration and
    // PoolLogic safety thresholds already use bar. Correct only legacy factory
    // labels and units, without changing C0/C1 or any measured values.
    if (ANALOG_CFG_SLOTS > 2U && analogSlots_ && configDescriptors_ &&
        analogSlots_[2].used && analogCfg_[2].sourceValue == VALUE_INVALID) {
        auto& pressure = analogCfg_[2];
        const auto& factory = analogSlots_[2].def;
        if (pressure.binding.primaryPort == factory.binding.primaryPort) {
            if (strcmp(pressure.name, "PSI") == 0) {
                snprintf(pressure.name, sizeof(pressure.name), "%s", factory.id);
                if (!cfg.persistRegisteredValue(pressure.name))
                    LOGW("Unable to persist legacy a02 Water Pressure name");
            }
            if (strcmp(pressure.unit, "PSI") == 0 &&
                !cfg.set(configDescriptors_->analog[2].unitVar, "bar")) {
                LOGW("Unable to persist legacy a02 pressure unit bar");
            }
        }
    }

    // The BME688 gas driver still reports raw ohms. The a12 factory
    // presentation now uses kΩ; migrate only the former factory unit on
    // the original BME688 gas binding. Do not edit coefficients, offsets,
    // personalized units, names or alternate sensor bindings.
    if (ANALOG_CFG_SLOTS > 12U && configDescriptors_ && analogSlots_ &&
        analogSlots_[12].used &&
        analogCfg_[12].binding.primaryPort == analogSlots_[12].def.binding.primaryPort &&
        analogCfg_[12].sourceValue == VALUE_INVALID &&
        strcmp(analogCfg_[12].unit, "Ohm") == 0) {
        if (cfg.set(configDescriptors_->analog[12].unitVar, "kΩ")) {
            LOGI("BME688 gas a12 unit migrated from Ohm to kΩ");
        } else {
            LOGW("Unable to persist BME688 gas a12 unit migration");
        }
    }

    // Adopt the new INA226 factory labels on existing devices only when the
    // stored name still matches the previous factory default. Preserve all
    // custom names, calibrations, bindings and analog slots a00..a05.
    struct Ina226NameUpgrade {
        uint8_t slot;
        const char* oldName;
    };
    constexpr Ina226NameUpgrade ina226NameUpgrades[] = {
        {6, "Current"},
        {7, "Voltage"},
        {8, "a08"},
    };
    for (const auto& upgrade : ina226NameUpgrades) {
        if (upgrade.slot >= ANALOG_CFG_SLOTS || !analogSlots_ ||
            !analogSlots_[upgrade.slot].used) continue;
        auto& slot = analogCfg_[upgrade.slot];
        const auto& factory = analogSlots_[upgrade.slot].def;
        if (strcmp(slot.name, upgrade.oldName) != 0) continue;
        // Leave customized bindings and names untouched.
        if (slot.binding.primaryPort != factory.binding.primaryPort) continue;
        snprintf(slot.name, sizeof(slot.name), "%s", factory.id);
        if (!cfg.persistRegisteredValue(slot.name)) {
            LOGW("Unable to persist INA226 input name upgrade a%02u", (unsigned)upgrade.slot);
        }
    }

    // One-time unit upgrade for the INA226 power input. The older firmware
    // stored a08's power in mW; the driver now produces W. Update only the
    // legacy INA226 binding and exact legacy unit, before DataStore metadata
    // and one-shot HA discovery are created. Preserve custom units, labels,
    // calibration coefficients, other bindings and all other analog inputs.
    if (ANALOG_CFG_SLOTS > 8U && configDescriptors_ && analogSlots_ &&
        analogSlots_[8].used &&
        analogCfg_[8].binding.primaryPort == analogSlots_[8].def.binding.primaryPort &&
        analogCfg_[8].sourceValue == VALUE_INVALID &&
        strcmp(analogCfg_[8].unit, "mW") == 0) {
        if (cfg.set(configDescriptors_->analog[8].unitVar, "W")) {
            LOGI("INA226 a08 unit migrated from mW to W (MQTT/HA metadata)");
        } else {
            LOGW("Unable to persist INA226 a08 unit migration; data may have an obsolete unit");
        }
    }

    for (uint8_t i = 0; i < ANALOG_CFG_SLOTS; ++i) {
        analogCfg_[i].binding.primaryPort = normalizeConfiguredBindingPort(analogCfg_[i].binding.primaryPort);
        analogCfg_[i].binding.secondaryPort = normalizeConfiguredBindingPort(analogCfg_[i].binding.secondaryPort);
    }
    for (uint8_t i = 0; i < DIGITAL_INPUT_CFG_SLOTS; ++i) {
        digitalInCfg_[i].binding.primaryPort = normalizeConfiguredBindingPort(digitalInCfg_[i].binding.primaryPort);
        digitalInCfg_[i].binding.secondaryPort = normalizeConfiguredBindingPort(digitalInCfg_[i].binding.secondaryPort);
    }
    for (uint8_t i = 0; i < DIGITAL_CFG_SLOTS; ++i) {
        digitalCfg_[i].binding.primaryPort = normalizeConfiguredBindingPort(digitalCfg_[i].binding.primaryPort);
        digitalCfg_[i].binding.secondaryPort = normalizeConfiguredBindingPort(digitalCfg_[i].binding.secondaryPort);
    }
    persistBindingMigration_(cfg);
    const bool sdaValid = (cfgData_.i2cSda >= 0) && digitalPinIsValid((uint8_t)cfgData_.i2cSda);
    const bool sclValid = (cfgData_.i2cScl >= 0) && digitalPinIsValid((uint8_t)cfgData_.i2cScl);
    if (!sdaValid || !sclValid) {
        LOGW("io.i2c invalid persisted pins sda=%ld scl=%ld, fallback to board defaults sda=%ld scl=%ld",
             (long)cfgData_.i2cSda,
             (long)cfgData_.i2cScl,
             (long)boardDefaultI2cSda_,
             (long)boardDefaultI2cScl_);
        if (cfgSvc_ && cfgSvc_->eraseKeyAsync) {
            (void)cfgSvc_->eraseKeyAsync(cfgSvc_->ctx, i2cSdaVar_.nvsKey);
            (void)cfgSvc_->eraseKeyAsync(cfgSvc_->ctx, i2cSclVar_.nvsKey);
        }
        cfgData_.i2cSda = boardDefaultI2cSda_;
        cfgData_.i2cScl = boardDefaultI2cScl_;
    }
    logI2cConfigTrace_("onConfigLoaded");
    if (!cfgMqttPubConfigured_) {
        cfgMqttPub_.configure(this,
                              kIoCfgProducerId,
                              kIoCfgRoutes,
                              (uint8_t)(sizeof(kIoCfgRoutes) / sizeof(kIoCfgRoutes[0])),
                              services);
        cfgMqttPubConfigured_ = true;
    }

    configureRuntimeAfterConfig_();
}

void IOModule::onStart(ConfigStore& cfg, ServiceRegistry& services)
{
    (void)cfg;
    (void)services;
    if (!cfgData_.enabled || !rs485UartSpec_) {
        LOGI("RS485 unavailable enabled=%s profile_uart=%s",
             cfgData_.enabled ? "true" : "false",
             rs485UartSpec_ ? "present" : "absent");
        return;
    }
    rs485Ready_ = rs485Bus_.begin(*rs485UartSpec_) && modbusMaster_.begin();
    if (rs485Ready_) {
        LOGI("RS485 Modbus ready uart=%u rx=%d tx=%d baud=%lu direction=%s",
             (unsigned)rs485UartSpec_->uartIndex,
             (int)rs485UartSpec_->rxPin,
             (int)rs485UartSpec_->txPin,
             (unsigned long)rs485UartSpec_->baud,
             rs485UartSpec_->directionPin < 0 ? "automatic" : "gpio");
    } else {
        rs485Bus_.end();
        LOGE("RS485 Modbus initialization failed");
    }
}

void IOModule::configureRuntimeAfterConfig_()
{
    if (runtimeInitAttempted_) {
        LOGD("io runtime init already attempted");
        return;
    }

    LOGI("io.runtime init begin enabled=%s i2c_sda=%ld i2c_scl=%ld runtimeReady=%s",
         cfgData_.enabled ? "true" : "false",
         (long)cfgData_.i2cSda,
         (long)cfgData_.i2cScl,
         runtimeReady_ ? "true" : "false");
    logI2cConfigTrace_("runtimeInit");

    runtimeInitAttempted_ = true;
    if (cfgData_.enabled) {
        runtimeReady_ = configureRuntime_();
        if (!runtimeReady_) {
            LOGW("Runtime init failed; no runtime allocations will be attempted later");
        } else {
            LOGI("io.runtime configured");
        }
    } else {
        runtimeReady_ = false;
        LOGI("io.runtime init skipped (disabled)");
    }
}

void IOModule::loop()
{
    const uint32_t nowMs = millis();

    if (runtimeReady_ && dataStore_ && valueConfig_) valueConfig_->applyParameters(dataStore_->values, esp_timer_get_time() / 1000ULL);
    const IoStatus st = ioTick_(nowMs);
    refreshPublicationGates_(nowMs);
    if (!servicePulseRequest_(nowMs)) checkpointPulses_(nowMs);
#if FLOW_PERFORMANCE_DIAGNOSTICS
    reportDsPollTiming_(nowMs);
#endif
    if (st != IO_OK) {
        if (!cfgData_.enabled || !runtimeReady_) {
            delayNextCycle(pdMS_TO_TICKS(500));
            return;
        }
    }

    delayNextCycle(pdMS_TO_TICKS(10));
}

ModuleTaskSpec IOModule::taskSpec(uint8_t index) const
{
    if (index != 1U) {
        auto spec = Module::taskSpec(index);
        spec.traceWake = index == 0U;
        // Diagnostic Wi-Fi: disable per-cycle CPU runtime snapshots for IO.
        // Keep lightweight wake/stack diagnostics and all IO/RS485 priorities unchanged.
        spec.traceWakeRuntime = false;
        return spec;
    }
    // Service UART deadlines above acquisitions (11) and AsyncTCP (10).
    // This task advances the non-blocking transport and yields every tick.
    constexpr UBaseType_t serialPriority = 12;
    static_assert(serialPriority < configMAX_PRIORITIES, "RS485 task priority out of range");
    return {"rs485", 3072, serialPriority, taskCore(), &IOModule::serialTask_,
            const_cast<IOModule*>(this), TaskRole::Rs485, {TaskCadence::Periodic, 1000U, 1000U},
            kDefaultTaskMinFreeBytes, FLOW_PERFORMANCE_DIAGNOSTICS != 0};
}

void IOModule::serialTask_(void* context, TaskHealth& health)
{
    auto& self = *static_cast<IOModule*>(context);
    for (;;) {
        health.beginCycle();
        if (!self.fwUpdateSvc_ && self.serviceRegistry_) {
            self.fwUpdateSvc_ =
                self.serviceRegistry_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        const bool otaBusy = self.fwUpdateSvc_ && self.fwUpdateSvc_->isBusy &&
            self.fwUpdateSvc_->isBusy(self.fwUpdateSvc_->ctx);
        // Stop admitting new RS485 requests during ANY updater operation;
        // tick(enabled=false) rejects queued work but safely drains an active
        // transaction before returning the bus to normal service.
        if (self.rs485Ready_)
            self.modbusMaster_.tick(millis(), micros(), self.cfgData_.enabled && !otaBusy);
        health.endCycle(1);
        vTaskDelay(1);
    }
}

bool IOModule::defineAnalogOutput(const IoEndpointMeta& meta, bool (*write)(void*, float), void* context)
{
    if (meta.id < IO_ID_AO_BASE || meta.id >= IO_ID_AO_BASE + MaxAnalogOutputs || !write ||
        !isfinite(meta.minValid) || !isfinite(meta.maxValid) || meta.minValid >= meta.maxValid) return false;
    auto& output = analogOutputs_[meta.id - IO_ID_AO_BASE];
    if (output.write) return false;
    if (runtimeInitAttempted_) return false;
    output.meta = meta; output.meta.kind = IO_KIND_ANALOG_OUT;
    output.meta.valueType = IO_VAL_FLOAT; output.meta.capabilities = IO_CAP_R | IO_CAP_W;
    output.write = write; output.context = context;
    snprintf(output.id, sizeof(output.id), "o%02u", unsigned(meta.id - IO_ID_AO_BASE));
    output.endpoint.configure(output.id, meta.minValid, meta.maxValid, write, context);
    return true;
}

IoStatus IOModule::reserveBootOff_(uint8_t slot, uint8_t owner)
{
    if (slot >= MAX_DIGITAL_OUTPUTS || !owner) return IO_ERR_INVALID_ARG;
    if (outputOwners_[slot] && outputOwners_[slot] != owner) return IO_ERR_OWNED;
    outputOwners_[slot] = owner;
    return IO_OK;
}

IoStatus IOModule::outputBootPolicy_(uint8_t slot, IoOutputBootPolicy* out)
{
    if (!out || slot >= DIGITAL_CFG_SLOTS) return IO_ERR_INVALID_ARG;
    *out = {digitalCfg_[slot].initialOn, digitalCfg_[slot].retainOnWarmReboot};
    return IO_OK;
}

IoStatus IOModule::claimOutputs_(const IoId* ids, uint8_t count, uint8_t owner)
{
    if (!ids || !count || !owner) return IO_ERR_INVALID_ARG;
    // Called during pool runtime assembly; reservations are immutable for this boot.
    for (uint8_t i = 0; i < count; ++i) {
        IoEndpointMeta meta{};
        if (ioMeta_(ids[i], &meta) != IO_OK || !(meta.capabilities & IO_CAP_W)) return IO_ERR_INVALID_ARG;
        uint8_t held = 0;
        if (ids[i] >= IO_ID_AO_BASE && ids[i] < IO_ID_AO_BASE + MaxAnalogOutputs)
            held = analogOutputs_[ids[i] - IO_ID_AO_BASE].owner;
        else if (ids[i] < IO_ID_DO_BASE + MAX_DIGITAL_OUTPUTS) {
            held = outputOwners_[ids[i] - IO_ID_DO_BASE];
            uint8_t idx = 0;
            if (!findDigitalSlotByIoId_(ids[i], idx) || digitalSlots_[idx].outDef.momentary) return IO_ERR_INVALID_ARG;
            if (digitalSlots_[idx].logicalIdx < DIGITAL_CFG_SLOTS && digitalCfg_[digitalSlots_[idx].logicalIdx].momentary)
                return IO_ERR_INVALID_ARG;
        } else return IO_ERR_TYPE_MISMATCH;
        if (held && held != owner) return IO_ERR_OWNED;
        for (uint8_t j = 0; j < i; ++j) {
            IoEndpointMeta other{};
            if (ids[i] == ids[j] || (ioMeta_(ids[j], &other) == IO_OK && meta.bindingPort && meta.bindingPort == other.bindingPort))
                return IO_ERR_INVALID_ARG;
        }
        for (const auto& other : analogOutputs_) {
            if (other.owner && other.owner != owner && meta.bindingPort && other.meta.bindingPort == meta.bindingPort)
                return IO_ERR_OWNED;
        }
        // Different logical endpoints may not alias a reserved physical port.
        for (uint8_t j = 0; j < MAX_DIGITAL_OUTPUTS; ++j) {
            if (!outputOwners_[j] || outputOwners_[j] == owner) continue;
            IoEndpointMeta other{};
            if (ioMeta_(IO_ID_DO_BASE + j, &other) == IO_OK && meta.bindingPort && other.bindingPort == meta.bindingPort)
                return IO_ERR_OWNED;
        }
    }
    for (uint8_t i = 0; i < count; ++i) {
        if (ids[i] >= IO_ID_AO_BASE) analogOutputs_[ids[i] - IO_ID_AO_BASE].owner = owner;
        else outputOwners_[ids[i] - IO_ID_DO_BASE] = owner;
    }
    return IO_OK;
}

IoStatus IOModule::ioWriteAnalog_(IoId id, float value, uint32_t tsMs, uint8_t owner)
{
    if (id < IO_ID_AO_BASE || id >= IO_ID_AO_BASE + MaxAnalogOutputs) return IO_ERR_UNKNOWN_ID;
    auto& output = analogOutputs_[id - IO_ID_AO_BASE];
    if (!output.write) return IO_ERR_NOT_READY;
    if (!cfgData_.enabled) return IO_ERR_DISABLED;
    if (output.owner != owner) return IO_ERR_OWNED;
    if (!isfinite(value) || value < output.meta.minValid || value > output.meta.maxValid) return IO_ERR_INVALID_ARG;
    IOEndpointValue next{}; next.valid = true; next.valueType = IO_EP_VALUE_FLOAT;
    next.v.f = value; next.timestampMs = tsMs;
    if (!output.endpoint.write(next)) return IO_ERR_HW;
    uint8_t index = 0;
    if (dataStore_ && (index = output.endpoint.runtimeIndex) < IO_MAX_ENDPOINTS)
        (void)setIoEndpointFloat(*dataStore_, index, value, tsMs);
    markIoCycleChanged_(id);
    return IO_OK;
}
