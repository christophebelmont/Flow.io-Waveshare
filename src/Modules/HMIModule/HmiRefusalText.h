#pragma once
/** Refusal causes for the Nextion alert banner and forcing popup. */
#include <stdio.h>
#include "Core/Services/PoolRefusal.h"

// Both Nextion fields hold 31 characters; the popup spends 3 on its protocol prefix.
constexpr size_t kHmiRefusalTextMax = 28;

inline const char* hmiRefusalLabel(PoolRefusal reason)
{
    switch (reason) {
        case PoolRefusal::FiltrationNeeded: return " en marche";
        case PoolRefusal::CycleRunning: return "Cycle auto en cours";
        case PoolRefusal::WinterStopped: return "Arrete pour hivernage";
        case PoolRefusal::AutomationOff: return "Gestion auto desactivee";
        case PoolRefusal::RobotNotToday: return "Pas de robot ce jour";
        case PoolRefusal::RobotDone: return "Robot deja passe";
        case PoolRefusal::NoObstacle: return "Depart auto en attente";
        case PoolRefusal::RobotRunning: return "Nettoyage en cours";
        case PoolRefusal::FillingRunning: return "Remplissage: niveau bas";
        case PoolRefusal::FiltrationForOxygen: return "Dose oxygene en attente";
        case PoolRefusal::SetpointInvalid: return "Consigne invalide";
        case PoolRefusal::OxygenNotDue: return "Pas de dose a injecter";
        case PoolRefusal::OxygenFlow: return "Debit pompe non regle";
        case PoolRefusal::OxygenConfig: return "Dose oxygene nulle";
        case PoolRefusal::ControlNotReady: return "Changement reglage en cours";
        case PoolRefusal::Starting: return "Demarrage en cours";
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
        case PoolRefusal::FiltrationOffSchedule:
        case PoolRefusal::FiltrationInSchedule:
        case PoolRefusal::WinterCold:
        case PoolRefusal::CirculationDelay:
        case PoolRefusal::PhReached:
        case PoolRefusal::OrpReached:
        case PoolRefusal::HeaterReached:
        case PoolRefusal::HeatingRunning:
        case PoolRefusal::DosingRunning:
        case PoolRefusal::FiltrationForProbe:
        case PoolRefusal::ProbeRunning:
        case PoolRefusal::ProbeWait:
        case PoolRefusal::DosePause:
        case PoolRefusal::DoseTooSmall:
        case PoolRefusal::WaterTooCold:
        case PoolRefusal::None:
        case PoolRefusal::Count: break;
    }
    return "";
}

// One short line: the original cause when it is known, otherwise the obstacle.
inline void hmiRefusalText(const PoolRefusalDetail& refusal, char* out, size_t len)
{
    const PoolRefusalFact& detail = refusal.cause.reason != PoolRefusal::None ? refusal.cause : refusal;
    const double value = detail.value, limit = detail.limit;
    switch (detail.reason) {
        case PoolRefusal::WaterTooCold: snprintf(out, len, "Eau %.1fC, mini %.1fC", value, limit); return;
        case PoolRefusal::FiltrationOffSchedule: snprintf(out, len, "Hors plage %.0fh-%.0fh", value, limit); return;
        case PoolRefusal::FiltrationInSchedule: snprintf(out, len, "Plage en cours: %.0fh-%.0fh", value, limit); return;
        case PoolRefusal::WinterCold: snprintf(out, len, "Air %.1fC, seuil %.1fC", value, limit); return;
        case PoolRefusal::CirculationDelay: snprintf(out, len, "Filtration %.0f/%.0f min", value, limit); return;
        case PoolRefusal::PhReached: snprintf(out, len, "pH %.2f, consigne %.2f", value, limit); return;
        case PoolRefusal::OrpReached: snprintf(out, len, "ORP %.0f, depart < %.0f", value, limit); return;
        case PoolRefusal::HeaterReached: snprintf(out, len, "Eau %.1fC, depart < %.1fC", value, limit); return;
        case PoolRefusal::HeatingRunning: snprintf(out, len, "Chauffe %.1fC/%.1fC", value, limit); return;
        case PoolRefusal::DosingRunning: snprintf(out, len, "Injection: %.4g/%.4g", value, limit); return;
        case PoolRefusal::FiltrationForProbe: snprintf(out, len, "Mesure eau: encore %.0f min", value); return;
        case PoolRefusal::ProbeRunning: snprintf(out, len, "Mesure eau: encore %.0f min", value); return;
        case PoolRefusal::ProbeWait: snprintf(out, len, "Mesure eau dans %.0f min", value); return;
        case PoolRefusal::DosePause: snprintf(out, len, "Pause dosage: %.0f min", value); return;
        case PoolRefusal::DoseTooSmall: snprintf(out, len, "Ecart faible: %.4g/%.4g", value, limit); return;
        default: break;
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
