#include <ArduinoJson.h>
#include <cassert>
#include <cstring>
#include <cstdio>
#include <string>
#include <map>
#include <vector>
#include "Core/Control/TimedActuatorOverride.h"
#include "Core/Control/ActuatorOverrideDuration.h"
#include "Core/Services/IHA.h"
#include "Core/Services/IPoolConfiguration.h"
#include "Core/Services/IAlarm.h"
#include "Core/RuntimeSnapshotProvider.h"
#include "Core/SpiRamObject.h"
#include <array>
#include "Core/Services/IConfig.h"
#include "Core/Services/PoolRefusalJson.h"
#include "Core/Services/PoolDeviceSafety.h"
#include <cmath>
#include "Core/ConfigTypes.h"
#include "Core/DataKeys.h"
using SpiRamJsonDocument = DynamicJsonDocument;
constexpr uint8_t POOL_DEVICE_MAX=16;
constexpr uint8_t POOL_DEVICE_BLOCK_NONE=0;
enum class PoolInterlockState { Ready, StartRejected };
enum class PoolDeviceSvcStatus { OK, InvalidArg, UnknownSlot, NotReady, IoError, Disabled, MaxUptime, Interlock };
constexpr auto POOLDEV_SVC_OK=PoolDeviceSvcStatus::OK;
constexpr auto POOLDEV_SVC_ERR_INVALID_ARG=PoolDeviceSvcStatus::InvalidArg;
constexpr auto POOLDEV_SVC_ERR_UNKNOWN_SLOT=PoolDeviceSvcStatus::UnknownSlot;
constexpr auto POOLDEV_SVC_ERR_NOT_READY=PoolDeviceSvcStatus::NotReady;
constexpr auto POOLDEV_SVC_ERR_IO=PoolDeviceSvcStatus::IoError;
constexpr auto POOLDEV_SVC_ERR_DISABLED=PoolDeviceSvcStatus::Disabled;
constexpr auto POOLDEV_SVC_ERR_MAX_UPTIME=PoolDeviceSvcStatus::MaxUptime;
constexpr auto POOLDEV_SVC_ERR_INTERLOCK=PoolDeviceSvcStatus::Interlock;
template<class T> bool validatePoolTarget(const T&,const PoolDeviceTarget& target){return target.setpoint>=0&&target.setpoint<=100;}
enum class ErrorCode { MissingArgs, BadSlot, BadCmdJson, Failed, Disabled, NotReady, InterlockBlocked };
const char* errorCodeStr(ErrorCode code) { return code==ErrorCode::InterlockBlocked?"InterlockBlocked":code==ErrorCode::NotReady?"NotReady":"Other"; }
bool errorCodeRetryable(ErrorCode code) { return code==ErrorCode::NotReady; }
bool writeErrorJson(char* out, size_t len, ErrorCode, const char*) { snprintf(out,len,"{\"ok\":false}"); return true; }
bool writeErrorJsonWithSlot(char* out, size_t len, ErrorCode code, const char* where, uint8_t) { return writeErrorJson(out,len,code,where); }
struct CommandRequest { const char* cmd=nullptr; const char* json=nullptr; const char* args=nullptr; int actor=42; };
enum class ActivityCode { PoolLogicOverrideOnRequested, PoolLogicOverrideOffRequested };
enum class ActivityRole { None };
enum class ActivitySource { Manual };
enum class ActivitySeverity { Info };
enum class ActivityState { RequestedOn, RequestedOff };
enum class ActivityReason { Manual };
constexpr size_t ACTIVITY_TITLE_MAX=100, ACTIVITY_DETAIL_MAX=256;
namespace NvsKeys { namespace PoolDevice { constexpr auto OverrideDuration="pdm_ovr_min"; } }
struct Store {
 std::vector<DataKey> notifications;
 void notifyChanged(DataKey key) { notifications.push_back(key); }
};
struct ConfigStore {
 bool fail=false; unsigned writes=0;
 std::map<std::string,std::vector<uint8_t>> records;
 template<typename T, size_t H> bool set(ConfigVariable<T,H>& var, const T& value) {
   if (*var.value == value) return true;
   if (fail) return false;
   ++writes; *var.value = value; return true;
 }
 bool writeRuntimeBlob(const char* key,const uint8_t* bytes,size_t len) {
   ++writes; if(fail)return false; records[key]={bytes,bytes+len}; return true;
 }
 bool readRuntimeBlob(const char* key,uint8_t* out,size_t cap,size_t* len) {
   auto it=records.find(key); if(it==records.end())return false;
   *len=it->second.size(); memcpy(out,it->second.data(),std::min(cap,*len)); return true;
 }
};
uint64_t nowMs=100, utc=1000;
uint32_t millis(){return uint32_t(nowMs);}
uint64_t esp_timer_get_time(){return nowMs*1000;}
enum class TimeQuality { RtcTrusted, NtpSynced, Unknown };
struct TimeState { bool valid=true; TimeQuality quality=TimeQuality::RtcTrusted; uint64_t currentTimeUtc=utc; };
struct TimeService {
 void* ctx=nullptr;
 bool (*currentState)(void*,TimeState*)=[](void*,TimeState* s){s->currentTimeUtc=utc;return true;};
};
struct IoService {
 void* ctx=nullptr;
 IoStatus (*meta)(void*,IoId,IoEndpointMeta*)=[](void*,IoId id,IoEndpointMeta* m){m->bindingPort=id+1;return IO_OK;};
 IoStatus (*readAnalog)(void*,IoId,float*,uint32_t*,IoSeq*)=nullptr;
 IoStatus (*readAnalogRaw)(void*,IoId,float*,uint32_t*,IoSeq*)=nullptr;
 IoStatus (*readDigital)(void*,IoId,uint8_t*,uint32_t*,IoSeq*)=nullptr;
 void (*setOutputControlState)(void*,int,int,const ActuatorControlState*,bool)=nullptr;
};
#define LOGE(...) ((void)0)
#define LOGI(...) ((void)0)
#define LOGW(...) ((void)0)
class PoolDeviceModule {
public:
 struct PoolDeviceSlot {
  bool used=true;
  std::string idStorage;
  const char* id=nullptr;
  struct { bool enabled=true; char label[24]="Equipment"; } def;
  PoolDriverConfig driverConfig{};
  struct { struct Mqtt { void requestStop() {} }; Mqtt* mqtt() { return nullptr; } } driver;
  bool mqttRegistered=false, driverReady=true, desiredOn=false, actualOn=false, dependencies=true, maxUptime=false;
  PoolDeviceFeedback feedback{};
  PoolDeviceTarget desired, effective;
  float requestedRpm=0;
  uint32_t actualOnSinceMs=0;
  bool retryExpiredCommand=false;
  bool bootResumePending=false;
  uint32_t revision=0, rs485LastObservationMs=0, aquaStableSinceMs=0;
  bool rs485BootCommandConfirmed=true, aquaStableValid=false;
  float aquaStableRpm=0;
  uint8_t blockReason=0;
  PoolInterlockState interlockState=PoolInterlockState::Ready;
  ActuatorControlState control{};
  ActuatorOverridePolicy overridePolicy{};
  TimedActuatorOverride overrideTimer;
  PoolDeviceModule* owner=nullptr;
  char overrideKey[16]{}, overrideOption[48]{};
  bool overrideBaseline=false, overrideRestored=false;
  uint64_t overrideRetryMs=0, overridePublishMs=0;
 } slots_[POOL_DEVICE_MAX];
 const PoolConfigurationService* poolConfigurationSvc_=nullptr;
 const AlarmService* alarmSvc_=nullptr;
 const IRuntimeSnapshotProvider* controllerStates_=nullptr;
 const ConfigStoreService* cfgSvc_=nullptr;
 bool configurationSetpoint_(uint8_t,float&) const;
 void adoptSerialFeedback_(uint8_t,uint32_t);
 void syncConfigurationSetpoint_(uint8_t);
 ConfigStore storage; ConfigStore* cfgStore_=&storage;
 ConfigVariable<float,0> cfgRequestedRpmVar_[POOL_DEVICE_MAX]{};
 TimeService time; TimeService* timeSvc_=&time;
 IoService io; IoService* ioSvc_=&io;
 Store store; Store* dataStore_=&store;
 const HAService* haSvc_=nullptr;
 bool runtimeReady_=true, writesEnabled_=true;
 int loggedActor=0, logCount=0, ticks=0;
 ActuatorOverrideDuration overrideDuration_;
 uint8_t overrideSelection_=0xFF;
 char overrideOptions_[1024]{};
 PoolDeviceModule() {
  for(unsigned i=0;i<POOL_DEVICE_MAX;++i) {
   slots_[i].idStorage="pd"+std::to_string(i);slots_[i].id=slots_[i].idStorage.c_str();
   slots_[i].driverConfig.outputs[0]=IoId(i);
   slots_[i].feedback.quality=PoolFeedbackQuality::Confirmed;
   slots_[i].feedback.observedValid=true;
   cfgRequestedRpmVar_[i].value=&slots_[i].requestedRpm;
  }
 }
 bool lockState_() const {return true;}
 void unlockState_() const {}
 bool dependenciesSatisfied_(uint8_t slot, bool = false, PoolRefusalDetail* why = nullptr) const {
   if (!slots_[slot].dependencies) setDependencyRefusal_(why, PoolRefusal::DependencyOff, 0);
   return slots_[slot].dependencies;
 }
 void setDependencyRefusal_(PoolRefusalDetail* why, PoolRefusal reason, uint8_t parent) const {
   if (!why) return;
   why->reason=reason; why->parent=parent; snprintf(why->device,sizeof(why->device),"%s",slots_[parent].def.label);
 }
 void followRefusalCause_(PoolRefusalDetail&) const;
 PoolRefusalDetail explainStopped_(uint8_t) const;
 static bool maxUptimeReached_(const PoolDeviceSlot& s){return s.maxUptime;}
 bool persistRunning_(uint8_t, bool) const { return !storage.fail; }
 void tickDevices_(uint32_t, bool) {
   ++ticks;
   for (uint8_t i = 0; i < POOL_DEVICE_MAX; ++i) {
     if (!slots_[i].used) continue;
     bool refreshCountdown = false;
     slots_[i].actualOn = resolveOverride_(i, slots_[i].dependencies && !slots_[i].maxUptime &&
                                          !poolFeedbackInhibitsRun(slots_[i].driverConfig.capabilities.kind, slots_[i].feedback),
                                          nowMs, refreshCountdown);
   }
 }
 void emitActivity_(ActivityCode, ActivitySource, ActivitySeverity, ActivityRole, ActivityState,
                    ActivityReason, uint8_t, const char*, const char*, const char*, int actor) { loggedActor=actor; ++logCount; }
 PoolDeviceSvcStatus svcSetRunningImpl_(uint8_t,uint8_t);
 PoolDeviceSvcStatus svcSetManualRunningImpl_(uint8_t,uint8_t);
 PoolDeviceSvcStatus setRunning_(uint8_t,uint8_t,bool,const float* = nullptr,PoolRefusalDetail* = nullptr);
 PoolDeviceSvcStatus svcSetRunningAtSetpointImpl_(uint8_t,uint8_t,float);
 PoolDeviceSvcStatus svcSetTargetImpl_(uint8_t,const PoolDeviceTarget*);
 PoolDeviceSvcStatus setTarget_(uint8_t,const PoolDeviceTarget*,bool,PoolRefusalDetail* = nullptr);
 bool overrideSupported_(uint8_t) const;
 uint32_t overrideBinding_(uint8_t) const;
 bool overrideDependenciesSatisfied_(uint8_t,PoolRefusalDetail* = nullptr) const;
 bool overrideReady_(uint8_t,PoolRefusalDetail&) const;
 bool overrideAllowed_(uint8_t,bool,PoolRefusalDetail&) const;
 PoolDeviceSvcStatus svcOverrideRefusalImpl_(uint8_t,uint8_t,PoolRefusalDetail*) const;
 void explainManualRefusal_(uint8_t,bool,PoolRefusalDetail&) const;
 void explainAutomaticControl_(uint8_t,bool,const PoolOperatingConfiguration&,PoolRefusalDetail&) const;
 void explainPolicyRefusal_(uint8_t,bool,PoolRefusalDetail&) const;
 bool explainRoleRefusal_(uint8_t,const PoolDeviceAssignments&,PoolRefusalDetail&) const;
 bool readPoolConfig_(const char*,const char*,double&) const;
 bool readControllerState_(const char*,JsonDocument&) const;
 void explainDosing_(const char*,PoolRefusalDetail&) const;
 void explainOxygen_(uint32_t,PoolRefusalDetail&) const;
 bool readPoolAnalog_(const char*,float&) const;
 static void writeRefusal_(char*,size_t,ErrorCode,const char*,const PoolRefusalDetail&,const uint8_t* = nullptr);
 uint64_t overrideUtc_() const;
 static bool saveOverride_(void*,const uint8_t*,size_t);
 static bool saveOverrideDuration_(void*,const uint8_t*,size_t);
 void restoreOverrides_();
 void registerOverrideHa_();
 PoolDeviceSvcStatus svcSetOverridePoliciesImpl_(const ActuatorOverridePolicy*,uint8_t);
 PoolDeviceSvcStatus svcReleaseOverrideImpl_(uint8_t,ActuatorOverrideReason);
 uint16_t svcOverrideDurationImpl_() const;
 bool resolveOverride_(uint8_t,bool,uint64_t,bool&);
 static bool cmdOverride_(void*,const CommandRequest&,char*,size_t);
 static bool cmdOverrideOn_(void*,const CommandRequest&,char*,size_t);
 static bool cmdOverrideOff_(void*,const CommandRequest&,char*,size_t);
 static bool cmdOverrideRelease_(void*,const CommandRequest&,char*,size_t);
 static bool cmdOverrideDuration_(void*,const CommandRequest&,char*,size_t);
 static bool cmdOverrideSelect_(void*,const CommandRequest&,char*,size_t);
 bool svcOverrideCommandImpl_(const CommandRequest&,char*,size_t,ActuatorOverrideCommand);
 bool buildOverrideSnapshot_(bool,char*,size_t,uint32_t&) const;
};
