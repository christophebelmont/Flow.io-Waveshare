#include <cassert>
#include <cstring>
#include "Domain/DomainStatusServiceProvider.h"
#include "Modules/IOModule/IOEndpoints/AnalogSensorEndpoint.h"

// The production public/raw read paths below use a controlled acquisition
// boundary; the endpoint and domain status evaluator are the real classes.
struct IOModule {
    static constexpr IoId IO_ID_AI_MAX = IO_ID_AI_BASE + 1;
    struct AnalogSlot {
        bool used = true;
        AnalogSensorEndpoint* endpoint = nullptr;
    };
    AnalogSensorEndpoint endpoint{"temperature"};
    AnalogSlot analogSlots_[1]{{true, &endpoint}};
    IoCycleInfo* lastCycle_ = nullptr;
    IoRuntimeStatus acquisition{IO_ID_AI_BASE, IO_RUNTIME_ACTIVE, IO_RUNTIME_REASON_NONE};
    IoPublicationStatus publication{};
    IoPublicationStatus publicationStatus_(IoId) const { return publication; }
    bool waterTempPublicationAllowed_(IoId) const { return publication.allowed(); }
    IoStatus ioAcquisitionRuntimeStatus_(IoId id, IoRuntimeStatus* out) const {
        if (!out) return IO_ERR_INVALID_ARG;
        if (id != IO_ID_AI_BASE) return IO_ERR_UNKNOWN_ID;
        *out = acquisition;
        return IO_OK;
    }
    IoStatus ioRuntimeStatus_(IoId, IoRuntimeStatus*) const;
    IoStatus ioReadAnalog_(IoId, float*, uint32_t*, IoSeq*) const;
    IoStatus ioReadAnalogRaw_(IoId, float*, uint32_t*, IoSeq*) const;
};

// PRODUCTION_FUNCTIONS

int main()
{
    IOModule io;
    io.endpoint.update(24.5f, true, 1000);
    IOServiceV2 service{};
    service.ctx = &io;
    service.meta = [](void*, IoId id, IoEndpointMeta* out) {
        *out = IoEndpointMeta{};
        out->id = id;
        out->kind = IO_KIND_ANALOG_IN;
        out->bindingPort = 120;
        return IO_OK;
    };
    service.runtimeStatus = [](void* ctx, IoId id, IoRuntimeStatus* out) {
        return static_cast<IOModule*>(ctx)->ioRuntimeStatus_(id, out);
    };
    service.readValue = [](void* ctx, IoId id, IoValue* out) {
        *out = IoValue{};
        const auto result = static_cast<IOModule*>(ctx)->ioReadAnalog_(id, &out->v.f, &out->tsMs, nullptr);
        out->valid = result == IO_OK;
        return result;
    };
    const DomainSlotPreset slots[] = {{1, IO_SLOT_ANALOG_INPUT, "temperature", "Temperature"}};
    const DomainIoSlotBinding bindings[] = {{1, analogInputSlot(0)}};
    const DomainSpec domain{"test", slots, 1, bindings, 1, nullptr, 0, nullptr, nullptr};
    DomainStatusServiceProvider provider;
    provider.configure(domain, [](uint16_t port) { return port == 120; });
    provider.bindServices(&service, nullptr);
    const auto& statusService = provider.service();

    const auto expect = [&](DomainSlotRuntimeState state, DomainSlotStatusReason reason) {
        DomainSlotStatus status{};
        assert(statusService.slotStatus(statusService.ctx, 1, &status));
        assert(status.state == state && status.reason == reason);
        const bool error = state == DomainSlotRuntimeState::Error;
        assert(bool(status.error) == error);
        assert(bool(status.hasValue) == (state == DomainSlotRuntimeState::Active));
        assert(statusService.hasDomainSlotError(statusService.ctx) == error);
        DomainSlotStatus first{};
        assert(statusService.firstError(statusService.ctx, &first) == error);
        DomainStatusSummary summary{};
        assert(statusService.summary(statusService.ctx, &summary));
        assert(summary.total == 1 && summary.error == unsigned(error));
        assert(summary.hidden == unsigned(state == DomainSlotRuntimeState::Hidden));
        assert(summary.active + summary.hidden + summary.error + summary.sleeping + summary.manuallyDisabled == 1);
    };

    expect(DomainSlotRuntimeState::Active, DomainSlotStatusReason::None);
    for (auto reason : {IoPublicationReason::WaitingForCirculation, IoPublicationReason::ProgramPaused}) {
        io.publication.reason = reason;
        expect(DomainSlotRuntimeState::Hidden, reason == IoPublicationReason::WaitingForCirculation
            ? DomainSlotStatusReason::WaitingForCirculation : DomainSlotStatusReason::ProgramPaused);
        float value = -1;
        uint32_t timestamp = 0;
        assert(io.ioReadAnalog_(IO_ID_AI_BASE, &value, &timestamp, nullptr) == IO_ERR_NOT_READY);
        assert(io.ioReadAnalogRaw_(IO_ID_AI_BASE, &value, &timestamp, nullptr) == IO_OK);
        assert(value == 24.5f && timestamp == 1000);
        // Reads keep running during publication suspension. A real disconnect
        // must still raise the shared error used by the HMI alarm indicator.
        io.endpoint.update(0, false, 2000);
        expect(DomainSlotRuntimeState::Error, DomainSlotStatusReason::ReadFailed);
        assert(io.ioReadAnalogRaw_(IO_ID_AI_BASE, &value, nullptr, nullptr) == IO_ERR_NOT_READY);
        io.endpoint.update(24.5f, true, 3000);
        expect(DomainSlotRuntimeState::Hidden, reason == IoPublicationReason::WaitingForCirculation
            ? DomainSlotStatusReason::WaitingForCirculation : DomainSlotStatusReason::ProgramPaused);
        io.publication.reason = IoPublicationReason::None;
        expect(DomainSlotRuntimeState::Active, DomainSlotStatusReason::None);
        io.endpoint.update(24.5f, true, 1000);
    }
    // Ending a pause never makes an invalid sample valid.
    io.endpoint.update(0, false, 4000);
    expect(DomainSlotRuntimeState::Error, DomainSlotStatusReason::ReadFailed);
    io.endpoint.update(26.0f, true, 5000);
    expect(DomainSlotRuntimeState::Active, DomainSlotStatusReason::None);
    io.publication.reason = IoPublicationReason::WaitingForCirculation;
    io.acquisition.state = IO_RUNTIME_ERROR;
    io.acquisition.reason = IO_RUNTIME_REASON_HARDWARE_NOT_DETECTED;
    expect(DomainSlotRuntimeState::Error, DomainSlotStatusReason::HardwareNotDetected);
    io.acquisition.state = IO_RUNTIME_MANUALLY_DISABLED;
    io.acquisition.reason = IO_RUNTIME_REASON_IO_MODULE_DISABLED;
    expect(DomainSlotRuntimeState::ManuallyDisabled, DomainSlotStatusReason::IoModuleDisabled);
    assert(io.ioRuntimeStatus_(IO_ID_AI_BASE, nullptr) == IO_ERR_INVALID_ARG);
    IoRuntimeStatus status{};
    assert(io.ioRuntimeStatus_(IO_ID_INVALID, &status) == IO_ERR_UNKNOWN_ID);
    assert(std::strcmp(ioRuntimeStateName(IO_RUNTIME_HIDDEN), "hidden") == 0);
}
