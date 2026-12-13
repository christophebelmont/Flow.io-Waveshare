
static void modeMatrix()
{
    {
        PoolLogicModule pool;
        pool.prepare(PoolOperatingMode::Automatic);
        pool.heaterAutoMode_ = true;
        pool.heaterSetpoint_ = 30;
        pool.tick();
        assert(pool.guided[pool.filtrationDeviceSlot_]);
        pool.tick(301000);
        assert(pool.guided[pool.heaterDeviceSlot_]);
        pool.disabled[pool.heaterDeviceSlot_] = true;
        pool.tick();
        assert(!pool.guided[pool.filtrationDeviceSlot_]);
        assert(!pool.heatAssistFlags_ && pool.heaterAutoMode_);
        assert(pool.heatAssistReason_ == PoolLogicModule::HeatAssistReason::Disabled);
        pool.window = true;
        pool.tick();
        assert(pool.guided[pool.filtrationDeviceSlot_]);
    }
    {
        PoolLogicModule pool;
        pool.prepare(PoolOperatingMode::Automatic, PoolLogicModule::DisinfectionActiveOxygen);
        pool.o2PendingMl_ = 500;
        pool.disabled[pool.orpPumpDeviceSlot_] = true;
        pool.tick();
        assert(!pool.guided[pool.filtrationDeviceSlot_] && pool.o2PendingMl_ == 500);
    }
    {
        PoolLogicModule pool;
        pool.heaterAutoMode_ = true;
        pool.disabled[pool.heaterDeviceSlot_] = true;
        pool.prepare(PoolOperatingMode::Automatic);
        pool.tick(3600000);
        assert(!pool.guided[pool.filtrationDeviceSlot_]);
        assert(pool.heatAssistReason_ == PoolLogicModule::HeatAssistReason::Disabled);
        pool.disabled[pool.heaterDeviceSlot_] = false;
        pool.tick();
        assert(pool.heatAssistReason_ == PoolLogicModule::HeatAssistReason::ProbeRunning);
        pool.disabled[pool.heaterDeviceSlot_] = true;
        pool.tick();
        assert(!pool.guided[pool.filtrationDeviceSlot_] && !pool.heatAssistFlags_);
    }
    for (uint8_t treatment = 0; treatment <= 3; ++treatment) {
        PoolLogicModule automatic;
        automatic.window = true;
        automatic.levelLow = true;
        automatic.prepare(PoolOperatingMode::Automatic, treatment);
        automatic.tick();
        automatic.tick(11 * 60000);
        automatic.tick();
        assert(automatic.guided[automatic.filtrationDeviceSlot_]);
        assert(automatic.guided[automatic.phPumpDeviceSlot_]);
        assert(automatic.guided[automatic.fillingDeviceSlot_]);
        assert(automatic.guided[automatic.orpPumpDeviceSlot_] == (treatment == 0 || treatment == 2));
        assert(automatic.guided[automatic.swgDeviceSlot_] == (treatment == 1));

        PoolLogicModule manual;
        manual.air = -10; manual.levelLow = true; manual.window = true; manual.heaterAutoMode_ = true;
        manual.o2PendingMl_ = 500;
        manual.prepare(PoolOperatingMode::Manual, treatment);
        manual.tick(15 * 60000);
        for (auto on : manual.guided) assert(!on);
        manual.guided[manual.filtrationDeviceSlot_] = manual.actual[manual.filtrationDeviceSlot_] = true;
        manual.tick(15 * 60000);
        assert(!manual.guided[manual.phPumpDeviceSlot_]);
        assert(!manual.guided[manual.orpPumpDeviceSlot_]);
        assert(!manual.guided[manual.heaterDeviceSlot_]);
        assert(PoolLogicModule::serviceManualControlAllowed_(&manual, manual.phPumpDeviceSlot_));

        PoolLogicModule winter;
        winter.air = -10; winter.levelLow = true; winter.heaterAutoMode_ = true; winter.o2PendingMl_ = 500;
        winter.prepare(PoolOperatingMode::Winter, treatment);
        winter.tick(15 * 60000);
        assert(winter.guided[winter.filtrationDeviceSlot_]);
        for (auto slot : {winter.phPumpDeviceSlot_, winter.orpPumpDeviceSlot_, winter.swgDeviceSlot_,
                winter.robotDeviceSlot_, winter.heaterDeviceSlot_, winter.fillingDeviceSlot_}) assert(!winter.guided[slot]);
        assert(!PoolLogicModule::serviceManualControlAllowed_(&winter, winter.phPumpDeviceSlot_));
        assert(winter.o2PendingMl_ == 500);
        winter.air = 1; winter.tick();
        assert(winter.guided[winter.filtrationDeviceSlot_]); // Freeze hold after startup.
        winter.air = 10; winter.tick();
        assert(!winter.guided[winter.filtrationDeviceSlot_]);
        winter.window = true; winter.tick();
        assert(winter.guided[winter.filtrationDeviceSlot_]); // Winter retains the normal schedule.
        winter.pressureAlarm = true; winter.tick();
        assert(!winter.guided[winter.filtrationDeviceSlot_]);
    }
}

static void runningTransitions()
{
    PoolLogicModule p;
    p.window = true;
    p.prepare(PoolOperatingMode::Automatic);
    p.tick(); p.tick(6 * 60000); p.tick();
    assert(p.guided[p.phPumpDeviceSlot_] && p.guided[p.orpPumpDeviceSlot_]);
    p.forced[p.phPumpDeviceSlot_] = true;
    p.phCorrectionType_ = uint8_t(PoolPhCorrection::Disabled);
    p.tick();
    assert(!p.guided[p.phPumpDeviceSlot_] && !p.forced[p.phPumpDeviceSlot_]);
    assert(p.guided[p.filtrationDeviceSlot_]);
    p.tick();
    assert(p.guided[p.orpPumpDeviceSlot_]);
    p.operatingMode_ = uint8_t(PoolOperatingMode::Winter);
    p.forced[p.orpPumpDeviceSlot_] = true;
    p.tick();
    assert(!p.guided[p.orpPumpDeviceSlot_] && !p.forced[p.orpPumpDeviceSlot_]);
    assert(!p.phPidEnabled_ && !p.orpPidEnabled_);
    p.operatingMode_ = uint8_t(PoolOperatingMode::Manual);
    p.tick();
    assert(p.guided[p.filtrationDeviceSlot_]); // Manu does not create a new filtration demand.
    p.guided[p.filtrationDeviceSlot_] = p.actual[p.filtrationDeviceSlot_] = false;
    p.tick();
    assert(!p.guided[p.filtrationDeviceSlot_]);
    p.operatingMode_ = uint8_t(PoolOperatingMode::Automatic);
    p.phCorrectionType_ = uint8_t(PoolPhCorrection::Minus);
    p.tick(); p.tick();
    assert(!p.guided[p.phPumpDeviceSlot_]); // Fresh circulation delay after restart.
    p.tick(6 * 60000); p.tick();
    assert(p.guided[p.phPumpDeviceSlot_]);
    p.analogValid = false; p.tick();
    assert(!p.guided[p.phPumpDeviceSlot_] && !p.guided[p.orpPumpDeviceSlot_]);
}

static void phDirectionAndDisabledTreatment()
{
    PoolLogicModule p;
    p.window = true;
    p.ph = 6;
    p.phCorrectionType_ = uint8_t(PoolPhCorrection::Plus);
    p.operatingMode_ = uint8_t(PoolOperatingMode::Automatic);
    p.disinfectionType_ = PoolLogicModule::DisinfectionDisabled;
    p.tick(); p.tick(); p.tick(6 * 60000); p.tick();
    assert(p.guided[p.phPumpDeviceSlot_]);
    assert(!p.guided[p.orpPumpDeviceSlot_] && !p.guided[p.swgDeviceSlot_]);
    p.phCorrectionType_ = uint8_t(PoolPhCorrection::Minus);
    p.tick(); p.tick();
    assert(!p.guided[p.phPumpDeviceSlot_]);
}

static void persistedMigration()
{
    for (bool enabled : {false, true}) for (bool automatic : {false, true}) for (bool winter : {false, true}) {
        PoolLogicModule p;
        auto& nvs = p.storage.records;
        nvs[NvsKeys::PoolLogic::Enabled] = enabled;
        nvs[NvsKeys::PoolLogic::AutoMode] = automatic;
        nvs[NvsKeys::PoolLogic::WinterMode] = winter;
        nvs[NvsKeys::PoolLogic::PhAutoMode] = true;
        nvs[NvsKeys::PoolLogic::PhDosePlus] = true;
        nvs[NvsKeys::PoolLogic::OrpAutoMode] = true;
        assert(p.migrateModes_());
        assert(p.operatingMode() == (!enabled || !automatic ? PoolOperatingMode::Manual : winter ? PoolOperatingMode::Winter : PoolOperatingMode::Automatic));
        assert(p.phCorrection() == PoolPhCorrection::Plus);
        assert(!nvs.count(NvsKeys::PoolLogic::Enabled));
        p.operatingMode_ = uint8_t(PoolOperatingMode::Manual);
        p.storage.set(p.operatingModeVar_, uint8_t(PoolOperatingMode::Manual));
        assert(p.migrateModes_());
        assert(p.operatingMode() == PoolOperatingMode::Manual);
    }
    for (uint8_t treatment = 0; treatment <= 3; ++treatment) {
        PoolLogicModule p;
        p.disinfectionType_ = treatment;
        assert(p.migrateModes_());
        assert(p.disinfectionType_ == (treatment == 0 ? 3 : treatment));
        assert(p.phCorrection() == PoolPhCorrection::Disabled);
    }
    for (int failure = 0; failure < 4; ++failure) {
        PoolLogicModule first;
        first.storage.records = {{NvsKeys::PoolLogic::Enabled,1}, {NvsKeys::PoolLogic::AutoMode,1},
            {NvsKeys::PoolLogic::PhAutoMode,1}, {NvsKeys::PoolLogic::OrpAutoMode,1}};
        first.storage.writesBeforeFailure = failure;
        assert(!first.migrateModes_());
        assert(first.storage.records.count(NvsKeys::PoolLogic::Enabled));
        PoolLogicModule reboot;
        reboot.storage.records = first.storage.records;
        reboot.storage.loadPersistentVar(reboot.operatingModeVar_);
        reboot.storage.loadPersistentVar(reboot.phCorrectionTypeVar_);
        reboot.storage.loadPersistentVar(reboot.disinfectionTypeVar_);
        assert(reboot.migrateModes_());
        assert(reboot.operatingMode() == PoolOperatingMode::Automatic);
        assert(reboot.phCorrection() == PoolPhCorrection::Minus);
    }
}

static void corruptStoredModes()
{
    PoolLogicModule p;
    p.storage.records[NvsKeys::PoolLogic::ModesMigrated] = 1;
    p.storage.records[NvsKeys::PoolLogic::OperatingMode] = 255;
    p.storage.records[NvsKeys::PoolLogic::PhCorrectionType] = 255;
    p.storage.loadPersistentVar(p.operatingModeVar_);
    p.storage.loadPersistentVar(p.phCorrectionTypeVar_);
    assert(p.migrateModes_());
    assert(p.operatingMode() == PoolOperatingMode::Manual);
    assert(p.phCorrection() == PoolPhCorrection::Disabled);
}

static void leasesAndValidation()
{
    PoolLogicModule p;
    p.forced[p.filtrationDeviceSlot_] = true;
    p.prepare(PoolOperatingMode::Automatic);
    assert(p.forced[p.filtrationDeviceSlot_] && p.releases == 0); // Compatible lease survives boot.
    p.operatingMode_ = uint8_t(PoolOperatingMode::Winter);
    p.failRelease = true;
    p.pressureAlarm = true;
    p.guided[p.filtrationDeviceSlot_] = p.actual[p.filtrationDeviceSlot_] = true;
    p.tick();
    assert(!p.guided[p.filtrationDeviceSlot_]); // Pressure remains authoritative during failed persistence.
    assert(p.appliedMode_ != p.operatingMode_);
    assert(!PoolLogicModule::serviceManualControlAllowed_(&p,p.phPumpDeviceSlot_));
    p.failRelease = false; p.tick();
    assert(p.appliedMode_ == p.operatingMode_ && !p.forced[p.filtrationDeviceSlot_]);
    for (const char* json : {"{\"poollogic/modes\":{\"operating_mode\":3}}", "{\"poollogic/modes\":{\"operating_mode\":-1}}", "{\"poollogic/modes\":{\"operating_mode\":true}}", "{\"poollogic/ph\":{\"correction_type\":3}}"}) {
        StaticJsonDocument<256> doc;
        assert(!deserializeJson(doc,json));
        assert(!PoolLogicModule::validateModes_(&p, ConfigCandidate(doc.as<JsonObjectConst>())));
    }
}

static void modeCommandContract()
{
    PoolLogicModule p;
    char reply[256];
    for (const char* args : {"{\"value\":0}", "{\"value\":1}", "{\"value\":2}"}) {
        const CommandRequest req{"poollogic.operating_mode.set", nullptr, args};
        assert(p.cmdOperatingModeSet_(req, reply, sizeof(reply)));
    }
    const CommandRequest nested{"poollogic.operating_mode.set",
        "{\"cmd\":\"poollogic.operating_mode.set\",\"args\":{\"value\":2}}", nullptr};
    assert(p.cmdOperatingModeSet_(nested, reply, sizeof(reply)));
    assert(p.operatingMode() == PoolOperatingMode::Winter);
    const auto saved = p.operatingMode_;
    for (const char* args : {"{\"value\":3}", "{\"value\":-1}", "{\"value\":true}", "{\"value\":\"Auto\"}", "{\"value\":1.5}", "{}"}) {
        const CommandRequest req{"poollogic.operating_mode.set", nullptr, args};
        assert(!p.cmdOperatingModeSet_(req, reply, sizeof(reply)));
        assert(p.operatingMode_ == saved);
    }
    p.storage.writesBeforeFailure = 0;
    const CommandRequest req{"poollogic.operating_mode.set", nullptr, "{\"value\":0}"};
    assert(!p.cmdOperatingModeSet_(req, reply, sizeof(reply)));
    assert(p.operatingMode_ == saved);
}

static void lowPressureDuringFiltrationStop()
{
    PoolLogicModule p;
    const auto slot = p.filtrationDeviceSlot_;
    auto& fsm = p.filtrationFsm_;
    fsm.known = fsm.on = true;
    fsm.stateSinceMs = 1000;
    const uint32_t now = fsm.stateSinceMs + (p.psiStartupDelaySec_ + 1U) * 1000U;
    auto condition = [&](uint32_t time) { return PoolLogicModule::condPsiLowStatic_(&p, time); };
    p.actual[slot] = true;
    p.psi = 0;
    assert(condition(fsm.stateSinceMs + 1000) == AlarmCondState::False); // Startup grace.
    assert(condition(now) == AlarmCondState::True); // Real low pressure.
    p.filtrationFeedback.appliedValid = true;
    p.filtrationFeedback.applied.running = false;
    p.filtrationFeedback.phase = PoolCommandPhase::Confirming;
    p.filtrationFeedback.changedAtMs = now;
    assert(condition(now + 3000) == AlarmCondState::False); // Acknowledged stop, readback lag.
    assert(condition(now + 6000) == AlarmCondState::True); // Never mask a stuck running pump indefinitely.
    p.filtrationFeedback.phase = PoolCommandPhase::Expired;
    assert(condition(now + 1000) == AlarmCondState::True); // Failed stop retains protection.
    p.filtrationFeedback.appliedValid = false;
    p.actualValid = false;
    assert(condition(now) == AlarmCondState::True); // Missing feedback cannot hide the fault.
    p.actualValid = true;
    p.actual[slot] = false; // Hardware stopped before the PoolLogic FSM updates.
    assert(fsm.on && condition(now) == AlarmCondState::False);
    assert(condition(now + 3000) == AlarmCondState::False); // Longer than alarm activation delay.
    bool started = false, stopped = false;
    p.syncDeviceState_(slot, fsm, now + 3000, started, stopped);
    assert(stopped && !fsm.on && condition(now + 3000) == AlarmCondState::False);
    p.actual[slot] = true;
    p.syncDeviceState_(slot, fsm, now + 4000, started, stopped);
    assert(started && condition(now + 4000) == AlarmCondState::False);
    p.psi = 1;
    assert(condition(now + 4000 + 3600000) == AlarmCondState::False); // Normal pressure after restart.
    p.psi = 0;
    assert(condition(now + 4000 + 3600000) == AlarmCondState::True); // Protection still works.
}

static void robotWeekdays()
{
    bool days[7]{};
    for (uint8_t selected = 0; selected < 7; ++selected) {
        assert(!robotAutomaticDemand(days, true, selected, false, true, 0, 0, false, 0, 240));
        days[selected] = true;
        for (uint8_t day = 0; day < 7; ++day)
            assert(robotAutomaticDemand(days, true, day, false, true, 0, 0, false, 0, 240) == (day == selected));
        assert(!robotAutomaticDemand(days, false, selected, false, true, 0, 0, false, 0, 240));
        assert(!robotAutomaticDemand(days, true, selected, true, true, 3600, 30, false, 0, 120));
        assert(!robotAutomaticDemand(days, true, selected, false, false, 3600, 30, true, 60, 120));
        assert(!robotAutomaticDemand(days, true, selected, false, true, 1799, 30, false, 0, 120));
        assert(robotAutomaticDemand(days, true, selected, false, true, 1800, 30, false, 0, 120));
        assert(robotAutomaticDemand(days, true, selected, false, true, 14399, 0, true, 14399, 240));
        assert(!robotAutomaticDemand(days, true, selected, false, true, 14400, 0, true, 14400, 240));
        days[selected] = false;
    }
    PoolLogicModule manual;
    manual.prepare(PoolOperatingMode::Manual, 0);
    manual.guided[manual.filtrationDeviceSlot_] = true;
    for (bool window : {false, true, false}) {
        manual.window = window;
        manual.tick(60000);
        assert(manual.guided[manual.filtrationDeviceSlot_]);
    }
}

static void refillTimeout()
{
    PoolLogicModule pool;
    pool.prepare(PoolOperatingMode::Automatic);
    const auto slot = pool.fillingDeviceSlot_;
    assert(pool.fillingMaxMinutes_ == 60);
    pool.levelLow = true;
    pool.tick();
    pool.tick();
    pool.tick(3599000);
    assert(pool.guided[slot]);
    pool.tick(1000);
    assert(!pool.guided[slot] && !pool.policies[slot].allowOn);
    pool.tick();
    assert(!pool.guided[slot]);
    pool.digitalValid = false;
    pool.levelLow = false;
    pool.tick();
    assert(pool.fillingTimedOut_);
    pool.digitalValid = true;
    pool.tick();
    assert(!pool.fillingTimedOut_);
    pool.levelLow = true;
    pool.fillingMaxMinutes_ = 0;
    pool.tick();
    pool.tick();
    pool.tick(7200000);
    assert(pool.guided[slot]);
    pool.fillingMaxMinutes_ = 1;
    pool.tick();
    assert(!pool.guided[slot]);

    PoolLogicModule manual;
    manual.prepare(PoolOperatingMode::Manual);
    manual.fillingMaxMinutes_ = 1;
    manual.fillingMinOnSec_ = 120;
    manual.actual[slot] = manual.guided[slot] = true;
    manual.tick();
    manual.tick(60000);
    assert(!manual.guided[slot]);
}

int main()
{
    refillTimeout();
    robotWeekdays();
    lowPressureDuringFiltrationStop(); modeMatrix(); runningTransitions(); phDirectionAndDisabledTreatment(); persistedMigration(); leasesAndValidation(); modeCommandContract(); corruptStoredModes();
}
