#include "ccxac_antitamper.h"
#include "ccxac_client.h"
#include "ccxac_bridge.h"
#include <cstring>

/* Valeur de RF_DEPTHHACK (cgame/tr_types.h) : le .cpp ne voit pas cg_local.h. */
#define CCXAC_RF_DEPTHHACK 0x000008

namespace ccxac {
namespace {

// Allow scene setup to settle, as in Nitmod's renderer integrity check.
const unsigned RENDER_WARMUP_SUBMISSIONS = 501;
bool initialized = false;
bool reported = false;
unsigned renderSubmissions = 0;
const char* pendingViolation = NULL;

bool checksEnabled() {
    return initialized && Client::isEnabled() && Client::isAntiTamperEnabled() &&
        CCxAC_AntiTamperAllowed() != 0;
}

void clearDetections() {
    reported = false;
    renderSubmissions = 0;
    pendingViolation = NULL;
}

} // namespace

void AntiTamper::init() {
    if (!initialized) {
        clearDetections();
        initialized = true;
    }
}

void AntiTamper::shutdown() {
    initialized = false;
    clearDetections();
}

void AntiTamper::observeRenderSubmission(int before, int after) {
    if (!checksEnabled() || reported) {
        return;
    }
    if (renderSubmissions < RENDER_WARMUP_SUBMISSIONS) {
        ++renderSubmissions;
        return;
    }

    // Engine submission takes a const refEntity. Effects (including view
    // weapons with RF_DEPTHHACK) are already applied before this call.
    if (before != after) {
        reportTamper("render_flags_modified");
    }
}

void AntiTamper::observePlayerHead(int before, int after) {
    if (!checksEnabled() || reported) {
        return;
    }

    // Only CG_Player's world-space head uses this check, never view weapons,
    // HUD portraits or limbo previews. Fire/powerup drawing restores the
    // original entity; demo wallhack is excluded by checksEnabled().
    if ((before | after) & CCXAC_RF_DEPTHHACK) {
        reportTamper("player_head_depthhack");
    } else if (before != after) {
        reportTamper("player_head_flags_modified");
    }
}

void AntiTamper::reportTamper(const char* details) {
    if (checksEnabled() && !reported && !pendingViolation) {
        // Callers supply fixed internal reason strings. Do not send commands
        // from render callbacks: queue one report for the next client frame.
        pendingViolation = details;
    }
}

void AntiTamper::check() {
    if (!checksEnabled()) {
        clearDetections();
        return;
    }
    if (pendingViolation && !reported) {
        reported = true;
        /* Rapport par le canal binaire : aucun hook de commande externe. */
        char payload[256];
        int type = CCXAC_VIOLATION_GAMEHACK;
        std::memcpy(payload, &type, sizeof(type));
        const char* reason = pendingViolation ? pendingViolation : "gamehack";
        std::strncpy(payload + sizeof(type), reason, sizeof(payload) - sizeof(type) - 1);
        payload[sizeof(payload) - 1] = '\0';
        Client::sendBinaryMessage(CCXAC_MSG_VIOLATION, payload,
            (int)sizeof(type) + (int)std::strlen(payload + sizeof(type)) + 1);
        pendingViolation = NULL;
    }
}

} // namespace ccxac
