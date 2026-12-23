static void overridePublication()
{
    const uint64_t initialMs = nowMs;
    const uint64_t initialUtc = utc;
    PoolDeviceModule module;
    module.restoreOverrides_();
    PoolLogicModule logic(module);
    auto& events = module.store.notifications;
    const DataKey filtration = DataKeys::PoolDeviceOverrideBase + logic.filtrationDeviceSlot_;
    const DataKey robot = DataKeys::PoolDeviceOverrideBase + logic.robotDeviceSlot_;
    std::vector<int> outputRefreshes;
    module.io.ctx = &outputRefreshes;
    module.io.setOutputControlState = [](void* ctx, int output, int, const ActuatorControlState*, bool refreshCountdown) {
        if (refreshCountdown) static_cast<std::vector<int>*>(ctx)->push_back(output);
    };
    assert(logic.runtimeSnapshotAffectsKey(4, filtration) && !logic.runtimeSnapshotAffectsKey(5, filtration));
    assert(logic.runtimeSnapshotAffectsKey(5, robot) && !logic.runtimeSnapshotAffectsKey(4, robot));
    for (uint16_t route : {4, 5}) {
        assert(!logic.runtimeSnapshotAffectsKey(route, DATAKEY_IO_BASE));
        assert(!logic.runtimeSnapshotAffectsKey(route, DATAKEY_POOL_DEVICE_STATE_BASE));
        assert(!logic.runtimeSnapshotAffectsKey(route, DataKeys::PoolDeviceOverrides));
        assert(logic.runtimeSnapshotAffectsKey(route, DataKeys::PoolDeviceOverrideDuration));
    }

    const auto advance = [&](uint32_t ms) {
        nowMs += ms;
        utc = initialUtc + (nowMs - initialMs) / 1000;
        module.tickDevices_(millis(), false);
    };
    advance(0); // Initial control availability.
    events.clear();
    advance(30000);
    assert(events.empty());

    char reply[256]{};
    using Cmd = ActuatorOverrideCommand;
    const auto command = [&](const char* args, Cmd action) {
        return module.svcOverrideCommandImpl_({nullptr, nullptr, args}, reply, sizeof(reply), action);
    };
    assert(command(R"({"slot":3,"duration_s":25})", Cmd::On));
    assert(events == std::vector<DataKey>{filtration});
    assert(outputRefreshes.empty());
    events.clear();
    for (uint32_t seconds = 1; seconds < 10; ++seconds) {
        advance(1000);
        assert(events.empty() && outputRefreshes.empty());
        assert(module.slots_[logic.filtrationDeviceSlot_].control.remainingSec == 25 - seconds);
    }
    advance(1000);
    assert(events == std::vector<DataKey>{filtration});
    assert(outputRefreshes == std::vector<int>{logic.filtrationDeviceSlot_});
    events.clear();
    outputRefreshes.clear();
    advance(10000);
    assert(events == std::vector<DataKey>{filtration});
    assert(outputRefreshes == std::vector<int>{logic.filtrationDeviceSlot_});
    events.clear();
    outputRefreshes.clear();
    advance(5000);
    assert(events == std::vector<DataKey>{filtration});
    assert(outputRefreshes.empty());
    assert(module.slots_[logic.filtrationDeviceSlot_].control.mode == ActuatorControlMode::Guided);
    events.clear();
    advance(30000);
    assert(events.empty());

    assert(command(R"({"minutes":45})", Cmd::Duration));
    assert(events == std::vector<DataKey>{DataKeys::PoolDeviceOverrideDuration});
    events.clear();
    assert(command(R"({"minutes":45})", Cmd::Duration));
    assert(events.empty());
    nowMs = initialMs;
    utc = initialUtc;
}

struct ControllerStates : IRuntimeSnapshotProvider {
    std::map<std::string, std::string> states;
    const char* names[4] = {"rt/poollogic/ph", "rt/poollogic/orp", "rt/poollogic/heat_assist", "rt/poollogic/disinfection"};
    uint16_t runtimeSnapshotCount() const override { return 4; }
    const char* runtimeSnapshotSuffix(uint16_t i) const override { return names[i]; }
    RuntimeRouteClass runtimeSnapshotClass(uint16_t) const override { return RuntimeRouteClass::NumericThrottled; }
    bool runtimeSnapshotAffectsKey(uint16_t, DataKey) const override { return false; }
    bool buildRuntimeSnapshot(uint16_t i, char* out, size_t len, uint32_t&) const override {
        const auto it = states.find(names[i]);
        return it != states.end() && size_t(snprintf(out, len, "%s", it->second.c_str())) < len;
    }
};

// Every controller refusal must name the published fact behind it.
static void refusalReasons()
{
    PoolDeviceModule module;
    enum : uint8_t { Filtration, Ph, Disinfection, Robot, Filling, Generator, Heater, Free };
    struct World {
        PoolOperatingMode mode = PoolOperatingMode::Automatic;
        PoolDisinfectionMethod method = PoolDisinfectionMethod::ChlorineBromine;
        AlarmId alarm = AlarmId::None;
        IoId missing = IO_ID_INVALID;
        float water = 12.34f;
        uint8_t levelLow = 0;
        int start = 0, stop = 24;
    };
    static World world;
    world = World{};
    PoolConfigurationService config{};
    config.manualControlAllowed = [](void*, uint8_t) { return false; };
    config.getOperatingConfiguration = [](void*, PoolOperatingConfiguration* out) {
        out->available = true; out->operatingMode = world.mode;
        out->phAutoMode = out->heaterAutoMode = true;
        out->phSetpoint = 7.2f; out->orpSetpointMv = 700; out->heaterSetpointC = 27;
        return true;
    };
    config.getCharacteristics = [](void*, PoolCharacteristics* out) {
        out->disinfectionMethod = world.method; return true;
    };
    config.getDeviceAssignments = [](void*, PoolDeviceAssignments* out) {
        *out = {Filtration, Ph, Disinfection, Robot, Filling, Generator, Heater}; return true;
    };
    AlarmService alarms{};
    alarms.isActive = [](void*, AlarmId id) { return world.alarm != AlarmId::None && id == world.alarm; };
    ConfigStoreService store{};
    store.visitValues = [](void*, const char*, const char* key, ConfigReadVisitor visit, void* ctx) {
        ConfigReadValue value;
        const std::map<std::string, int> ids{{"ph_io_id", 1}, {"dis_io_id", 2}, {"wat_temp_io_id", 3}, {"pool_lvl_io_id", 4}, {"air_temp_io_id", 5},
            {"filtr_start_clc", world.start}, {"filtr_stop_clc", world.stop}, {"dly_pid_min", 5}, {"robot_dur_min", 60},
            {"robot_delay_min", 5}, {"robot_day_1", 1}, {"robot_day_2", 1}, {"robot_day_3", 1}, {"robot_day_4", 1},
            {"robot_day_5", 1}, {"robot_day_6", 1}, {"robot_day_7", 1}};
        const auto id = ids.find(key);
        if (id != ids.end()) value.integer = id->second;
        else { value.type = ConfigReadValue::Type::Real; value.real = 15.0; }
        visit(ctx, key, value);
        return true;
    };
    module.io.readAnalog = [](void*, IoId id, float* out, uint32_t*, IoSeq*) {
        *out = world.water; return id == world.missing ? IO_ERR_NOT_READY : IO_OK;
    };
    module.io.readDigital = [](void*, IoId id, uint8_t* out, uint32_t*, IoSeq*) {
        *out = world.levelLow; return id == world.missing ? IO_ERR_NOT_READY : IO_OK;
    };
    module.poolConfigurationSvc_ = &config;
    module.alarmSvc_ = &alarms;
    module.cfgSvc_ = &store;
    snprintf(module.slots_[0].def.label, sizeof(module.slots_[0].def.label), "Pompe \"A\"");

    using R = PoolRefusal;
    const auto refusal = [&](uint8_t slot, bool on) {
        // The command reply and the display query must agree.
        char args[64], reply[256];
        snprintf(args, sizeof(args), "{\"slot\":%u,\"duration_s\":60}", slot);
        assert(!module.svcOverrideCommandImpl_({nullptr, nullptr, args}, reply, sizeof(reply),
            on ? ActuatorOverrideCommand::On : ActuatorOverrideCommand::Off));
        assert(!module.slots_[slot].overrideTimer.active());
        PoolRefusalDetail sent, asked;
        assert(readPoolRefusalReply(reply, sent));
        assert(module.svcOverrideRefusalImpl_(slot, on, &asked) == POOLDEV_SVC_OK);
        assert(sent.reason == asked.reason && !strcmp(sent.device, asked.device));
        return sent;
    };
    for (auto& slot : module.slots_) slot.overridePolicy.allowOn = false;
    for (uint8_t slot : {Filtration, Ph, Disinfection, Robot, Generator, Heater}) {
        world.alarm = AlarmId::PoolPsiHigh; assert(refusal(slot, true).reason == R::PressureHigh);
        world.alarm = AlarmId::PoolPsiLow; assert(refusal(slot, true).reason == R::PressureLow);
    }
    world.alarm = AlarmId::PoolPhTankLow; assert(refusal(Ph, true).reason == R::PhTankLow);
    world.alarm = AlarmId::PoolChlorineTankLow; assert(refusal(Disinfection, true).reason == R::DisinfectantTankLow);
    world.alarm = AlarmId::PoolPsiHigh; world.levelLow = 0;
    assert(refusal(Filling, true).reason == R::LevelSufficient); // Pressure never blocks the filling.
    world.levelLow = 1; assert(refusal(Filling, true).reason == R::FillTimeout);
    world.alarm = AlarmId::None;
    world.missing = 4; assert(refusal(Filling, true).reason == R::LevelUnavailable);
    world.missing = 1; assert(refusal(Ph, true).reason == R::PhUnavailable);
    world.missing = 2; assert(refusal(Disinfection, true).reason == R::OrpUnavailable);
    world.missing = 3;
    assert(refusal(Generator, true).reason == R::WaterTempUnavailable);
    assert(refusal(Heater, true).reason == R::WaterTempUnavailable);
    world.method = PoolDisinfectionMethod::ActiveOxygen;
    assert(refusal(Disinfection, true).reason == R::WaterTempUnavailable);
    world.missing = IO_ID_INVALID;
    const auto cold = refusal(Generator, true);
    assert(cold.reason == R::WaterTooCold && fabsf(cold.value - 12.3f) < 0.01f && cold.limit == 15.0f);
    assert(refusal(Heater, true).reason == R::WaterTempStale);
    // Nothing published explains these: say so instead of guessing.
    for (uint8_t slot : {Filtration, Robot, Ph, Disinfection, Free}) assert(refusal(slot, true).reason == R::Controller);
    module.slots_[Filtration].overridePolicy.allowOff = false;
    assert(refusal(Filtration, false).reason == R::FreezeProtection);

    for (auto& slot : module.slots_) slot.overridePolicy = ActuatorOverridePolicy{};
    auto& robot = module.slots_[Robot];
    const auto robotReason = [&] { return refusal(Robot, true).reason; };
    robot.dependencies = false;
    const auto stopped = refusal(Robot, true);
    assert(stopped.reason == R::DependencyOff && !strcmp(stopped.device, "Pompe \"A\""));
    robot.dependencies = true;
    robot.overridePolicy.requiredOnMask = 1;
    assert(robotReason() == R::DependencyOff);
    module.slots_[0].actualOn = true; module.slots_[0].feedback.error = MODBUS_RESULT_TIMEOUT;
    assert(module.overrideDependenciesSatisfied_(Robot) == false);
    module.slots_[0].feedback.error = decltype(module.slots_[0].feedback.error){};
    robot.overridePolicy.requiredOnMask = 0;
    robot.maxUptime = true; assert(robotReason() == R::DailyLimit); robot.maxUptime = false;
    robot.def.enabled = false; assert(robotReason() == R::Disabled); robot.def.enabled = true;
    robot.driverReady = false; assert(robotReason() == R::DriverNotReady); robot.driverReady = true;
    robot.overridePolicy.ready = false; assert(robotReason() == R::ControlNotReady); robot.overridePolicy.ready = true;
    module.writesEnabled_ = false; assert(robotReason() == R::Starting); module.writesEnabled_ = true;
    robot.feedback.quality = PoolFeedbackQuality::Stale; assert(robotReason() == R::FeedbackStale);
    robot.feedback.communicationLost = true; assert(robotReason() == R::CommunicationLost);
    robot.feedback.communicationLost = false; robot.feedback.quality = PoolFeedbackQuality::Confirmed;
    const auto savedUtc = utc; utc = 0; assert(robotReason() == R::ClockUnset); utc = savedUtc;

    const auto direct = [&](uint8_t slot, bool on) {
        PoolRefusalDetail why;
        assert(module.setRunning_(slot, on, true, nullptr, &why) != POOLDEV_SVC_OK);
        if (why.reason == R::Controller) module.explainManualRefusal_(slot, on, why);
        module.followRefusalCause_(why);
        return why;
    };
    const auto manual = [&](bool on) { return direct(Robot, on).reason; };
    world.method = PoolDisinfectionMethod::ChlorineBromine;
    // Under automatic control, name the obstacle, never the mode nor a reason to run.
    for (auto& slot : module.slots_) slot.actualOn = false;
    assert(direct(Filtration, true).reason == R::NoObstacle);
    assert(direct(Filtration, false).reason == R::FiltrationInSchedule);
    world.start = world.stop = 0;
    assert(direct(Filtration, true).reason == R::FiltrationOffSchedule);
    module.slots_[Heater].actualOn = true; assert(direct(Filtration, false).reason == R::FiltrationNeeded);
    module.slots_[Heater].actualOn = false;
    module.slots_[Filtration].overridePolicy.allowOn = false; world.alarm = AlarmId::PoolPsiLow;
    assert(direct(Filtration, true).reason == R::PressureLow);
    module.slots_[Filtration].overridePolicy.allowOn = true; world.alarm = AlarmId::None;
    module.slots_[Heater].overridePolicy.requiredOnMask = 1; assert(direct(Heater, true).reason == R::DependencyOff);
    assert(direct(Heater, true).cause.reason == R::FiltrationOffSchedule);
    module.slots_[Filtration].overridePolicy.allowOn = false; world.alarm = AlarmId::PoolPsiLow;
    module.slots_[Heater].overridePolicy.allowOn = true;
    assert(refusal(Heater, true).cause.reason == R::PressureLow); // The command reply carries it too.
    module.slots_[Filtration].overridePolicy.allowOn = true; world.alarm = AlarmId::None;
    module.slots_[Filtration].actualOn = true;
    module.slots_[Filtration].actualOnSinceMs = millis() - 2 * 60000U;
    for (uint8_t slot : {Heater, Ph, Disinfection, Robot}) assert(direct(slot, true).reason == R::CirculationDelay);
    module.slots_[Filtration].actualOnSinceMs = millis() - 6 * 60000U;
    assert(direct(Heater, true).reason == R::NoObstacle); // 12 °C water, 27 °C setpoint.
    world.water = 27.5f; assert(direct(Heater, true).reason == R::HeaterReached);
    world.water = 7.0f; assert(direct(Ph, true).reason == R::PhReached);
    world.water = 7.6f; assert(direct(Ph, true).reason == R::NoObstacle);
    world.water = 750; assert(direct(Disinfection, true).reason == R::OrpReached);
    assert(direct(Generator, true).reason == R::AutomationOff && manual(true) == R::RobotDone);
    ControllerStates published;
    module.controllerStates_ = &published;
    auto& heat = published.states["rt/poollogic/heat_assist"];
    auto& oxygen = published.states["rt/poollogic/disinfection"];
    world.water = 7.6f;
    auto& ph = published.states["rt/poollogic/ph"];
    ph = R"({"in":7.6,"sp":7.2,"en":true,"on":60000,"we":90000,"w":600000})";
    assert(direct(Ph, true).reason == R::DosePause && direct(Ph, true).value == 9);
    ph = R"({"in":7.21,"sp":7.2,"en":true,"on":0,"we":90000,"w":600000})"; assert(direct(Ph, true).reason == R::DoseTooSmall);
    assert(direct(Ph, false).reason == R::DosingRunning && direct(Robot, false).reason == R::RobotRunning);
    heat = R"({"ri":"PROBE_RUNNING","prm":130000,"irm":0})";
    assert(direct(Heater, true).reason == R::ProbeRunning && direct(Heater, true).value == 3);
    assert(direct(Filtration, false).reason == R::FiltrationForProbe);
    heat = R"({"ri":"SETPOINT_INVALID"})"; assert(direct(Heater, true).reason == R::SetpointInvalid);
    heat = R"({"ri":"HEATING"})"; assert(direct(Heater, true).reason == R::NoObstacle);
    module.slots_[Filtration].actualOn = false;
    heat = R"({"ri":"PROBE_WAIT_ADAPTIVE","irm":600000})";
    assert(direct(Heater, true).reason == R::ProbeWait && direct(Heater, true).value == 10);
    world.method = PoolDisinfectionMethod::ActiveOxygen;
    module.slots_[Disinfection].overridePolicy.requiredOnMask = 1;
    oxygen = R"({"o2":{"block_s":"none","pending_ml":0.0}})"; assert(direct(Disinfection, true).reason == R::OxygenNotDue);
    oxygen = R"({"o2":{"block_s":"filtration_wait","pending_ml":120.0}})"; assert(direct(Disinfection, true).reason == R::DependencyOff);
    module.slots_[Filtration].actualOn = true;
    assert(direct(Disinfection, true).reason == R::CirculationDelay && direct(Filtration, false).reason == R::FiltrationForOxygen);
    oxygen = R"({"o2":{"block_s":"flow_invalid","pending_ml":120.0}})"; assert(direct(Disinfection, true).reason == R::OxygenFlow);
    world.method = PoolDisinfectionMethod::ChlorineBromine;
    module.controllerStates_ = nullptr;
    world.water = 12.34f; world.mode = PoolOperatingMode::Winter;
    assert(direct(Ph, true).reason == R::WinterStopped && direct(Filtration, false).reason == R::WinterCold);
    world.mode = PoolOperatingMode::Automatic;
    robot.overridePolicy.ready = false; assert(manual(true) == R::ControlNotReady);
    module.writesEnabled_ = false; assert(manual(true) == R::Starting);
    module.writesEnabled_ = robot.overridePolicy.ready = true;
    world.mode = PoolOperatingMode::Manual; assert(manual(true) == R::ControlNotReady);
    config.manualControlAllowed = nullptr;
    robot.dependencies = false; assert(manual(true) == R::DependencyOff); robot.dependencies = true;
    robot.maxUptime = true; assert(manual(true) == R::DailyLimit);

    // A caller with a small buffer keeps a valid reply without the explanation.
    char small[24];
    PoolDeviceModule::writeRefusal_(small, sizeof(small), ErrorCode::Failed, "x", stopped);
    PoolRefusalDetail none;
    assert(!strcmp(small, "{\"ok\":false}") && !readPoolRefusalReply(small, none) && none.reason == R::None);
}

int main() {
 overridePublication();
 refusalReasons();
 PoolDeviceModule module;
 unsigned sensors=0,numbers=0,buttons=0,selects=0;
 struct Capture { unsigned *s,*n,*b,*sel; } capture{&sensors,&numbers,&buttons,&selects};
 HAService ha{}; ha.ctx=&capture;
 ha.addSensor=[](void* p,const HASensorEntry*){++*static_cast<Capture*>(p)->s;return true;};
 ha.addNumber=[](void* p,const HANumberEntry*){++*static_cast<Capture*>(p)->n;return true;};
 ha.addButton=[](void* p,const HAButtonEntry*){++*static_cast<Capture*>(p)->b;return true;};
 ha.addSelect=[](void* p,const HASelectEntry* e){
   ++*static_cast<Capture*>(p)->sel;
   DynamicJsonDocument doc(2048);assert(!deserializeJson(doc,e->optionsJson));assert(doc.size()==16);
   assert(strstr(e->commandTemplate,"to_json"));return true;
 };
 module.haSvc_=&ha; module.restoreOverrides_(); module.registerOverrideHa_();
 assert(sensors==2&&numbers==1&&buttons==3&&selects==1);
 {
   PoolDeviceModule disabled;
   for (auto& slot : disabled.slots_) slot.def.enabled=false;
   disabled.haSvc_=&ha;
   disabled.registerOverrideHa_();
   assert(sensors==2&&numbers==1&&buttons==3&&selects==1);
 }
 using Cmd=ActuatorOverrideCommand;
 char reply[256];
 auto call=[&](const char* args,Cmd action) { return module.svcOverrideCommandImpl_({nullptr,nullptr,args,42},reply,sizeof(reply),action); };
 assert(call(R"({"minutes":45})",Cmd::Duration));
 assert(call(nullptr,Cmd::On));
 assert(module.slots_[0].actualOn && !module.slots_[0].desiredOn);
 assert(module.slots_[0].overrideTimer.state(nowMs).remainingSec==2700);
 assert(module.loggedActor==42 && module.logCount==1);
 assert(call(R"({"option":"pd7 — Equipment"})",Cmd::Select));
 assert(module.slots_[0].actualOn && !module.slots_[7].actualOn);
 assert(module.slots_[0].overrideTimer.active());
 module.slots_[7].desiredOn=true;
 assert(call(R"({"slot":7,"duration_s":900})",Cmd::Off));
 assert(!module.slots_[7].actualOn && module.slots_[7].desiredOn);
 // Reopening an automatic pump with confirmed OFF must still expose release.
 ActuatorControlState cached{};
 cached.automatic=cached.supported=true;
 auto live=module.slots_[7].overrideTimer.presentation(nowMs+3000,cached);
 assert(live.mode==ActuatorControlMode::Forced && !live.value && live.remainingSec==897);
 assert(live.automatic && live.supported);
 assert(module.slots_[0].actualOn);
 assert(!call(R"({"slot":3})",Cmd::On)); // Explicit target requires explicit duration.
 assert(!call(R"({"slot":3,"duration_s":0})",Cmd::On));
 assert(!call(R"({"slot":3,"duration_s":86401})",Cmd::On));
 assert(!call(R"({"slot":3,"duration_s":"900"})",Cmd::On));
 assert(!call(R"({"slot":3,"value":"on","duration_s":900})",Cmd::FromArgs));
 assert(!call(R"({"slot":99,"duration_s":900})",Cmd::On));
 assert(!call(R"({"option":"Equipment"})",Cmd::Select));
 assert(!call(R"({"minutes":0})",Cmd::Duration));
 assert(call(R"({"minutes":15})",Cmd::Duration));
 assert(module.slots_[0].overrideTimer.state(nowMs).remainingSec==2700);
 assert(module.slots_[7].overrideTimer.state(nowMs).remainingSec==900);
 char snapshot[8192]; uint32_t timestamp;
 assert(module.buildOverrideSnapshot_(true,snapshot,sizeof(snapshot),timestamp));
 DynamicJsonDocument doc(16384);assert(!deserializeJson(doc,snapshot));
 assert(doc["actuators"].size()==16 && doc["active_count"]==2);
 assert(doc["actuators"]["pd0"]["actual_on"]==true);
 assert(doc["actuators"]["pd7"]["override_value"]==false);
 assert(module.buildOverrideSnapshot_(false,snapshot,sizeof(snapshot),timestamp));
 assert(!deserializeJson(doc,snapshot));assert(doc["id"]=="pd7");
 assert(doc["duration_minutes"]==15);
 // Reboot keeps independent deadlines and the pre-force manual baseline.
 PoolDeviceModule reboot; reboot.storage.records=module.storage.records;
 nowMs=0; utc=1100; reboot.restoreOverrides_();
 for(auto& s:reboot.slots_) s.desiredOn=s.overrideRestored&&s.overrideBaseline;
 reboot.tickDevices_(0,false);
 assert(reboot.slots_[0].actualOn && !reboot.slots_[7].actualOn);
 assert(reboot.slots_[0].control.remainingSec==2600);
 assert(reboot.slots_[7].control.remainingSec==800 && reboot.slots_[7].desiredOn);
 nowMs=800001;utc=1900;reboot.tickDevices_(nowMs,false);
 assert(reboot.slots_[7].control.mode==ActuatorControlMode::Guided && reboot.slots_[7].actualOn);
 assert(reboot.slots_[0].overrideTimer.active());
 // Latest guided target is used at release; changing duration/selection never changes it.
 reboot.slots_[0].desiredOn=true;
 assert(reboot.svcReleaseOverrideImpl_(0,ActuatorOverrideReason::Released)==POOLDEV_SVC_OK);
 assert(reboot.slots_[0].actualOn && reboot.slots_[0].control.mode==ActuatorControlMode::Guided);
 // A restart without trusted time leaves an active lease visible but physically OFF.
 PoolDeviceModule noClock;noClock.storage.records=module.storage.records;
 utc=0;nowMs=0;noClock.restoreOverrides_();noClock.tickDevices_(0,false);
 assert(noClock.slots_[0].control.mode==ActuatorControlMode::WaitingTime&&!noClock.slots_[0].actualOn);
 utc=1500;noClock.tickDevices_(0,false);assert(noClock.slots_[0].actualOn);
 // Domain and hardware safety cancel the lease, even when normal demand is ON.
 noClock.slots_[0].desiredOn=true;noClock.slots_[0].overridePolicy.allowOn=false;
 noClock.tickDevices_(1,false);assert(!noClock.slots_[0].actualOn&&!noClock.slots_[0].overrideTimer.active());
 noClock.tickDevices_(2,false);assert(!noClock.slots_[0].actualOn);
 // Restore dependency order is independent of slot order; later loss never rearms.
 PoolDeviceModule ordered; ordered.storage.records=module.storage.records;
 ordered.restoreOverrides_();ordered.slots_[0].overridePolicy.requiredOnMask=uint16_t(1)<<12;
 ordered.tickDevices_(0,false);
 assert(!ordered.slots_[0].actualOn&&ordered.slots_[0].overrideTimer.active());
 ordered.slots_[12].desiredOn=true;ordered.tickDevices_(0,false);ordered.tickDevices_(0,false);
 assert(ordered.slots_[0].actualOn);
 ordered.slots_[12].desiredOn=false;ordered.tickDevices_(0,false);ordered.tickDevices_(0,false);
 assert(!ordered.slots_[0].actualOn&&!ordered.slots_[0].overrideTimer.active());
 // Failed writes cannot change an existing lease; failed cancellation blocks restart.
 nowMs=100;utc=1000;module.storage.fail=true;
 assert(!call(R"({"slot":0,"duration_s":300})",Cmd::Off));
 assert(module.slots_[0].overrideTimer.state(nowMs).value);
 assert(!call(R"({"slot":0})",Cmd::Release));
 assert(!module.slots_[0].actualOn&&module.slots_[0].overrideTimer.pendingSave());
 assert(!call(R"({"slot":0,"duration_s":300})",Cmd::On));
 module.storage.fail=false;nowMs=6000;utc=1006;module.tickDevices_(nowMs,false);
 assert(!module.slots_[0].overrideTimer.pendingSave());
 module.slots_[3].overridePolicy.allowOff=false;
 assert(!call(R"({"slot":3,"duration_s":300})",Cmd::Off));
 module.slots_[3].dependencies=false;
 assert(!call(R"({"slot":3,"duration_s":300})",Cmd::On));
 module.slots_[3].dependencies=true;module.slots_[3].maxUptime=true;
 assert(!call(R"({"slot":3,"duration_s":300})",Cmd::On));
 // Duplicate physical output ownership is excluded from the catalogue.
 module.slots_[3].driverConfig.outputs[0]=module.slots_[4].driverConfig.outputs[0];
 assert(!module.overrideSupported_(3)&&!module.overrideSupported_(4));
 assert(!call(R"({"slot":3,"duration_s":300})",Cmd::Off));
 // Independent multi-speed outputs and Modbus endpoints use their guided speed.
 PoolDeviceModule variable; variable.restoreOverrides_();
 auto vcall = [&](const char* json, Cmd action) { return variable.svcOverrideCommandImpl_({nullptr,nullptr,json,42},reply,sizeof(reply),action); };
 auto& discrete=variable.slots_[3];
 discrete.driverConfig.capabilities.kind=PoolControlKind::Discrete;
 discrete.driverConfig.capabilities.stepCount=2;
 discrete.driverConfig.capabilities.steps[0]=50; discrete.driverConfig.capabilities.steps[1]=100;
 discrete.driverConfig.outputs[1]=50;
 discrete.desired.setpoint=50;
 assert(variable.overrideSupported_(3));
 assert(vcall(R"({"slot":3,"duration_s":30})",Cmd::On));
 assert(discrete.actualOn && discrete.desired.setpoint==50 && !discrete.desiredOn);
 discrete.driverConfig.outputs[1]=51; // physical mapping changed: revoke, not rearm.
 variable.tickDevices_(nowMs,false);
 assert(!discrete.actualOn&&!discrete.overrideTimer.active());
 auto& analog=variable.slots_[5];
 analog.driverConfig.capabilities.kind=PoolControlKind::Analog; analog.desired.setpoint=70;
 assert(vcall(R"({"slot":5,"duration_s":30})",Cmd::On));
 assert(analog.actualOn && analog.desired.setpoint==70);
 assert(vcall(R"({"slot":5})",Cmd::Release)); assert(!analog.actualOn);
 auto& serial=variable.slots_[6];
 serial.driverConfig.capabilities.kind=PoolControlKind::Rs485;
 serial.driverConfig.serial.hasFeedback=true;
 serial.driverConfig.serial.address=8;
 serial.desired.setpoint=65;
 serial.feedback.observedValid=false;
 assert(!vcall(R"({"slot":6,"duration_s":30})",Cmd::On));
 serial.feedback.observedValid=true;
 assert(vcall(R"({"slot":6,"duration_s":30})",Cmd::On));
 assert(serial.actualOn && serial.desired.setpoint==65 && !serial.desiredOn);
 // A reboot cannot turn on a serial device before its first valid observation.
 PoolDeviceModule reloaded; reloaded.storage.records=variable.storage.records;
 reloaded.slots_[6].driverConfig=serial.driverConfig;
 reloaded.slots_[6].feedback.observedValid=false;
 reloaded.restoreOverrides_(); reloaded.tickDevices_(nowMs,false);
 assert(reloaded.slots_[6].overrideTimer.active() && !reloaded.slots_[6].actualOn);
 reloaded.slots_[6].feedback.observedValid=true;
 reloaded.tickDevices_(nowMs,false); assert(reloaded.slots_[6].actualOn);
 serial.revision=1; serial.feedback.phase=PoolCommandPhase::Applied; serial.feedback.appliedRevision=1;
 serial.feedback.hasObservation=true; serial.feedback.observedAtMs=1; serial.feedback.observed.running=true;
 serial.effective.running=true;
 variable.adoptSerialFeedback_(6,nowMs);
 assert(!serial.desired.running && !serial.desiredOn); // Never adopt forced ON into guided state.
 nowMs+=31000; utc+=31; variable.tickDevices_(nowMs,false);
 assert(!serial.actualOn && !serial.overrideTimer.active() && serial.desired.setpoint==65);
 serial.feedback.communicationLost=true;
 assert(!vcall(R"({"slot":6,"duration_s":30})",Cmd::On));
 serial.feedback.communicationLost=false;
 assert(vcall(R"({"slot":6,"duration_s":30})",Cmd::On));
 serial.feedback.communicationLost=true;
 variable.tickDevices_(nowMs,false);
 assert(!serial.actualOn && !serial.overrideTimer.active());
 serial.feedback.communicationLost=false;
 variable.slots_[7].driverConfig.capabilities.kind=PoolControlKind::Rs485;
 variable.slots_[7].driverConfig.serial.address=8;
 assert(!variable.overrideSupported_(6) && !variable.overrideSupported_(7));
 nowMs=6000; utc=1006;
 // Upgrade migration is durable and idempotent; a tombstone prevents resurrection.
 ConfigStore legacyStore;
 TimedActuatorOverride legacy;
 legacy.configure(&legacyStore,[](void* p,const uint8_t* b,size_t n){return static_cast<ConfigStore*>(p)->writeRuntimeBlob("ovr_robot",b,n);});
 assert(legacy.start(11,12U<<16|11U,true,1800,1000,0));
 PoolDeviceModule migrated; migrated.storage.records=legacyStore.records; migrated.restoreOverrides_();
 assert(migrated.slots_[11].overrideTimer.active());
 assert(migrated.storage.records.count("pdm_ovr_11"));
 migrated.svcReleaseOverrideImpl_(11,ActuatorOverrideReason::Released);
 PoolDeviceModule upgradedAgain;upgradedAgain.storage.records=migrated.storage.records;upgradedAgain.restoreOverrides_();
 assert(!upgradedAgain.slots_[11].overrideTimer.active());
 // Manual OFF atomically cancels a forced OFF with an ON baseline: no ON pulse.
 module.slots_[7].desired.running=true;
 module.slots_[7].desiredOn=true;
 assert(call(R"({"slot":7,"duration_s":900})",Cmd::Off));
 const auto ticks=module.ticks;
 assert(module.svcSetManualRunningImpl_(7,0)==POOLDEV_SVC_OK);
 assert(module.ticks==ticks+1&&!module.slots_[7].actualOn&&!module.slots_[7].overrideTimer.active());
 // Invalid manual targets leave the active lease intact.
 assert(call(R"({"slot":7,"duration_s":900})",Cmd::On));
 const PoolDeviceTarget invalid{false,101};
 assert(module.setTarget_(7,&invalid,true)==POOLDEV_SVC_ERR_INVALID_ARG);
 assert(module.slots_[7].overrideTimer.active());
 // Legacy role adapters use current numeric assignments and preserve attribution.
 PoolDeviceModule adapted; adapted.restoreOverrides_(); adapted.registerOverrideHa_();
 PoolLogicModule logic(adapted);
 auto oldCall=[&](const char* args,Cmd command){return logic.handleOverride_({nullptr,nullptr,args,73},reply,sizeof(reply),command);};
 assert(oldCall(R"({"role":"filtration","minutes":45})",Cmd::Duration));
 assert(oldCall(R"({"role":"filtration"})",Cmd::On));
 assert(adapted.slots_[3].overrideTimer.active()&&adapted.slots_[3].control.remainingSec==2700);
 assert(adapted.loggedActor==73);
 assert(oldCall(R"({"role":"robot"})",Cmd::Off));
 assert(adapted.slots_[6].overrideTimer.active());
 assert(!oldCall(R"({"role":"robot","slot":6})",Cmd::On));
 assert(!oldCall(R"({"role":"Robot traduit"})",Cmd::On));
 assert(!oldCall(R"({"slot":9})",Cmd::On));
 assert(oldCall(R"({"slot":9,"duration_s":300})",Cmd::On));
 // A migration save failure remains inhibited until its cancellation is durable.
 PoolDeviceModule migrationFailure;migrationFailure.storage.records=legacyStore.records;migrationFailure.storage.fail=true;
 migrationFailure.restoreOverrides_();assert(migrationFailure.slots_[11].overrideTimer.pendingSave());
 assert(!migrationFailure.slots_[11].overrideTimer.active());

 // Sixteen active overrides and escaped maximum-length labels fit shared buffers.
 PoolDeviceModule full;
 for (auto& slot : full.slots_) {
   memset(slot.def.label, '"', sizeof(slot.def.label)-1);
   slot.def.label[sizeof(slot.def.label)-1]='\0';
 }
 full.restoreOverrides_(); full.registerOverrideHa_();
 assert(!deserializeJson(doc,full.overrideOptions_) && doc.size()==16);
 for (unsigned slot=0;slot<16;++slot) {
   char args[80];snprintf(args,sizeof(args),"{\"slot\":%u,\"duration_s\":86400}",slot);
   assert(full.svcOverrideCommandImpl_({nullptr,nullptr,args,42},reply,sizeof(reply),Cmd::On));
 }
 assert(full.buildOverrideSnapshot_(true,snapshot,sizeof(snapshot),timestamp));
 assert(!deserializeJson(doc,snapshot));
 assert(doc["actuators"].size()==16 && doc["active_count"]==16);
 assert(doc["actuators"]["pd15"]["actual_on"]==true);

 // The highest dependency bit gates and cancels an override just like bit zero.
 PoolDeviceModule upper;upper.restoreOverrides_();
 upper.slots_[0].overridePolicy.requiredOnMask=uint16_t(1)<<15;
 const CommandRequest onFirst{nullptr,nullptr,R"({"slot":0,"duration_s":300})",42};
 assert(!upper.svcOverrideCommandImpl_(onFirst,reply,sizeof(reply),Cmd::On));
 upper.slots_[15].desiredOn=true;upper.tickDevices_(0,false);
 assert(upper.svcOverrideCommandImpl_(onFirst,reply,sizeof(reply),Cmd::On));
 assert(upper.slots_[0].actualOn);
 upper.slots_[15].desiredOn=false;upper.tickDevices_(0,false);upper.tickDevices_(0,false);
 assert(!upper.slots_[0].actualOn && !upper.slots_[0].overrideTimer.active());
 // A controller temperature update preserves the mode selected by another caller.
 PoolDeviceModule heating;
 heating.slots_[0].desired.mode=2;
 assert(heating.svcSetRunningAtSetpointImpl_(0,1,25)==POOLDEV_SVC_OK);
 assert(heating.slots_[0].desired.running && heating.slots_[0].desired.setpoint==25 && heating.slots_[0].desired.mode==2);
 assert(heating.svcSetRunningAtSetpointImpl_(0,1,101)==POOLDEV_SVC_ERR_INVALID_ARG);
 assert(heating.slots_[0].desired.setpoint==25 && heating.slots_[0].desired.mode==2);
 // The configuration owns only the assigned thermal device's temperature.
 struct TemperatureConfig { float value=29; unsigned writes=0; bool fail=false; } temperature;
 PoolConfigurationService authority{};
 authority.ctx=&temperature;
 authority.getDeviceSetpoint=[](void* ctx,uint8_t slot,float* out) {
   if(slot!=7)return false;
   *out=static_cast<TemperatureConfig*>(ctx)->value;return true;
 };
 authority.setDeviceSetpoint=[](void* ctx,uint8_t slot,float value) {
   auto& config=*static_cast<TemperatureConfig*>(ctx);
   if(slot!=7||config.fail)return false;
   config.value=value;++config.writes;return true;
 };
 PoolDeviceModule pac;
 pac.poolConfigurationSvc_=&authority;
 auto& thermal=pac.slots_[7];
 thermal.driverConfig.capabilities.unit=PoolSetpointUnit::Celsius;
 thermal.desired={false,25,2};
 pac.syncConfigurationSetpoint_(7); // boot before the first write
 assert(thermal.desired.setpoint==29&&!thermal.desired.running&&thermal.desired.mode==2);
 assert(temperature.writes==0);
 temperature.value=30; // ConfigStore changed with automatic heating disabled
 pac.syncConfigurationSetpoint_(7);
 assert(thermal.desired.setpoint==30&&!thermal.desired.running);
 PoolDeviceTarget requested{false,31,2};
 assert(pac.svcSetTargetImpl_(7,&requested)==POOLDEV_SVC_OK);
 assert(temperature.value==31&&temperature.writes==1);
 assert(pac.svcSetTargetImpl_(7,&requested)==POOLDEV_SVC_OK);
 assert(temperature.writes==1);
 temperature.fail=true;requested.setpoint=32;
 assert(pac.svcSetTargetImpl_(7,&requested)==POOLDEV_SVC_ERR_IO);
 assert(thermal.desired.setpoint==31&&temperature.value==31);
 requested.setpoint=101;
 assert(pac.svcSetTargetImpl_(7,&requested)==POOLDEV_SVC_ERR_INVALID_ARG);
 assert(temperature.writes==1);
 // A later ON/OFF command uses a freshly changed configuration, not a stale target.
 temperature.value=28;
 assert(pac.svcSetRunningImpl_(7,0)==POOLDEV_SVC_OK);
 assert(thermal.desired.setpoint==28&&!thermal.desired.running&&thermal.desired.mode==2);
 pac.slots_[0].desired.setpoint=77;
 pac.syncConfigurationSetpoint_(0);
 assert(pac.slots_[0].desired.setpoint==77);

}
