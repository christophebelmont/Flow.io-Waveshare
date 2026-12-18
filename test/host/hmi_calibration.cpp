#include "Modules/HMIModule/HmiCalibrationSession.h"
#include <cassert>
#include <initializer_list>

using namespace HmiCalibrationProtocol;
using Session = HmiCalibrationSession;
static bool near(double a, double b, double tolerance = 1e-4) { return fabs(a - b) < tolerance; }

static void two_points()
{
    const Session::Coefficients active{0.9583f, 4.834f};
    Session s;
    s.reset(Ph);
    assert(s.compute(active).message == NeedMeasure1);
    assert(s.measure(0, 7.08f, active) && s.compute(active).message == NeedReference1);
    assert(s.reference(0, 7.0f) && s.compute(active).message == NeedMeasure2);
    assert(s.measure(1, 4.15f, active) && s.compute(active).message == NeedReference2);
    assert(s.reference(1, 4.01f));
    auto r = s.compute(active);
    assert(r.valid && r.message == Ready && near(r.value.c0, 0.977924) && near(r.value.c1, 4.708007));
    // Both raw points now read exactly their reference.
    for (auto p : {7.08, 4.15}) {
        const double raw = (p - 4.834) / 0.9583;
        assert(near(r.value.c0 * raw + r.value.c1, p > 5 ? 7.0 : 4.01, 1e-3));
    }
    // Remeasuring point 1 keeps every other input.
    assert(s.measure(0, 7.10f, active) && s.hasReference(0) && s.hasMeasure(1) && near(s.reference(1), 4.01));
    assert(!near(s.compute(active).value.c1, r.value.c1));
    assert(s.measure(0, 4.15f, active) && !s.compute(active).valid);
    s.reset(Ph);
    assert(!s.hasMeasure(0) && !s.hasReference(1));
}

static void checks()
{
    // External differential pH probe: a negative slope is its normal state.
    const Session::Coefficients external{-2.5f, 6.9f};
    Session s;
    s.reset(Ph);
    s.measure(0, 7.1f, external); s.reference(0, 7.0f);
    s.measure(1, 4.1f, external); s.reference(1, 4.0f);
    assert(s.compute(external).valid && s.compute(external).message == Ready && s.compute(external).value.c0 < 0);
    s.reference(1, 6.5f);
    assert(s.compute(external).message == ReadyNarrow);
    s.reference(1, 9.0f);
    assert(s.compute(external).message == ReadyInverted);
    s.reference(1, 7.0f);
    assert(!s.compute(external).valid && s.compute(external).message == PointsTooClose);
}

static void one_point()
{
    const Session::Coefficients active{1.0f, 0.2f};
    Session s;
    s.reset(WaterTemp);
    assert(s.compute(active).message == NeedSingleMeasure);
    assert(!s.measure(1, 24.4f, active) && !s.reference(1, 25.0f));
    s.measure(0, 24.4f, active); s.reference(0, 25.0f);
    auto r = s.compute(active);
    assert(r.valid && r.message == Ready && r.value.c0 == 1.0f && near(r.value.c1, 0.8));
    s.reference(0, 30.0f);
    assert(s.compute(active).valid && s.compute(active).message == ReadyLargeOffset);
    assert(!s.measure(0, NAN, active) && !s.measure(0, 20, {0, 0}));
}

static void input()
{
    float v = 0;
    assert(Session::parse("7,01", v) && near(v, 7.01));
    assert(Session::parse("-3.5", v) && near(v, -3.5));
    for (const char* bad : {"", "-", "7,0,1", "1e3", "nan", "7 ", "--1", "1234567890123456"}) assert(!Session::parse(bad, v));
    assert(!Session::parse(nullptr, v));
    uint8_t operation, sensor;
    assert(decode(pack(Reference2, AirTemp), operation, sensor) && operation == Reference2 && sensor == AirTemp);
    assert(!decode(5, operation, sensor) && !decode(48, operation, sensor) && !decode(255, operation, sensor));
}

int main() { two_points(); checks(); one_point(); input(); }
