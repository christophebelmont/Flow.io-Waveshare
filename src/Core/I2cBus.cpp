/**
 * @file I2cBus.cpp
 * @brief Shared primary I2C bus implementation.
 */

#include "Core/I2cBus.h"
#include "Core/I2cGlobalMutex.h"
#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::Core)
#include "Core/ModuleLog.h"
#include <Arduino.h>

namespace {
static bool isValidI2cPinLocal(int pin)
{
#if defined(ARDUINO_ARCH_ESP32)
    return (pin >= 0) && digitalPinIsValid((uint8_t)pin);
#else
    return pin >= 0;
#endif
}

// Devices usually found at each address on Flow.io boards. An address does not
// prove the chip identity: the scan only reports what is expected there.
const char* expectedI2cDevice(uint8_t address)
{
    switch (address) {
        case 0x20: return "TCA9554 (output expander)";
        case 0x21: return "MCP23017 (I/O expander)";
        case 0x3C: return "PCF8574A (front LED panel)";
        case 0x40: return "INA226 (power monitor)";
        case 0x44: return "SHT40 (temperature/humidity) or secondary INA226";
        case 0x48: return "ADS1115 (analog inputs)";
        case 0x49: return "ADS1115 (analog inputs, second converter)";
        case 0x51: return "PCF85063 (real-time clock)";
        case 0x76: return "BMP280 (pressure/temperature)";
        case 0x77: return "BME680 (air quality/temperature)";
        default: return "unknown";
    }
}
}  // namespace

void I2CBus::begin(int sda, int scl, uint32_t frequencyHz)
{
    lastBeginSda_ = sda;
    lastBeginScl_ = scl;
    lastBeginFrequencyHz_ = frequencyHz;

    const bool sdaValid = isValidI2cPinLocal(sda);
    const bool sclValid = isValidI2cPinLocal(scl);
    LOGI("i2c.begin request sda=%d (%s) scl=%d (%s) freq=%lu",
         sda,
         sdaValid ? "valid" : "invalid",
         scl,
         sclValid ? "valid" : "invalid",
         (unsigned long)frequencyHz);

    lastBeginOk_ = Wire.begin(sda, scl, frequencyHz);
    LOGI("i2c.begin result ok=%s", lastBeginOk_ ? "true" : "false");
    if (!mutex_) mutex_ = xSemaphoreCreateMutex();
    if (lastBeginOk_) scanAndLog_();
}

void I2CBus::scanAndLog_()
{
    LOGI("i2c.scan start sda=%d scl=%d freq=%lu range=0x%02X..0x%02X",
         lastBeginSda_,
         lastBeginScl_,
         (unsigned long)lastBeginFrequencyHz_,
         kScanFirstAddress,
         kScanLastAddress);

    uint8_t found = 0;
    for (uint8_t addr = kScanFirstAddress; addr <= kScanLastAddress; ++addr) {
        if (!probe(addr)) continue;
        ++found;
        LOGI("i2c.scan addr=0x%02X expected=%s", addr, expectedI2cDevice(addr));
    }

    LOGI("i2c.scan done found=%u", found);
}

bool I2CBus::lock(uint32_t timeoutMs)
{
    if (!mutex_) return false;
    const TickType_t start = xTaskGetTickCount();
    const TickType_t timeoutTicks = pdMS_TO_TICKS(timeoutMs);
    if (xSemaphoreTake(mutex_, timeoutTicks) != pdTRUE) return false;

    const TickType_t elapsed = xTaskGetTickCount() - start;
    uint32_t remainMs = 0U;
    if (elapsed < timeoutTicks) {
        remainMs = (uint32_t)pdTICKS_TO_MS(timeoutTicks - elapsed);
    }
    if (!flowI2cGlobalLock(remainMs)) {
        xSemaphoreGive(mutex_);
        return false;
    }
    return true;
}

void I2CBus::unlock()
{
    if (!mutex_) return;
    flowI2cGlobalUnlock();
    xSemaphoreGive(mutex_);
}

bool I2CBus::probe(uint8_t addr)
{
    return probePresence(addr) == I2cProbeResult::Present;
}

I2cProbeResult I2CBus::probePresence(uint8_t addr)
{
    Wire.beginTransmission(addr);
    const uint8_t result = Wire.endTransmission();
    if (result == 0) return I2cProbeResult::Present;
    // Wire error 2 is an address NACK. Timeouts and bus errors are not absence.
    return result == 2 ? I2cProbeResult::Absent : I2cProbeResult::Error;
}

bool I2CBus::writeReg(uint8_t addr, uint8_t reg, const uint8_t* data, uint16_t len)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    for (uint16_t i = 0; i < len; ++i) Wire.write(data[i]);
    return Wire.endTransmission() == 0;
}

bool I2CBus::readReg(uint8_t addr, uint8_t reg, uint8_t* data, uint16_t len)
{
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;

    uint16_t read = Wire.requestFrom(addr, (uint8_t)len);
    if (read != len) return false;

    for (uint16_t i = 0; i < len; ++i) data[i] = Wire.read();
    return true;
}

bool I2CBus::writeBytes(uint8_t addr, const uint8_t* data, uint16_t len)
{
    Wire.beginTransmission(addr);
    for (uint16_t i = 0; i < len; ++i) Wire.write(data[i]);
    return Wire.endTransmission() == 0;
}

bool I2CBus::readBytes(uint8_t addr, uint8_t* data, uint16_t len)
{
    uint16_t read = Wire.requestFrom(addr, (uint8_t)len);
    if (read != len) return false;

    for (uint16_t i = 0; i < len; ++i) data[i] = Wire.read();
    return true;
}
