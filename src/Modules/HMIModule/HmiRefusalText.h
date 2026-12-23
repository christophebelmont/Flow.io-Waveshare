#pragma once
/** Refusal causes for the Nextion alert banner and forcing popup. */
#include <stdio.h>
#include "Core/Services/PoolRefusal.h"

// Both Nextion fields hold 31 characters; the popup spends 3 on its protocol prefix.
constexpr size_t kHmiRefusalTextMax = 28;

inline const char* hmiRefusalLabel(PoolRefusal reason)
{
    switch (reason) {
        case PoolRefusal::AutoMode: return "Mode Auto actif";
        case PoolRefusal::WinterMode: return "Mode Hiver actif";
        case PoolRefusal::ControlNotReady: return "Reglage/demarrage en cours";
        case PoolRefusal::OutputsSuspended: return "Sorties suspendues";
        case PoolRefusal::Busy: return "Controleur occupe";
        case PoolRefusal::PressureHigh: return "Alarme pression haute";
        case PoolRefusal::PressureLow: return "Alarme pression basse";
        case PoolRefusal::FreezeProtection: return "Protection antigel active";
        case PoolRefusal::PhTankLow: return "Cuve pH basse";
        case PoolRefusal::DisinfectantTankLow: return "Cuve desinfectant basse";
        case PoolRefusal::PhUnavailable: return "Mesure pH indisponible";
        case PoolRefusal::OrpUnavailable: return "Mesure ORP indisponible";
        case PoolRefusal::WaterTempUnavailable: return "Temp. eau indisponible";
        case PoolRefusal::WaterTempStale: return "Temp. eau trop ancienne";
        case PoolRefusal::LevelUnavailable: return "Niveau d'eau indisponible";
        case PoolRefusal::LevelSufficient: return "Niveau d'eau pas bas";
        case PoolRefusal::FillTimeout: return "Duree max remplissage";
        // Suffixes: the equipment name is written before them.
        case PoolRefusal::DependencyOff: return " a l'arret";
        case PoolRefusal::DependencySlow: return " trop lente";
        case PoolRefusal::DependencyFault: return " en defaut";
        case PoolRefusal::DependencyUnconfirmed: return " non confirme";
        case PoolRefusal::DependencyDisabled: return " desactive";
        case PoolRefusal::DependencyBlocked: return " bloque";
        case PoolRefusal::DependencyInvalid: return "Dependances invalides";
        case PoolRefusal::HeaterNoFlow: return "PAC : pas de debit d'eau";
        case PoolRefusal::HeaterFlowFault: return "PAC : defaut de debit";
        case PoolRefusal::DailyLimit: return "Duree max du jour atteinte";
        case PoolRefusal::Disabled: return "Equipement desactive";
        case PoolRefusal::DriverNotReady: return "Liaison non initialisee";
        case PoolRefusal::DeviceFault: return "Equipement en defaut";
        case PoolRefusal::FeedbackStale: return "Etat reel inconnu";
        case PoolRefusal::CommunicationLost: return "Communication perdue";
        case PoolRefusal::Unsupported: return "Forcage non compatible";
        case PoolRefusal::ClockUnset: return "Heure non reglee";
        case PoolRefusal::SavePending: return "Enregistrement en cours";
        case PoolRefusal::SaveFailed: return "Echec d'enregistrement";
        case PoolRefusal::Controller: return "Securite, cause inconnue";
        case PoolRefusal::WaterTooCold: // Formatted from its two temperatures below.
        case PoolRefusal::None:
        case PoolRefusal::Count: break;
    }
    return "";
}

inline void hmiRefusalText(const PoolRefusalDetail& detail, char* out, size_t len)
{
    if (detail.reason == PoolRefusal::WaterTooCold) {
        snprintf(out, len, "Eau %.1fC, mini %.1fC", double(detail.value), double(detail.limit));
        return;
    }
    const char* label = hmiRefusalLabel(detail.reason);
    size_t name = 0;
    if (label[0] == ' ') {
        const size_t room = kHmiRefusalTextMax - strlen(label);
        name = strnlen(detail.device, sizeof(detail.device));
        if (name > room) {
            name = room;
            // Names may be accented: never cut inside a UTF-8 character.
            while (name && (uint8_t(detail.device[name]) & 0xC0U) == 0x80U) --name;
        }
    }
    snprintf(out, len, "%.*s%s", int(name), detail.device, label);
}
