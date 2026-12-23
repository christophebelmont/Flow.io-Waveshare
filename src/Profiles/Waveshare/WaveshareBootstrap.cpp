#include "Profiles/Waveshare/WaveshareProfile.h"
#include "Profiles/Waveshare/WaveshareIoAssembly.h"
#include "Profiles/Waveshare/WaveshareIoLayout.h"
#include "Core/ReleaseStorage.h"
#include "../../../shared/core/ModuleGraphValidation.h"

#include <Arduino.h>
#include <WiFi.h>
#include <ETH.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_system.h>
#include <nvs.h>
#include <string.h>

#include "App/AppContext.h"
#include "Board/BoardSpec.h"
#include "Board/BoardSerialMap.h"
#include "Core/DataStore/DataStore.h"
#include "Core/Log.h"
#include "Core/LogModuleIds.h"
#include "Core/NvsKeys.h"
#include "Core/SnprintfCheck.h"
#include "Core/SystemLimits.h"
#include "Core/SystemStats.h"
#include "Core/TlsMemoryPolicy.h"
#include "Core/ConfigDefaults.h"
#include "Domain/Pool/PoolBehaviors.h"
#include "Domain/Pool/PoolIds.h"
#include "Domain/Pool/PoolDeviceSlots.h"

#undef snprintf
#define snprintf(OUT, LEN, FMT, ...) \
    FLOW_SNPRINTF_CHECKED_MODULE((LogModuleId)LogModuleIdValue::Core, OUT, LEN, FMT, ##__VA_ARGS__)

namespace {

using Profiles::Waveshare::ModuleInstances;

constexpr size_t kFlowIos3PsramMallocAlwaysInternalBytes = 128U;

const PoolDevicePreset* findPoolPresetById(const DomainSpec& domain, PoolDeviceId id)
{
    for (uint8_t i = 0; i < domain.poolDeviceCount; ++i) {
        const PoolDevicePreset& preset = domain.poolDevices[i];
        if (preset.id == id) return &preset;
    }
    return nullptr;
}

IoSlotId findIoSlotForDomainSlot(const DomainSpec& domain, DomainSlotId id)
{
    for (uint8_t i = 0; i < domain.domainIoSlotBindingCount; ++i) {
        const DomainIoSlotBinding& binding = domain.domainIoSlotBindings[i];
        if (binding.domainSlot == id) return binding.ioSlot;
    }
    return IO_SLOT_INVALID;
}

void requireSetup(bool ok, const char* step)
{
    if (ok) return;
    Log::error((LogModuleId)LogModuleIdValue::Core, "setup failure: %s", step ? step : "unknown");
    if (!Log::hub()) {
        Board::SerialMap::logSerial().printf("Setup failure: %s\r\n", step ? step : "unknown");
    }
    while (true) delay(1000);
}

bool mqttEnabledInPreferences(Preferences& prefs)
{
    return prefs.getBool(NvsKeys::Mqtt::Enabled, false);
}

bool buildNetworkSnapshot(MQTTModule* mqtt, char* out, size_t len)
{
    if (!mqtt || !out || len == 0) return false;
    DataStore* ds = mqtt->dataStorePtr();
    if (!ds) return false;

    IpV4 ip4 = networkIp(*ds);
    char ip[16];
    snprintf(ip, sizeof(ip), "%u.%u.%u.%u", ip4.b[0], ip4.b[1], ip4.b[2], ip4.b[3]);
    const bool netReady = networkReady(*ds);
    const bool mqttOk = mqttReady(*ds);
    const int rssi = WiFi.isConnected() ? WiFi.RSSI() : -127;
    // Report the MAC belonging to the currently published network IP.
    // The device's MQTT identifier remains independent of this address.
    uint8_t mac[6] = {0};
    char macText[18] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(macText,
             sizeof(macText),
             "%02X:%02X:%02X:%02X:%02X:%02X",
             (unsigned)mac[0],
             (unsigned)mac[1],
             (unsigned)mac[2],
             (unsigned)mac[3],
             (unsigned)mac[4],
             (unsigned)mac[5]);
    const IPAddress ethIp = ETH.localIP();
    if (ETH.linkUp() &&
        ethIp[0] == ip4.b[0] && ethIp[1] == ip4.b[1] &&
        ethIp[2] == ip4.b[2] && ethIp[3] == ip4.b[3]) {
        const String ethMac = ETH.macAddress();
        if (ethMac.length() == 17U) {
            snprintf(macText, sizeof(macText), "%s", ethMac.c_str());
        }
    }

    const int wrote = snprintf(out, len,
                               "{\"ready\":%s,\"ip\":\"%s\",\"mac\":\"%s\",\"rssi\":%d,\"mqtt\":%s,\"ts\":%lu}",
                               netReady ? "true" : "false",
                               ip,
                               macText,
                               rssi,
                               mqttOk ? "true" : "false",
                               (unsigned long)millis());
    return (wrote > 0) && ((size_t)wrote < len);
}

bool buildSystemSnapshot(MQTTModule* mqtt, char* out, size_t len)
{
    if (!mqtt || !out || len == 0) return false;

    SystemStatsSnapshot snap{};
    SystemStats::collect(snap);
    DataStore* ds = mqtt->dataStorePtr();
    const uint32_t rxDrop = ds ? mqttRxDrop(*ds) : 0U;
    const uint32_t parseFail = ds ? mqttParseFail(*ds) : 0U;
    const uint32_t handlerFail = ds ? mqttHandlerFail(*ds) : 0U;
    const uint32_t oversizeDrop = ds ? mqttOversizeDrop(*ds) : 0U;

    const int wrote = snprintf(
        out, len,
        "{\"upt_ms\":%llu,\"heap\":{\"free\":%lu,\"min_free\":%lu,\"largest\":%lu,\"frag\":%u,"
        "\"internal_free\":%lu,\"internal_min_free\":%lu,\"internal_largest\":%lu,\"internal_frag\":%u},"
        "\"mqtt_rx\":{\"rx_drop\":%lu,\"oversize_drop\":%lu,\"parse_fail\":%lu,\"handler_fail\":%lu},\"ts\":%lu}",
        (unsigned long long)snap.uptimeMs64,
        (unsigned long)snap.heap.freeBytes,
        (unsigned long)snap.heap.minFreeBytes,
        (unsigned long)snap.heap.largestFreeBlock,
        (unsigned int)snap.heap.fragPercent,
        (unsigned long)snap.heap.internalFreeBytes,
        (unsigned long)snap.heap.internalMinFreeBytes,
        (unsigned long)snap.heap.internalLargestFreeBlock,
        (unsigned int)snap.heap.internalFragPercent,
        (unsigned long)rxDrop,
        (unsigned long)oversizeDrop,
        (unsigned long)parseFail,
        (unsigned long)handlerFail,
        (unsigned long)millis());
    return (wrote > 0) && ((size_t)wrote < len);
}

// Both runtime registration and compile-time validation consume the same list.
template<typename T>
constexpr ModuleGraph::Node contractNode(bool present, bool haEnabled, ModuleGraph::Edge* edges)
{
    const auto count = T::contractDependencyCount(haEnabled);
    for (uint8_t i = 0; i < count; ++i)
        edges[i] = {static_cast<uint8_t>(T::contractDependency(i, haEnabled)), false};
    return {static_cast<uint8_t>(T::contractId()), present, edges, count};
}

constexpr ModuleGraph::Result validateProfile(bool haEnabled)
{
    constexpr size_t count = 0
#define FLOW_MODULE(member, present) + 1
#include "WaveshareModuleList.inc"
#undef FLOW_MODULE
    ;
    static_assert(count <= Limits::Core::Capacity::MaxModules,
                  "Waveshare module list exceeds ModuleManager capacity");
    ModuleGraph::Edge edges[count][static_cast<size_t>(ModuleId::Count)] = {};
    size_t index = 0;
    ModuleGraph::Node nodes[] = {
#define FLOW_MODULE(member, present) contractNode<decltype(ModuleInstances::member)>(present, haEnabled, edges[index++]),
#include "WaveshareModuleList.inc"
#undef FLOW_MODULE
    };
#if defined(FLOW_TEST_MODULE_GRAPH_MISSING_HA) && FLOW_TEST_MODULE_GRAPH_MISSING_HA
    // Test-only: reproduce the historical Modbus/HA registration mismatch.
    for (auto& node : nodes)
        if (node.id == static_cast<uint8_t>(ModuleId::Ha)) node.present = false;
#endif
    return ModuleGraph::validate(nodes, static_cast<uint8_t>(ModuleId::Count));
}

// Template arguments expose the numeric module and dependency IDs in compiler diagnostics.
template<bool HaEnabled, ModuleGraph::Error Error, uint8_t Module, uint8_t Dependency>
struct ProfileGraphCheck {
    static_assert(Error == ModuleGraph::Error::None,
                  "Waveshare module graph invalid: see ProfileGraphCheck<HA, error, module, dependency>");
    static constexpr bool valid = true;
};

template<bool HaEnabled>
constexpr bool checkProfile()
{
    constexpr auto result = validateProfile(HaEnabled);
    return ProfileGraphCheck<HaEnabled, result.error, result.module, result.dependency>::valid;
}

static_assert(checkProfile<false>(), "Waveshare module graph invalid with HA disabled");
static_assert(checkProfile<true>(), "Waveshare module graph invalid with HA enabled");

void registerModules(AppContext& ctx, ModuleInstances& modules)
{
    const bool haEnabled = mqttEnabledInPreferences(ctx.preferences);
    modules.modbusTcpServerModule.setHaDependencyEnabled(haEnabled);
    if (!haEnabled) modules.haModule.registerConfig(ctx.registry);
    modules.systemMonitorModule.setModuleManager(&ctx.moduleManager);
#define FLOW_MODULE(member, present) \
    if (present) { ctx.moduleManager.add(&modules.member); } \
    else if (modules.member.moduleId() == ModuleId::Ha) { \
        requireSetup(ctx.moduleManager.declareDisabledTasks(modules.member), "declare disabled HA task"); \
    }
#include "WaveshareModuleList.inc"
#undef FLOW_MODULE
}

int32_t dependsOnMaskForPreset(const DomainSpec& domain, const PoolDevicePreset& preset)
{
    if (preset.dependsOnDevice == POOL_DEVICE_INVALID) return 0;
    const PoolDevicePreset* dependency = findPoolPresetById(domain, preset.dependsOnDevice);
    if (!dependency) return 0;
    return int32_t(1) << dependency->id;
}

void configurePoolDevices(AppContext& ctx, ModuleInstances& modules)
{
    static constexpr uint8_t kConfiguredPoolDevices =
        (Limits::Io::MaxPoolDevices < Limits::Io::MaxDigitalOutputs)
            ? Limits::Io::MaxPoolDevices
            : Limits::Io::MaxDigitalOutputs;
    for (uint8_t i = 0; i < kConfiguredPoolDevices; ++i) {
        PoolDeviceDefinition def{};
        snprintf(def.label, sizeof(def.label), i < 16U ? "PD%02u" : "D%02u", (unsigned)i);
        def.slot = i;
        def.control.outputs[0] = ioIdFromSlot(digitalOutputSlot(i));
        def.type = POOL_DEVICE_RELAY_STD;
        // Only the eight primary outputs are enabled by default.
        def.enabled = i < 8U;

        if (const PoolDevicePreset* preset = findPoolPresetById(*ctx.domain, i)) {
            const IoSlotId ioSlot = findIoSlotForDomainSlot(*ctx.domain, preset->commandSlot);
            requireSetup(ioSlot != IO_SLOT_INVALID, "missing pool device IO slot binding");
            def.control.outputs[0] = ioIdFromSlot(ioSlot);

            snprintf(def.label, sizeof(def.label), "%s", preset->displayName);
            def.commandSlot = preset->commandSlot;
            def.type = preset->poolDeviceType;
            def.flowLPerHour = preset->flowLPerHour;
            def.tankCapacityMl = preset->tankCapacityMl;
            def.tankInitialMl = preset->tankInitialMl;
            def.dependsOnMask = dependsOnMaskForPreset(*ctx.domain, *preset);
            def.maxUptimeDaySec = preset->maxUptimeDaySec;
        }

        // Preserve existing dependencies on upgrade; ConfigStore loads the wider
        // mask afterwards, including an explicitly saved zero.
        const char* legacyKey = PoolDeviceSlots::kSlots[i].dependsKey;
        if (i < 16U && ctx.preferences.isKey(legacyKey))
            def.dependsOnMask = ctx.preferences.getUShort(legacyKey, def.dependsOnMask);
        requireSetup(modules.poolDeviceModule.defineDevice(def), "define pool device");
    }
}

void postInit(AppContext& ctx, ModuleInstances& modules)
{
    const DataStoreService* dsSvc = ctx.services.get<DataStoreService>(ServiceId::DataStore);
    modules.ioDataStore = dsSvc ? dsSvc->store : nullptr;

    if (!mqttEnabledInPreferences(ctx.preferences)) {
        modules.haService = nullptr;
        return;
    }

    // Publish against the live MQTT prefix/device ID, not an absolute topic
    // captured at boot. Retain network state for immediate HA restoration.
    requireSetup(modules.mqttModule.addRuntimePublisher("rt/network/state", 60000, 0, true,
                                                       buildNetworkSnapshot, false, true),
                 "register network runtime publisher");
    requireSetup(modules.mqttModule.addRuntimePublisher("rt/system/state", 60000, 0, false,
                                                       buildSystemSnapshot, false, true),
                 "register system runtime publisher");
    registerIoHomeAssistant(ctx, modules);
}

}  // namespace

namespace Profiles {
namespace Waveshare {

void setupProfile(AppContext& ctx)
{
    ModuleInstances& modules = moduleInstances();

    Serial.begin(Board::SerialMap::uart0Baud());
    delay(50);

    if (psramFound()) {
        heap_caps_malloc_extmem_enable(kFlowIos3PsramMallocAlwaysInternalBytes);
        const bool tlsMemoryPolicyInstalled = TlsMemoryPolicy::installPsramPreferred();
        Board::SerialMap::logSerial().printf(
            "[waveshare] PSRAM malloc policy threshold=%u tls_psram_policy=%s internal_free=%lu psram_free=%lu\r\n",
            (unsigned)kFlowIos3PsramMallocAlwaysInternalBytes,
            tlsMemoryPolicyInstalled ? "ready" : "failed",
            (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
            (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
        requireSetup(tlsMemoryPolicyInstalled, "install TLS PSRAM memory policy");
    }

    ctx.preferences.begin(NvsKeys::StorageNamespace, false);
    ctx.registry.setPreferences(ctx.preferences);
    requireSetup(ReleaseStorage::beginReleaseFilesystem(), "mount release filesystem");
    requireSetup(ReleaseStorage::beginRuntimeFilesystem(), "mount runtime filesystem");
    registerModules(ctx, modules);
    modules.hmiModule.setRemoteUdpServer(&modules.hmiUdpServerModule);
    modules.poolDeviceModule.configureControllerStates(&modules.poolLogicModule);
    modules.poolDeviceModule.configureDomainStatus(*ctx.domain, &Profiles::Waveshare::IoLayout::bindingPortExists);
    configureIoModule(ctx, modules);
    configurePoolDevices(ctx, modules);
    modules.modbusTcpServerModule.setPoolDeviceModule(&modules.poolDeviceModule);
    modules.webInterfaceModule.setModbusTcpServerModule(&modules.modbusTcpServerModule);

    // Keep PoolLogic runtime snapshots first so HA-critical state (including
    // heat_assist reason) stays available even when runtime route capacity is reached.
    if (mqttEnabledInPreferences(ctx.preferences)) {
        requireSetup(modules.mqttModule.registerRuntimeProvider(&modules.poolLogicModule), "register runtime provider poollogic");
        requireSetup(modules.mqttModule.registerRuntimeProvider(&modules.dataStoreModule), "register runtime provider data");
        requireSetup(modules.mqttModule.registerRuntimeProvider(&modules.ioModule), "register runtime provider io");
        requireSetup(modules.mqttModule.registerRuntimeProvider(&modules.poolDeviceModule), "register runtime provider pooldev");
    }

    requireSetup(ctx.moduleManager.initAll(ctx.registry, ctx.services), "init modules");
    postInit(ctx, modules);
}

void loopProfile(AppContext& ctx)
{
    ModuleInstances& modules = moduleInstances();
    if (modules.haService) {
        releaseIoHomeAssistantDiscoveryHeapIfDone(modules);
        refreshIoHomeAssistantIfNeeded(modules);
    }
    constexpr auto waitTicks = pdMS_TO_TICKS(20);
    ctx.moduleManager.arduinoLoopHealth().endCycle(waitTicks);
    vTaskDelay(waitTicks);
}

}  // namespace Waveshare
}  // namespace Profiles
