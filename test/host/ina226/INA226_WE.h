#pragma once
#include "Core/I2cBus.h"
constexpr int INA226_AVERAGE_16 = 16;
constexpr int INA226_CONV_TIME_1100 = 1100;
constexpr int INA226_CONTINUOUS = 7;
class INA226_WE {
public:
    inline static int initCalls = 0;
    inline static uint8_t lastAddress = 0;
    inline static uint8_t error = 0;
    inline static float resistor = 0;
    inline static float shuntMv = 10.0f;
    inline static float busV = 12.0f;
    inline static float currentMa = 100.0f;
    inline static float registerPowerMw = 1200.0f;
    uint8_t address;
    INA226_WE(TwoWire*, uint8_t addr) : address(addr) {}
    bool init() { ++initCalls; lastAddress = address; return true; }
    void setAverage(int) {}
    void setConversionTime(int, int) {}
    void setMeasureMode(int) {}
    void setResistorRange(float value, float) { resistor = value; }
    uint8_t getI2cErrorCode() { return error; }
    float getShuntVoltage_mV() { return shuntMv; }
    float getBusVoltage_V() { return busV; }
    float getCurrent_mA() { return currentMa; }
    float getBusPower() { return registerPowerMw; }
};
