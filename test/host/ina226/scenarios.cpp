#include "Modules/IOModule/IODrivers/Ina226Driver.h"
#include <cassert>
#include <cmath>
#include <initializer_list>

int main()
{
    for (uint8_t address : {0x40, 0x44}) {
        INA226_WE::shuntMv = 10.0f;
        INA226_WE::busV = 12.0f;
        INA226_WE::currentMa = 100.0f;
        INA226_WE::registerPowerMw = 1200.0f;
        I2CBus bus;
        bus.address = address;
        Ina226DriverConfig cfg;
        cfg.address = address;
        cfg.shuntOhms = 0.01f;
        Ina226Driver driver("ina", &bus, cfg);
        assert(driver.begin() && !bus.locked);
        assert(INA226_WE::lastAddress == address && INA226_WE::resistor == cfg.shuntOhms);
        driver.tick(500);
        const float expected[]{10, 12, 100, 1.2f, 12.01f};
        for (uint8_t channel = 0; channel < 5; ++channel) {
            IOAnalogSample sample;
            assert(driver.readSample(channel, sample));
            assert(std::fabs(sample.value - expected[channel]) < 0.001f);
        }
        // Regression: the power register reports ~27 W while the measured
        // voltage/current are 13.85 V / 136.19 mA. The published reading
        // must be ~1.88623 W and retain the correct physical units.
        INA226_WE::busV = 13.85f;
        INA226_WE::currentMa = 136.19f;
        INA226_WE::registerPowerMw = 27299.59f;
        driver.tick(1000);
        IOAnalogSample power{};
        assert(driver.readSample(3, power));
        assert(std::fabs(power.value - (13.85f * 136.19f / 1000.0f)) < 0.0001f);
        assert(std::fabs(power.value * 1000.0f - INA226_WE::registerPowerMw) > 25000.0f);
        // Bidirectional loads: negative current results in negative power.
        INA226_WE::busV = 14.0f;
        INA226_WE::currentMa = -50.0f;
        INA226_WE::registerPowerMw = 0.0f;
        driver.tick(1500);
        assert(driver.readSample(3, power));
        assert(std::fabs(power.value + 0.7f) < 0.0001f);
        bus.manufacturer = 0;
        int before = INA226_WE::initCalls;
        assert(!driver.begin() && !bus.locked && INA226_WE::initCalls == before);
        IOAnalogSample sample;
        assert(!driver.readSample(0, sample));
        bus.manufacturer = 0x5449;
        bus.device = 0x2261; // Revision differences do not change the device identity.
        assert(driver.begin());
        bus.device = 0x3220;
        before = INA226_WE::initCalls;
        assert(!driver.begin() && INA226_WE::initCalls == before);
        bus.device = 0x2260;
        bus.conversionReady = false;
        fakeTime = UINT32_MAX - 50; // Timeout also works across millis wraparound.
        const uint32_t start = fakeTime;
        assert(!driver.begin() && !bus.locked);
        assert(static_cast<uint32_t>(fakeTime - start) == 150);
        bus.readOk = false;
        before = INA226_WE::initCalls;
        assert(!driver.begin() && !bus.locked && INA226_WE::initCalls == before);
        bus.readOk = true;
        bus.conversionReady = true;
        INA226_WE::error = 2;
        assert(!driver.begin() && !bus.locked);
        INA226_WE::error = 0;
    }
}
