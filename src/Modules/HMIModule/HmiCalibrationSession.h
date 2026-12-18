#pragma once
#include "../../../shared/hmi/HmiCalibrationProtocol.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

/** Points captured from the calibration page. Pure logic: no I/O, testable on host.
 *  value = C0 * raw + C1. Raw samples are kept so that the formula stays exact. */
class HmiCalibrationSession {
public:
    struct Coefficients { float c0 = 1.0f, c1 = 0.0f; };
    struct Result {
        bool valid = false;
        Coefficients value{};
        uint8_t message = HmiCalibrationProtocol::Reading;
    };

    uint8_t sensor() const { return sensor_; }
    bool twoPoints() const { return HmiCalibrationProtocol::twoPoints(sensor_); }
    void reset(uint8_t sensor) { *this = HmiCalibrationSession{}; sensor_ = sensor; }

    bool measure(uint8_t point, float shown, Coefficients active) {
        if (!pointAllowed_(point) || !isfinite(shown) || !isfinite(active.c1) || !(fabsf(active.c0) >= 1e-12f)) return false;
        const double raw = (double(shown) - active.c1) / active.c0;
        if (!isfinite(raw)) return false;
        points_[point] = {true, points_[point].hasReference, shown, points_[point].reference, raw};
        return true;
    }
    bool reference(uint8_t point, float value) {
        if (!pointAllowed_(point) || !isfinite(value)) return false;
        points_[point].reference = value;
        points_[point].hasReference = true;
        return true;
    }
    bool hasMeasure(uint8_t p) const { return points_[p].hasMeasure; }
    bool hasReference(uint8_t p) const { return points_[p].hasReference; }
    float shown(uint8_t p) const { return points_[p].shown; }
    float reference(uint8_t p) const { return points_[p].reference; }

    Result compute(Coefficients active) const {
        using namespace HmiCalibrationProtocol;
        Result out{};
        const Point& a = points_[0];
        const Point& b = points_[1];
        if (!a.hasMeasure) { out.message = twoPoints() ? NeedMeasure1 : NeedSingleMeasure; return out; }
        if (!a.hasReference) { out.message = NeedReference1; return out; }
        double c0 = active.c0;
        out.message = Ready;
        if (twoPoints()) {
            if (!b.hasMeasure) { out.message = NeedMeasure2; return out; }
            if (!b.hasReference) { out.message = NeedReference2; return out; }
            const double span = b.raw - a.raw;
            const double referenceSpan = double(b.reference) - a.reference;
            if (fabs(span) < 1e-9 || a.shown == b.shown || referenceSpan == 0.0) { out.message = PointsTooClose; return out; }
            c0 = referenceSpan / span;
            static constexpr float minSpan[] = {1.5f, 120.0f, 0.4f};
            if (fabs(referenceSpan) < minSpan[sensor_]) out.message = ReadyNarrow;
            // A negative slope is normal for differential probes: compare signs.
            if ((c0 < 0) != (active.c0 < 0)) out.message = ReadyInverted;
        } else if (fabsf(a.reference - a.shown) > 2.0f) out.message = ReadyLargeOffset;
        const double c1 = a.reference - c0 * a.raw;
        out.value = {float(c0), float(c1)};
        out.valid = isfinite(out.value.c0) && isfinite(out.value.c1) && fabsf(out.value.c0) >= 1e-12f;
        if (!out.valid) out.message = PointsTooClose;
        return out;
    }

    /** Accept "7,01" or "7.01"; reject partial numbers. */
    static bool parse(const char* text, float& out) {
        char copy[16]{};
        size_t n = 0;
        if (!text) return false;
        for (; text[n]; ++n) {
            if (n + 1 >= sizeof(copy)) return false;
            const char c = text[n] == ',' ? '.' : text[n];
            if (!((c >= '0' && c <= '9') || c == '.' || (c == '-' && n == 0))) return false;
            copy[n] = c;
        }
        char* end = nullptr;
        out = strtof(copy, &end);
        return n && end != copy && !*end && isfinite(out);
    }

private:
    struct Point { bool hasMeasure = false, hasReference = false; float shown = 0, reference = 0; double raw = 0; };
    bool pointAllowed_(uint8_t point) const { return point < (twoPoints() ? 2U : 1U); }
    uint8_t sensor_ = HmiCalibrationProtocol::SensorCount;
    Point points_[2]{};
};
