#pragma once
#include "Core/Services/PoolActuatorTypes.h"

/** Manufacturer profiles are resolved in firmware; the UI persists only the model identifier. */
inline bool applyPoolSerialProfile(PoolSerialModel model, PoolDriverConfig& c)
{
    if (model != PoolSerialModel::AquaGem && model != PoolSerialModel::Polytropic &&
        !poolSerialInverPro(model) && !poolSerialRpmPump(model) &&
        !poolSerialSeparateModeHeatPump(model)) return false;
    c.capabilities = {};
    c.capabilities.kind = PoolControlKind::Rs485;
    c.serial = {};
    auto& s = c.serial;
    s.model = model;
    s.timeoutMs = 500;
    s.hasFeedback = true;
    if (model == PoolSerialModel::AquaGem) {
        c.capabilities.unit = PoolSetpointUnit::Rpm;
        c.capabilities.minimum = 1200; c.capabilities.maximum = 2900; c.capabilities.startup = 2900;
        s.protocol = RegisterWireProtocol::AquaGem;
        s.address = 0xAA; s.line.baud = 1200; s.line.quietMs = 50;
        s.control = PoolSerialControl::SetpointOrStop;
        s.runningSource = PoolRunningSource::DeviceStatus;
        s.setpoint = {3001, 0xD0, RegisterOperation::WriteSingle};
        s.feedback = {2001, 0xC3, RegisterOperation::Read};
        s.stopValue = 1; s.pollMs = 500; s.line.minimumRequestIntervalMs = 500;
        s.line.lateResponseGuardMs = 450;
        s.startupFeedbackDelayMs = 60000;
    } else if (poolSerialInverPro(model)) {
        // Running capacity 30-100 % in 5 % steps; register 3001 = 0 stops the pump.
        c.capabilities.unit = PoolSetpointUnit::SpeedPercent;
        c.capabilities.minimum = 30; c.capabilities.maximum = 100; c.capabilities.startup = 100;
        s.address = 0xAA; s.line.baud = 9600; s.line.quietMs = 50;
        s.control = PoolSerialControl::SetpointOrStop;
        s.runningSource = PoolRunningSource::DeviceStatus;
        s.setpoint = {3001, 0x10, RegisterOperation::WriteMultiple};
        s.feedback = {kInverProBlocks[0].address, 3, RegisterOperation::Read};
        s.stopValue = 0; s.rawStep = 5;
        // The pump leaves remote control without traffic: keep polling it every second.
        // Telemetry alternates with the feedback read: each V1.5 block is read every 6 s.
        s.pollMs = 1000; s.timeoutMs = 1000; s.staleMs = 6000; s.telemetryStaleMs = 15000;
        s.telemetryProfile = model == PoolSerialModel::InverProV15 ?
            PoolTelemetryProfile::InverProV15 : PoolTelemetryProfile::InverProV1;
    } else if (poolSerialRpmPump(model)) {
        // From the manufacturers' manuals; not yet validated on a real pump.
        c.capabilities.unit = PoolSetpointUnit::Rpm;
        s.address = 1; s.line.quietMs = 50;
        s.pollMs = 1000; s.timeoutMs = 1000; s.staleMs = 8000; s.telemetryStaleMs = 20000;
        if (model == PoolSerialModel::SpeckBadu) {
            // Zero-based addresses: 40000 is register 40001. Start/stop is edge-controlled.
            c.capabilities.minimum = 600; c.capabilities.maximum = 3000; c.capabilities.startup = 2850;
            s.line.baud = 19200;
            s.run = {40000, 6, RegisterOperation::WriteSingle};
            s.setpoint = {40004, 6, RegisterOperation::WriteSingle};
            s.feedback = {40003, 3, RegisterOperation::Read};
            // No running register: the pump turns at about 100 rpm or more when running.
            s.runningSource = PoolRunningSource::FeedbackThreshold; s.runningThreshold = 50;
            s.telemetryProfile = PoolTelemetryProfile::SpeckBadu;
        } else {
            c.capabilities.minimum = 800; c.capabilities.maximum = 3400; c.capabilities.startup = 2900;
            s.line.baud = 9600;
            s.run = {8, 6, RegisterOperation::WriteSingle}; s.runValue = 1; s.stopValue = 2;
            s.setpoint = {9, 6, RegisterOperation::WriteSingle};
            s.status = {3, 4, RegisterOperation::Read}; s.runningMask = 1;
            s.feedback = {1, 4, RegisterOperation::Read};
            s.telemetryProfile = PoolTelemetryProfile::EmauxSpv;
        }
    } else if (poolSerialSeparateModeHeatPump(model)) {
        // From owners' working integrations; not yet validated with Flow.io.
        c.capabilities.unit = PoolSetpointUnit::Celsius;
        c.capabilities.maximum = 40; c.capabilities.startup = 25;
        s.address = 1; s.line.baud = 9600; s.line.quietMs = 100;
        s.pollMs = 1500; s.timeoutMs = 1000; s.staleMs = 20000; s.telemetryStaleMs = 45000;
        s.separateMode = true;
        s.runningMask = 1;
        if (model == PoolSerialModel::Phnix) {
            c.capabilities.minimum = 10;
            s.run = {1011, 6, RegisterOperation::WriteSingle};
            s.status = {1011, 3, RegisterOperation::Read};
            s.modeRegister = 1012;
            s.modes = {3, {{"Heating", 1}, {"Cooling", 0}, {"Auto", 2}}};
            s.setpoint = {1135, 6, RegisterOperation::WriteSingle};
            s.feedback = {1135, 3, RegisterOperation::Read};
            s.rawPerUnit = 10; s.feedbackUnitsPerRaw = .1f;
            s.telemetryProfile = PoolTelemetryProfile::Phnix;
        } else {
            c.capabilities.minimum = 12;
            s.run = {0, MODBUS_FC_WRITE_SINGLE_COIL, RegisterOperation::WriteSingle}; s.runValue = 0xFF00;
            s.status = {0, MODBUS_FC_READ_COILS, RegisterOperation::Read};
            s.modeRegister = 0;
            s.modes = {3, {{"Heating", 1}, {"Cooling", 2}, {"Auto", 0}}};
            s.setpoint = {2, 6, RegisterOperation::WriteSingle};
            s.feedback = {2, 3, RegisterOperation::Read};
            // raw = 2 x temperature + 60, whole degrees only.
            s.rawPerUnit = 2; s.rawOffset = 60; s.rawStep = 2;
            s.feedbackUnitsPerRaw = .5f; s.feedbackOffset = -30;
            s.telemetryProfile = PoolTelemetryProfile::Fairland;
        }
    } else {
        c.capabilities.unit = PoolSetpointUnit::Celsius;
        c.capabilities.minimum = 0; c.capabilities.maximum = 60; c.capabilities.startup = 25;
        s.address = 17; s.line.baud = 9600;
        s.run = {1000, 6, RegisterOperation::WriteSingle};
        s.setpoint = {1001, 6, RegisterOperation::WriteSingle};
        s.status = {1000, 3, RegisterOperation::Read};
        s.feedback = {1001, 3, RegisterOperation::Read};
        s.runningMask = 0x10; s.rawPerUnit = 10; s.feedbackUnitsPerRaw = .1f;
        // v6: bits 0–3 select mode, bit 4 is ON/OFF (1 = ON); bits 5–15 remain zero.
        s.modes = {7, {{"Heating Smart", 0x15}, {"Heating Boost", 0x16}, {"Heating Eco", 0x17},
                       {"Cooling Smart", 0x12}, {"Cooling Boost", 0x13}, {"Cooling Eco", 0x14}, {"Auto", 0x11}}};
        s.telemetryProfile = PoolTelemetryProfile::HeatPumpPoly;
        s.staleMs = 8000;
    }
    return true;
}
