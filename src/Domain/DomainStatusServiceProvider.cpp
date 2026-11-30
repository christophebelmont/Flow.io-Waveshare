/**
 * @file DomainStatusServiceProvider.cpp
 * @brief Shared evaluator backing DomainStatusService.
 */

#include "Domain/DomainStatusServiceProvider.h"

#include "Modules/PoolDeviceModule/PoolDeviceModuleDataModel.h"

void DomainStatusServiceProvider::configure(const DomainSpec& domain,
                                            bool (*bindingPortExists)(uint16_t bindingPort))
{
    domain_ = &domain;
    bindingPortExistsFn_ = bindingPortExists;
}

void DomainStatusServiceProvider::bindServices(const IOServiceV2* ioSvc,
                                               const PoolDeviceService* poolSvc)
{
    ioSvc_ = ioSvc;
    poolSvc_ = poolSvc;
}

const DomainSlotPreset* DomainStatusServiceProvider::findDomainSlot_(DomainSlotId domainSlot) const
{
    if (!domain_) return nullptr;
    for (uint8_t i = 0U; i < domain_->domainSlotCount; ++i) {
        if (domain_->domainSlots[i].id == domainSlot) return &domain_->domainSlots[i];
    }
    return nullptr;
}

const DomainIoSlotBinding* DomainStatusServiceProvider::findBinding_(DomainSlotId domainSlot) const
{
    if (!domain_) return nullptr;
    for (uint8_t i = 0U; i < domain_->domainIoSlotBindingCount; ++i) {
        if (domain_->domainIoSlotBindings[i].domainSlot == domainSlot) {
            return &domain_->domainIoSlotBindings[i];
        }
    }
    return nullptr;
}

const PoolDevicePreset* DomainStatusServiceProvider::findPoolDevice_(DomainSlotId domainSlot) const
{
    if (!domain_) return nullptr;
    for (uint8_t i = 0U; i < domain_->poolDeviceCount; ++i) {
        if (domain_->poolDevices[i].commandSlot == domainSlot) return &domain_->poolDevices[i];
    }
    return nullptr;
}

bool DomainStatusServiceProvider::bindingPortExists_(uint16_t bindingPort) const
{
    return bindingPortExistsFn_ && bindingPortExistsFn_(bindingPort);
}

bool DomainStatusServiceProvider::slotStatus_(DomainSlotId domainSlot, DomainSlotStatus* outStatus) const
{
    if (!outStatus || !findDomainSlot_(domainSlot)) return false;

    *outStatus = DomainSlotStatus{};
    outStatus->domainSlot = domainSlot;

    const PoolDevicePreset* devicePreset = findPoolDevice_(domainSlot);
    if (devicePreset && poolSvc_ && poolSvc_->meta) {
        PoolDeviceSvcMeta meta{};
        if (poolSvc_->meta(poolSvc_->ctx, devicePreset->id, &meta) == POOLDEV_SVC_OK && meta.used) {
            outStatus->hasPoolDevice = 1; outStatus->poolMeta = meta; outStatus->ioId = meta.ioId;
            if (!meta.enabled) {
                outStatus->state = DomainSlotRuntimeState::ManuallyDisabled;
                outStatus->reason = DomainSlotStatusReason::SlotDisabled;
            } else if (!meta.driverReady || meta.blockReason != POOL_DEVICE_BLOCK_NONE) {
                outStatus->state = DomainSlotRuntimeState::Error; outStatus->error = 1;
                outStatus->reason = DomainSlotStatusReason::PoolDeviceBlocked;
            } else {
                PoolDeviceFeedback feedback{};
                if (poolSvc_->readState && poolSvc_->readState(poolSvc_->ctx, devicePreset->id, &feedback) == POOLDEV_SVC_OK &&
                    feedback.observedValid) {
                    outStatus->poolActualOn = feedback.observed.running;
                    outStatus->poolActualTsMs = feedback.observedAtMs;
                    outStatus->value.valid = 1; outStatus->value.type = IO_VAL_BOOL;
                    outStatus->value.v.b = feedback.observed.running; outStatus->value.tsMs = feedback.observedAtMs;
                    outStatus->hasValue = 1; outStatus->active = 1;
                    outStatus->state = DomainSlotRuntimeState::Active;
                } else {
                    outStatus->state = DomainSlotRuntimeState::Error; outStatus->error = 1;
                    outStatus->reason = DomainSlotStatusReason::NoValidValue;
                }
            }
            return true;
        }
    }

    const DomainIoSlotBinding* binding = findBinding_(domainSlot);
    if (!binding || binding->ioSlot == IO_SLOT_INVALID) {
        outStatus->reason = DomainSlotStatusReason::Unbound;
        return true;
    }

    outStatus->ioSlot = binding->ioSlot;
    outStatus->ioId = ioIdFromSlot(binding->ioSlot);
    if (!ioSvc_ || !ioSvc_->meta ||
        ioSvc_->meta(ioSvc_->ctx, outStatus->ioId, &outStatus->meta) != IO_OK) {
        outStatus->reason = DomainSlotStatusReason::NotConfigured;
        return true;
    }

    outStatus->hasMeta = 1U;
    outStatus->hasBindingPort = bindingPortExists_(outStatus->meta.bindingPort) ? 1U : 0U;

    if (ioSvc_->runtimeStatus) {
        IoRuntimeStatus runtime{};
        if (ioSvc_->runtimeStatus(ioSvc_->ctx, outStatus->ioId, &runtime) == IO_OK) {
            if (runtime.state == IO_RUNTIME_HIDDEN) {
                outStatus->state = DomainSlotRuntimeState::Hidden;
                switch (runtime.reason) {
                    case IO_RUNTIME_REASON_WAITING_FOR_CIRCULATION:
                        outStatus->reason = DomainSlotStatusReason::WaitingForCirculation;
                        break;
                    case IO_RUNTIME_REASON_PROGRAM_PAUSED:
                        outStatus->reason = DomainSlotStatusReason::ProgramPaused;
                        break;
                    default: break;
                }
                return true;
            }
            if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) {
                outStatus->state = DomainSlotRuntimeState::ManuallyDisabled;
                outStatus->reason =
                    (runtime.reason == IO_RUNTIME_REASON_IO_MODULE_DISABLED)
                        ? DomainSlotStatusReason::IoModuleDisabled
                    : (runtime.reason == IO_RUNTIME_REASON_DRIVER_DISABLED)
                        ? DomainSlotStatusReason::DriverDisabled
                    : (runtime.reason == IO_RUNTIME_REASON_EXPANDER_DISABLED)
                        ? DomainSlotStatusReason::ExpanderDisabled
                        : DomainSlotStatusReason::SlotDisabled;
                return true;
            }
            if (runtime.state == IO_RUNTIME_ERROR) {
                outStatus->state = DomainSlotRuntimeState::Error;
                outStatus->error = 1U;
                outStatus->reason =
                    (runtime.reason == IO_RUNTIME_REASON_HARDWARE_NOT_DETECTED)
                        ? DomainSlotStatusReason::HardwareNotDetected
                    : (runtime.reason == IO_RUNTIME_REASON_BINDING_RESOLUTION_FAILED)
                        ? DomainSlotStatusReason::BindingResolutionFailed
                    : (runtime.reason == IO_RUNTIME_REASON_DRIVER_INIT_FAILED)
                        ? DomainSlotStatusReason::DriverInitFailed
                        : DomainSlotStatusReason::ReadFailed;
                return true;
            }
        }
    }

    if (!outStatus->hasBindingPort && outStatus->meta.sourceValue == 0xFFFFu) {
        outStatus->reason = DomainSlotStatusReason::NoBinding;
        return true;
    }

    if (outStatus->meta.kind != IO_KIND_DIGITAL_OUT && ioSvc_->sensorStatus) {
        IoSensorStatus sensor{};
        const IoStatus sensorResult = ioSvc_->sensorStatus(ioSvc_->ctx, outStatus->ioId, &sensor);
        if (sensorResult == IO_OK && sensor.enabled == 0U) {
            outStatus->state = DomainSlotRuntimeState::ManuallyDisabled;
            outStatus->reason = DomainSlotStatusReason::DriverDisabled;
            return true;
        }
        if (sensorResult == IO_OK && sensor.enabled != 0U && sensor.valid == 0U) {
            outStatus->state = DomainSlotRuntimeState::Error;
            outStatus->error = 1U;
            outStatus->reason = DomainSlotStatusReason::NoValidValue;
            return true;
        }
    }

    if (outStatus->hasPoolDevice) {
        if (!outStatus->poolMeta.enabled ||
            outStatus->poolMeta.blockReason == POOL_DEVICE_BLOCK_DISABLED) {
            outStatus->state = DomainSlotRuntimeState::ManuallyDisabled;
            outStatus->reason = DomainSlotStatusReason::SlotDisabled;
            return true;
        }
        if (outStatus->poolMeta.blockReason != POOL_DEVICE_BLOCK_NONE) {
            outStatus->state = DomainSlotRuntimeState::Error;
            outStatus->error = 1U;
            outStatus->reason = DomainSlotStatusReason::PoolDeviceBlocked;
            return true;
        }
    }

    if (ioSvc_->readValue &&
        ioSvc_->readValue(ioSvc_->ctx, outStatus->ioId, &outStatus->value) == IO_OK &&
        outStatus->value.valid) {
        outStatus->state = DomainSlotRuntimeState::Active;
        outStatus->active = 1U;
        outStatus->hasValue = 1U;
        return true;
    }

    outStatus->state = DomainSlotRuntimeState::Error;
    outStatus->error = 1U;
    outStatus->reason = DomainSlotStatusReason::ReadFailed;
    return true;
}

bool DomainStatusServiceProvider::summary_(DomainStatusSummary* outSummary) const
{
    if (!outSummary || !domain_) return false;
    *outSummary = DomainStatusSummary{};
    outSummary->total = domain_->domainSlotCount;

    for (uint8_t i = 0U; i < domain_->domainSlotCount; ++i) {
        DomainSlotStatus status{};
        if (!slotStatus_(domain_->domainSlots[i].id, &status)) continue;
        if (status.state == DomainSlotRuntimeState::Active) ++outSummary->active;
        else if (status.state == DomainSlotRuntimeState::ManuallyDisabled) ++outSummary->manuallyDisabled;
        else if (status.state == DomainSlotRuntimeState::Error) ++outSummary->error;
        else if (status.state == DomainSlotRuntimeState::Hidden) ++outSummary->hidden;
        else ++outSummary->sleeping;
    }
    return true;
}

bool DomainStatusServiceProvider::hasDomainSlotError_() const
{
    DomainSlotStatus status{};
    return firstError_(&status);
}

bool DomainStatusServiceProvider::firstError_(DomainSlotStatus* outStatus) const
{
    if (!outStatus || !domain_) return false;
    for (uint8_t i = 0U; i < domain_->domainSlotCount; ++i) {
        DomainSlotStatus status{};
        if (!slotStatus_(domain_->domainSlots[i].id, &status) || !status.error) continue;
        *outStatus = status;
        return true;
    }
    *outStatus = DomainSlotStatus{};
    return false;
}
