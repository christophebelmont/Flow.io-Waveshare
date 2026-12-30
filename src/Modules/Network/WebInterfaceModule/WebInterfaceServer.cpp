#include "Core/Values/DataValueView.h"
/**
 * @file WebInterfaceServer.cpp
 * @brief HTTP server wiring and network-facing endpoints for WebInterfaceModule.
 */

#include "Core/Values/ValueFormat.h"
#include "WebInterfaceModule.h"
#include "WebMemoryDiagnostics.h"
#include "WebModbusRoutes.h"
#include "LegacyRemoteOta.h"
#include "RemoteNextionOta.h"
#include "../../../../shared/hmi/NextionTftRecovery.h"
#include "RuntimeActionArguments.h"

#include "Board/BoardSpec.h"
#include "App/BuildFlags.h"
#include "Core/FirmwareVersion.h"
#include "Core/ReleaseStorage.h"
#include "Core/Generated/RuntimeUiManifest_Generated.h"
#include "Core/Generated/RuntimeUiManifestJson_Generated.h"
#include "Core/I2cCfgProtocol.h"
#include "Core/Services/IAlarm.h"
#include "Core/Services/PoolRefusalJson.h"
#include "Core/SystemLimits.h"
#include "Core/SystemStats.h"
#include "Core/SpiRamJsonDocument.h"
#include "Core/SpiRamObject.h"
#include <array>
#include "HistoryJson.h"
#include "Domain/Pool/PoolIds.h"
#include "Domain/Pool/PoolDomain.h"
#include "Core/Services/IPoolDevice.h"
#include "Modules/PoolDeviceModule/Drivers/PoolTelemetryJson.h"
#include "Core/Services/IPoolConfiguration.h"
#include "Core/Services/ISystemHealth.h"
#include "Modules/IOModule/IODerivedValueName.h"
#include "Modules/IOModule/IORuntime.h"
#include "Modules/PoolDeviceModule/PoolDeviceRuntime.h"
#include "Modules/Network/MQTTModule/MQTTRuntime.h"
#include "Profiles/Waveshare/WaveshareIoLayout.h"

#define LOG_MODULE_ID ((LogModuleId)LogModuleIdValue::WebInterfaceModule)
#include "Core/ModuleLog.h"

#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <new>
#include <stdlib.h>
#include <time.h>
#include <Arduino.h>
#include <WiFi.h>
#include <ETH.h>
#include <ArduinoJson.h>
#include <SPIFFS.h>
#include <FS.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <memory>
#include <stdarg.h>
#include "Core/DataKeys.h"
#include "Core/EventBus/EventPayloads.h"
#include "Modules/Network/TimeModule/TimeRuntime.h"
#include "Modules/Network/WifiModule/WifiRuntime.h"

#ifndef FLOW_WEB_UNIFY_STATUS_CARD_ICONS
#define FLOW_WEB_UNIFY_STATUS_CARD_ICONS 0
#endif

#ifndef FLOW_WEB_HEAP_FORENSICS
#define FLOW_WEB_HEAP_FORENSICS 0
#endif

#ifndef TFT_FIRMW
#define TFT_FIRMW "0.0.0"
#endif

namespace {

constexpr size_t kLocalUpgradeManifestMax = 1024U;

struct LocalUpgradeBeginContext {
    bool ok = false;
    uint32_t transactionId = 0U;
    char error[144]{};
    char manifest[kLocalUpgradeManifestMax + 1U]{};
};

struct LocalUpgradeImageContext {
    bool ok = false;
    uint32_t transactionId = 0U;
    FirmwareUpdateTarget target = FirmwareUpdateTarget::Waveshare;
    uint32_t startedAtMs = 0U;
    size_t received = 0U;
    size_t total = 0U;
    uint32_t chunks = 0U;
    uint32_t maxWriteMs = 0U;
    uint32_t slowChunks = 0U;
    uint32_t lastSlowWarningMs = 0U;
    char error[144]{};
};

constexpr uintptr_t kRequestContextAllocationFailed = 1U;

}  // namespace

static void sanitizeJsonString_(char* s)
{
    if (!s) return;
    for (size_t i = 0; s[i] != '\0'; ++i) {
        if (s[i] == '"' || s[i] == '\\' || s[i] == '\n' || s[i] == '\r' || s[i] == '\t') {
            s[i] = ' ';
        }
    }
}

static void printJsonEscaped_(Print& out, const char* s)
{
    out.print('\"');
    if (s) {
        for (const char* p = s; *p != '\0'; ++p) {
            switch (*p) {
            case '\"': out.print("\\\""); break;
            case '\\': out.print("\\\\"); break;
            case '\b': out.print("\\b"); break;
            case '\f': out.print("\\f"); break;
            case '\n': out.print("\\n"); break;
            case '\r': out.print("\\r"); break;
            case '\t': out.print("\\t"); break;
            default:
                if ((uint8_t)*p < 0x20U) {
                    if ((uint8_t)*p == 0x1BU) out.print("\\u001b");
                    else out.print('?');
                } else {
                    out.print(*p);
                }
                break;
            }
        }
    }
    out.print('\"');
}

static bool parseBoolParam_(const char* in, bool fallback)
{
    if (!in || in[0] == '\0') return fallback;
    if (strcasecmp(in, "1") == 0 || strcasecmp(in, "true") == 0 || strcasecmp(in, "yes") == 0 ||
        strcasecmp(in, "on") == 0) {
        return true;
    }
    if (strcasecmp(in, "0") == 0 || strcasecmp(in, "false") == 0 || strcasecmp(in, "no") == 0 ||
        strcasecmp(in, "off") == 0) {
        return false;
    }
    return fallback;
}

// ---------------------------------------------------------------------------
// Authentication helpers and login page
// ---------------------------------------------------------------------------

static constexpr char kSessionCookieName[] = "flowio_session";
static constexpr size_t kSessionTokenMax = 256;
// Browser cookie lifetime for the session token (12 hours). Must not exceed
// UserModule::kTokenTtlSeconds, which caps the absolute session duration.
static constexpr uint32_t kSessionCookieMaxAgeSeconds = 12U * 60U * 60U;

static bool pathStartsWith_(const char* path, const char* prefix)
{
    if (!path || !prefix) return false;
    return strncmp(path, prefix, strlen(prefix)) == 0;
}

static bool pathEquals_(const char* path, const char* expected)
{
    if (!path || !expected) return false;
    return strcmp(path, expected) == 0;
}

static bool isPublicAuthPath_(AsyncWebServerRequest* request, const char* url)
{
    if (!url || url[0] == '\0') return false;
    const bool isGet = request && request->method() == HTTP_GET;

    // Session endpoints self-authorize; always reachable.
    if (pathStartsWith_(url, "/api/auth/")) return true;
    // Login page and static web assets.
    if (pathStartsWith_(url, "/login")) return true;
    if (pathStartsWith_(url, "/webinterface/")) return true;
    if (pathEquals_(url, "/favicon.ico")) return true;
    if (pathEquals_(url, "/")) return true;
    // Captive portal detectors must stay unauthenticated.
    if (pathEquals_(url, "/generate_204") ||
        pathEquals_(url, "/gen_204") ||
        pathEquals_(url, "/hotspot-detect.html") ||
        pathEquals_(url, "/connecttest.txt") ||
        pathEquals_(url, "/ncsi.txt")) {
        return true;
    }
    // Health probes.
    if (pathEquals_(url, "/webinterface/health") || pathEquals_(url, "/webserial/health")) {
        return true;
    }
    // Rescue console (left as-is by design decision) and the read-only endpoints
    // it relies on.
    if (pathEquals_(url, "/rescue") || pathEquals_(url, "/webinterface/rescue")) {
        return true;
    }
    if (isGet &&
        (pathEquals_(url, "/api/web/meta") ||
         pathEquals_(url, "/api/network/mode") ||
         pathEquals_(url, "/api/wifi/scan") ||
         pathEquals_(url, "/api/wifi/config") ||
         pathEquals_(url, "/api/fwupdate/config") ||
         pathEquals_(url, "/api/fwupdate/status"))) {
        return true;
    }
    return false;
}

static bool requiresAdmin_(AsyncWebServerRequest* request, const char* url)
{
    if (!request || request->method() != HTTP_POST || !url) return false;
    // System update and destructive system actions are reserved to admins.
    return pathStartsWith_(url, "/api/modbus/") ||
           pathStartsWith_(url, "/api/fwupdate/") ||
           pathStartsWith_(url, "/api/upgrade/") ||
           pathStartsWith_(url, "/api/system/") ||
           pathStartsWith_(url, "/api/flow/system/") ||
           pathStartsWith_(url, "/fwupdate/");
}

static bool extractSessionCookie_(AsyncWebServerRequest* request, char* out, size_t outLen)
{
    if (!request || !out || outLen == 0U) return false;
    out[0] = '\0';
    // Reuse the request-owned header value instead of copying its String
    // on every authenticated HTTP request.
    const AsyncWebHeader* cookie = request->getHeader("Cookie");
    if (!cookie) return false;
    const String& cookieHeader = cookie->value();
    if (cookieHeader.isEmpty()) return false;

    const size_t nameLen = strlen(kSessionCookieName);
    int start = 0;
    const int total = (int)cookieHeader.length();
    while (start < total) {
        // Skip spaces and separators.
        while (start < total && (cookieHeader[start] == ' ' || cookieHeader[start] == ';')) ++start;
        // Compare cookie name.
        if (start + (int)nameLen <= total &&
            memcmp(cookieHeader.c_str() + start, kSessionCookieName, nameLen) == 0) {
            int eq = start + nameLen;
            while (eq < total && cookieHeader[eq] == ' ') ++eq;
            if (eq < total && cookieHeader[eq] == '=') {
                ++eq;
                int end = eq;
                while (end < total && cookieHeader[end] != ';') ++end;
                const size_t valueLen = (size_t)(end - eq);
                if (valueLen > 0U && valueLen < outLen) {
                    memcpy(out, cookieHeader.c_str() + eq, valueLen);
                    out[valueLen] = '\0';
                    return true;
                }
            }
            return false;
        }
        // Advance to next cookie.
        int semi = start;
        while (semi < total && cookieHeader[semi] != ';') ++semi;
        start = semi + 1;
    }
    return false;
}

static const char kLoginPageHtml[] PROGMEM = R"HTML(
<!doctype html>
<html lang="fr">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
  <meta name="theme-color" content="#eef8fc" />
  <link rel="icon" type="image/png" href="/webinterface/favicon.png" />
  <title>flow.io - Connexion</title>
  <script>
    (function () {
      var theme = 'light';
      try {
        theme = localStorage.getItem('flow_web_theme') === 'dark' ? 'dark' : 'light';
      } catch (err) {}
      document.documentElement.setAttribute('data-theme', theme);
      document.documentElement.style.colorScheme = theme;
    })();
  </script>
  <style>
  :root { color-scheme:light; --bg:#eef8fc; --panel:rgba(255,255,255,.96); --line:#cfdeea; --text:#071a35; --muted:#64748b; --accent:#09afc6; --accent-dark:#087fb2; --accent-soft:#dff6fa; --bad:#b4233a; --field:#fff; --shadow:0 28px 80px rgba(28,91,125,.16); }
  html[data-theme="dark"] { color-scheme:dark; --bg:#07111f; --panel:rgba(17,28,43,.96); --line:#2c405a; --text:#edf5ff; --muted:#a9b9cf; --accent:#32c8d6; --accent-dark:#1687d8; --accent-soft:#12384a; --bad:#ff7b8a; --field:#0b1726; --shadow:0 28px 80px rgba(0,0,0,.42); }
  * { box-sizing: border-box; }
  html, body { min-height:100%; }
  body { margin:0; min-height:100vh; color:var(--text); font-family:"Inter","Segoe UI",Roboto,Arial,sans-serif; background:
    radial-gradient(circle at 12% 18%,rgba(41,185,211,.2),transparent 28%),
    radial-gradient(circle at 88% 84%,rgba(71,157,220,.16),transparent 28%),
    linear-gradient(135deg,var(--bg) 0%,#f9fcfe 52%,#e9f6fb 100%); overflow-x:hidden; }
  html[data-theme="dark"] body { background:radial-gradient(circle at 12% 18%,rgba(41,185,211,.14),transparent 28%),radial-gradient(circle at 88% 84%,rgba(71,157,220,.12),transparent 28%),var(--bg); }
  body::before, body::after { content:""; position:fixed; z-index:0; width:58vw; height:25vw; min-height:180px; border-radius:50%; border:1px solid rgba(87,190,219,.2); transform:rotate(-9deg); pointer-events:none; }
  body::before { left:-18vw; bottom:-12vw; box-shadow:0 -26px 0 rgba(153,222,236,.1),0 -52px 0 rgba(153,222,236,.07); }
  body::after { right:-25vw; top:3vw; box-shadow:0 26px 0 rgba(153,222,236,.1),0 52px 0 rgba(153,222,236,.07); }
  .shell { position:relative; z-index:1; width:min(1120px,calc(100% - 48px)); min-height:100vh; margin:auto; display:grid; grid-template-columns:minmax(0,1.08fr) minmax(390px,.92fr); align-items:center; gap:clamp(48px,8vw,112px); padding:48px 0; }
  .intro { padding:12px 0 12px clamp(0px,2vw,24px); }
  .intro-brand img { display:block; width:242px; height:auto; }
  html[data-theme="dark"] .intro-brand img, html[data-theme="dark"] .brand img { filter:brightness(0) invert(1); }
  .tagline { max-width:540px; margin:24px 0 0; color:var(--muted); font-size:clamp(18px,1.7vw,22px); font-weight:650; line-height:1.35; letter-spacing:-.015em; }
  .card { width:100%; max-width:480px; justify-self:end; background:var(--panel); border:1px solid rgba(255,255,255,.78); border-radius:24px; padding:clamp(32px,4vw,52px); box-shadow:var(--shadow); backdrop-filter:blur(12px); }
  html[data-theme="dark"] .card { border-color:var(--line); }
  .brand { display:none; justify-content:center; margin-bottom:28px; }
  .brand img { width:184px; max-width:100%; height:auto; }
  h1 { font-size:clamp(27px,3vw,34px); margin:0 0 8px; text-align:center; letter-spacing:-.035em; }
  .sub { color:var(--muted); font-size:14px; margin:0 0 32px; text-align:center; line-height:1.5; }
  label { display:block; margin:18px 0 8px; font-size:13px; font-weight:750; color:var(--text); }
  .field { position:relative; }
  .field-icon { position:absolute; left:15px; top:50%; width:19px; height:19px; transform:translateY(-50%); color:#70839b; pointer-events:none; }
  input { width:100%; min-height:52px; border:1px solid var(--line); border-radius:11px; background:var(--field); color:var(--text); padding:10px 46px; font:inherit; font-size:14px; transition:border-color .16s ease,box-shadow .16s ease,background .16s ease; }
  input::placeholder { color:#91a1b4; }
  input:focus { outline:none; border-color:var(--accent); box-shadow:0 0 0 4px rgba(43,183,198,.14); }
  .password-toggle { position:absolute; right:5px; top:50%; width:42px; height:42px; transform:translateY(-50%); border:0; border-radius:8px; padding:0; background:transparent; color:#70839b; cursor:pointer; display:grid; place-items:center; }
  .password-toggle:hover { color:var(--accent-dark); background:var(--accent-soft); }
  .password-toggle svg { width:20px; height:20px; }
  .submit { width:100%; min-height:54px; margin-top:28px; border:0; border-radius:12px; padding:0 20px; background:linear-gradient(100deg,var(--accent-dark),var(--accent)); color:#fff; font-size:15px; font-weight:800; cursor:pointer; box-shadow:0 12px 26px rgba(9,175,198,.22); transition:transform .16s ease,filter .16s ease,box-shadow .16s ease; }
  .submit:hover { filter:brightness(1.05); transform:translateY(-1px); box-shadow:0 15px 30px rgba(9,175,198,.28); }
  .submit:active { transform:translateY(0); }
  .submit:disabled { opacity:.58; cursor:wait; transform:none; }
  .status { min-height:20px; margin-top:12px; font-size:13px; color:var(--bad); text-align:center; }
  .secure { display:flex; align-items:center; justify-content:center; gap:8px; margin-top:18px; padding-top:20px; border-top:1px solid var(--line); color:var(--muted); font-size:12px; }
  .secure svg { width:16px; height:16px; color:var(--accent-dark); }
  @media (max-width:820px) {
    .shell { width:min(100% - 32px,500px); grid-template-columns:1fr; gap:28px; padding:32px 0; }
    .intro { padding:0; text-align:center; }
    .intro-brand, .tagline { display:none; }
    .card { justify-self:center; }
    .brand { display:flex; }
  }
  @media (max-width:480px) {
    .shell { width:100%; min-height:100vh; padding:0; align-items:stretch; }
    .intro { display:none; }
    .card { max-width:none; min-height:100vh; border:0; border-radius:0; padding:42px 24px 28px; display:flex; flex-direction:column; justify-content:center; box-shadow:none; }
    .brand { margin-bottom:24px; }
  }
  @media (prefers-reduced-motion:reduce) { *, *::before, *::after { scroll-behavior:auto!important; transition:none!important; } }
</style>
</head>
<body>
  <main class="shell">
    <section class="intro" aria-label="Présentation flow.io">
      <div class="intro-brand"><img src="/webinterface/logo-flowio.png" alt="flow.io" /></div>
      <p class="tagline">The Open Platform for the Connected Pool</p>
    </section>
    <form class="card" id="loginForm">
      <div class="brand"><img src="/webinterface/logo-flowio.png" alt="flow.io" /></div>
      <h1>Connexion</h1>
      <p class="sub">Accédez à votre contrôleur de piscine connecté.</p>
      <label for="user">Identifiant</label>
      <div class="field">
        <svg class="field-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><circle cx="12" cy="8" r="3.5"/><path d="M5 20c.6-4 3-6 7-6s6.4 2 7 6"/></svg>
        <input id="user" name="username" autocomplete="username" placeholder="Votre identifiant" autofocus required />
      </div>
      <label for="pass">Mot de passe</label>
      <div class="field">
        <svg class="field-icon" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><rect x="5" y="10" width="14" height="10" rx="2"/><path d="M8.5 10V7.5a3.5 3.5 0 0 1 7 0V10"/></svg>
        <input id="pass" name="password" type="password" autocomplete="current-password" placeholder="Votre mot de passe" required />
        <button class="password-toggle" id="togglePass" type="button" aria-label="Afficher le mot de passe" aria-pressed="false"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><path d="M2.5 12s3.5-6 9.5-6 9.5 6 9.5 6-3.5 6-9.5 6-9.5-6-9.5-6Z"/><circle cx="12" cy="12" r="2.5"/></svg></button>
      </div>
      <button class="submit" id="submit" type="submit">Se connecter&nbsp;&nbsp;→</button>
      <div class="status" id="status" role="status" aria-live="polite"></div>
      <div class="secure"><svg viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.8" aria-hidden="true"><path d="m12 3 7 3v5c0 4.5-2.7 7.8-7 10-4.3-2.2-7-5.5-7-10V6l7-3Z"/><path d="m9 12 2 2 4-4"/></svg><span>Accès local sécurisé</span></div>
    </form>
  </main>
  <script>
  (() => {
    const form = document.getElementById("loginForm");
    const status = document.getElementById("status");
    const submit = document.getElementById("submit");
    const password = document.getElementById("pass");
    const togglePass = document.getElementById("togglePass");
    togglePass.addEventListener("click", () => {
      const reveal = password.type === "password";
      password.type = reveal ? "text" : "password";
      togglePass.setAttribute("aria-pressed", String(reveal));
      togglePass.setAttribute("aria-label", reveal ? "Masquer le mot de passe" : "Afficher le mot de passe");
    });
    form.addEventListener("submit", async (ev) => {
      ev.preventDefault();
      status.textContent = "";
      submit.disabled = true;
      try {
        const body = new URLSearchParams();
        body.set("username", document.getElementById("user").value);
        body.set("password", document.getElementById("pass").value);
        const res = await fetch("/api/auth/login", { method:"POST", body });
        const data = await res.json().catch(() => null);
        if (!res.ok || !data || data.ok !== true) {
          status.textContent = (data && data.err && data.err.msg) ? data.err.msg : "Connexion refusée";
          submit.disabled = false;
          return;
        }
        window.location.href = "/webinterface";
      } catch (_) {
        status.textContent = "Erreur de connexion";
        submit.disabled = false;
      }
    });
  })();
  </script>
</body>
</html>
)HTML";

static bool parseStrictBoolParam_(const char* in, bool& out)
{
    if (!in || in[0] == '\0') return false;
    if (strcasecmp(in, "1") == 0 || strcasecmp(in, "true") == 0) {
        out = true;
        return true;
    }
    if (strcasecmp(in, "0") == 0 || strcasecmp(in, "false") == 0) {
        out = false;
        return true;
    }
    return false;
}

static bool parseStrictUInt32Param_(const char* in, uint32_t& out)
{
    if (!in || in[0] == '\0' || in[0] == '-') return false;
    uint32_t parsed = 0U;
    for (const char* cursor = in; *cursor != '\0'; ++cursor) {
        if (*cursor < '0' || *cursor > '9') return false;
        const uint32_t digit = (uint32_t)(*cursor - '0');
        if (parsed > ((UINT32_MAX - digit) / 10U)) return false;
        parsed = (parsed * 10U) + digit;
    }
    out = parsed;
    return true;
}

static bool copyRequestParamValue_(AsyncWebServerRequest* request,
                                   const char* name,
                                   bool post,
                                   char* out,
                                   size_t outLen,
                                   const char* fallback = "")
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';
    if (!request || !name) {
        snprintf(out, outLen, "%s", fallback ? fallback : "");
        return false;
    }
    if (!request->hasParam(name, post)) {
        snprintf(out, outLen, "%s", fallback ? fallback : "");
        return false;
    }
    const AsyncWebParameter* param = request->getParam(name, post);
    if (!param) {
        snprintf(out, outLen, "%s", fallback ? fallback : "");
        return false;
    }
    const String& value = param->value();
    snprintf(out, outLen, "%s", value.c_str());
    return true;
}

static int32_t requestIntParam_(AsyncWebServerRequest* request,
                                const char* name,
                                int32_t fallback)
{
    if (!request || !name || !request->hasParam(name)) return fallback;
    const AsyncWebParameter* param = request->getParam(name);
    if (!param) return fallback;
    const String& value = param->value();
    const char* raw = value.c_str();
    char* end = nullptr;
    const long parsed = strtol(raw, &end, 10);
    if (!end || end == raw) return fallback;
    return (int32_t)parsed;
}

static constexpr size_t kWebResponseBudgetBytes = 2048U * 1024U;
static portMUX_TYPE gWebResponseBudgetMux = portMUX_INITIALIZER_UNLOCKED;
static size_t gWebResponseBytesReserved = 0U;
[[maybe_unused]] static uint32_t gWebResponseRejectCount = 0U;
[[maybe_unused]] static uint32_t gWebResponseRejectLastLogMs = 0U;

static bool reserveWebResponseBytes_(size_t bytes)
{
    bool reserved = false;
    portENTER_CRITICAL(&gWebResponseBudgetMux);
    if (gWebResponseBytesReserved <= kWebResponseBudgetBytes &&
        bytes <= kWebResponseBudgetBytes - gWebResponseBytesReserved) {
        gWebResponseBytesReserved += bytes;
        reserved = true;
    }
    portEXIT_CRITICAL(&gWebResponseBudgetMux);
    return reserved;
}

static void releaseWebResponseBytes_(size_t bytes)
{
    portENTER_CRITICAL(&gWebResponseBudgetMux);
    gWebResponseBytesReserved = bytes <= gWebResponseBytesReserved
        ? gWebResponseBytesReserved - bytes
        : 0U;
    portEXIT_CRITICAL(&gWebResponseBudgetMux);
}

struct WebJsonBuffer final : public Print {
    explicit WebJsonBuffer(size_t requestedCapacity)
        : capacity_(requestedCapacity)
    {
        if (capacity_ == 0U || !psramFound() || !reserveWebResponseBytes_(capacity_)) return;
        reserved_ = true;
        constexpr uint32_t kWebPsramReserveBytes = 512U * 1024U;
        const uint32_t freePsram = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (freePsram < capacity_ || freePsram - (uint32_t)capacity_ < kWebPsramReserveBytes) {
            releaseWebResponseBytes_(capacity_);
            reserved_ = false;
            return;
        }
        data_ = static_cast<char*>(
            heap_caps_malloc(capacity_, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (!data_) {
            releaseWebResponseBytes_(capacity_);
            reserved_ = false;
        }
    }

    ~WebJsonBuffer() override
    {
        if (data_) heap_caps_free(data_);
        if (reserved_) releaseWebResponseBytes_(capacity_);
    }

    WebJsonBuffer(const WebJsonBuffer&) = delete;
    WebJsonBuffer& operator=(const WebJsonBuffer&) = delete;

    size_t write(uint8_t value) override
    {
        return write(&value, 1U);
    }

    size_t write(const uint8_t* data, size_t size) override
    {
        if (!data_ || !data || size == 0U) return 0U;
        if (overflow_ || length_ >= capacity_ || size > (capacity_ - length_ - 1U)) {
            overflow_ = true;
            return 0U;
        }
        memcpy(data_ + length_, data, size);
        length_ += size;
        return size;
    }

    bool finish()
    {
        if (!data_ || overflow_ || length_ >= capacity_) return false;
        data_[length_] = '\0';
        return true;
    }

    void reset()
    {
        length_ = 0U;
        overflow_ = false;
        if (data_ && capacity_ > 0U) data_[0] = '\0';
    }

    bool valid() const { return data_ != nullptr; }
    bool overflowed() const { return overflow_; }
    size_t length() const { return length_; }
    size_t capacity() const { return capacity_; }

    size_t fillAt(uint8_t* out, size_t maxLen, size_t index) const
    {
        if (!out || maxLen == 0U || !data_ || index >= length_) return 0U;
        const size_t remaining = length_ - index;
        const size_t count = remaining < maxLen ? remaining : maxLen;
        memcpy(out, data_ + index, count);
        return count;
    }

private:
    char* data_ = nullptr;
    size_t capacity_ = 0U;
    size_t length_ = 0U;
    bool overflow_ = false;
    bool reserved_ = false;
};

template <size_t N>
static inline void sendProgmemLiteral_(AsyncWebServerRequest* request, const char* contentType, const char (&content)[N])
{
    if (!request || !contentType || N == 0U) return;
    request->send(200, contentType, reinterpret_cast<const uint8_t*>(content), N - 1U);
}

namespace {
constexpr uint32_t kHttpLatencyInfoMs = 40U;
constexpr uint32_t kHttpLatencyWarnMs = 1000U;
constexpr uint32_t kHttpLatencyFlowCfgInfoMs = 200U;
constexpr uint32_t kHttpLatencyFlowCfgWarnMs = 1000U;
constexpr uint32_t kHeapGuardAssetFreeBytesLight = 8192U;
constexpr uint32_t kHeapGuardAssetFreeBytesMinor = 12288U;
constexpr uint32_t kHeapGuardAssetFreeBytesMajor = 15360U;
constexpr uint32_t kHeapGuardAssetLargestBytesLight = 4096U;
constexpr uint32_t kHeapGuardAssetLargestBytesMinor = 6144U;
constexpr uint32_t kHeapGuardAssetLargestBytesMajor = 8192U;
constexpr uint32_t kHeapGuardAssetInternalFreeBytesLight = 6144U;
constexpr uint32_t kHeapGuardAssetInternalFreeBytesMinor = 8192U;
constexpr uint32_t kHeapGuardAssetInternalFreeBytesMajor = 10240U;
constexpr uint32_t kHeapGuardAssetInternalLargestBytesLight = 3072U;
constexpr uint32_t kHeapGuardAssetInternalLargestBytesMinor = 4096U;
constexpr uint32_t kHeapGuardAssetInternalLargestBytesMajor = 6144U;
constexpr uint8_t kAssetBuildConcurrentLimit = 2U;
void (*gHttpActivityHook)(void*) = nullptr;
void* gHttpActivityHookCtx = nullptr;
portMUX_TYPE gAssetBuildMux = portMUX_INITIALIZER_UNLOCKED;
volatile uint8_t gAssetBuildInFlight = 0U;
volatile uint32_t gAssetBuildRejectCount = 0U;

struct WebHeapCharBuffer {
    explicit WebHeapCharBuffer(size_t requestedCapacity)
        : capacity(requestedCapacity)
    {
        if (capacity == 0U) return;
        data = static_cast<char*>(
            heap_caps_calloc(1, capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (!data) {
            data = static_cast<char*>(heap_caps_calloc(1, capacity, MALLOC_CAP_8BIT));
        }
    }

    ~WebHeapCharBuffer()
    {
        if (data) heap_caps_free(data);
    }

    WebHeapCharBuffer(const WebHeapCharBuffer&) = delete;
    WebHeapCharBuffer& operator=(const WebHeapCharBuffer&) = delete;

    explicit operator bool() const { return data != nullptr; }

    char* data = nullptr;
    size_t capacity = 0;
};

enum class ModuleJsonStatus : uint8_t { Ok, NotFound, TooLarge, NoMemory };

/**
 * @brief Serialize one ConfigStore module and hand the JSON to @p emit.
 *
 * Branches such as hmi/web/sondes can exceed the MQTT state scratch size: the
 * buffer grows (in PSRAM when possible) up to 64 KB rather than letting a
 * truncated fragment reach an otherwise successful response.
 */
template <typename Emit>
ModuleJsonStatus withModuleJson_(const ConfigStore& store, const char* module, Emit&& emit)
{
    constexpr size_t kMaxModuleJsonBytes = 64U * 1024U;
    for (size_t capacity = Limits::Mqtt::Buffers::StateCfg;
         capacity <= kMaxModuleJsonBytes;
         capacity = (capacity == kMaxModuleJsonBytes)
             ? kMaxModuleJsonBytes + 1U
             : ((capacity > kMaxModuleJsonBytes / 2U) ? kMaxModuleJsonBytes : capacity * 2U)) {
        WebHeapCharBuffer moduleJson(capacity);
        if (!moduleJson) return ModuleJsonStatus::NoMemory;
        bool truncated = false;
        const bool found = store.toJsonModule(module, moduleJson.data, moduleJson.capacity, &truncated);
        if (!found && !truncated) return ModuleJsonStatus::NotFound;
        if (truncated) continue;
        emit(moduleJson.data);
        return ModuleJsonStatus::Ok;
    }
    return ModuleJsonStatus::TooLarge;
}

struct BootLogJsonPageCtx {
    WebInterfaceModule* self = nullptr;
    Print* response = nullptr;
    bool first = true;
    uint16_t count = 0;
};

struct RuntimeLogJsonPageCtx {
    WebInterfaceModule* self = nullptr;
    Print* response = nullptr;
    bool first = true;
    uint16_t count = 0U;
    uint64_t lastSequence = 0U;
};

static const char* activityDomainName_(uint8_t domain)
{
    switch ((ActivityDomain)domain) {
        case ActivityDomain::System: return "system";
        case ActivityDomain::PoolLogic: return "poollogic";
        case ActivityDomain::PoolDevice: return "pooldevice";
        case ActivityDomain::Alarm: return "alarm";
        default: return "unknown";
    }
}

static const char* activitySourceName_(uint8_t source)
{
    switch ((ActivitySource)source) {
        case ActivitySource::System: return "system";
        case ActivitySource::Auto: return "auto";
        case ActivitySource::Manual: return "manual";
        case ActivitySource::Scheduler: return "scheduler";
        case ActivitySource::Safety: return "safety";
        case ActivitySource::Pid: return "pid";
        case ActivitySource::Boot: return "boot";
        default: return "unknown";
    }
}

static const char* activitySeverityName_(uint8_t severity)
{
    switch ((ActivitySeverity)severity) {
        case ActivitySeverity::Info: return "info";
        case ActivitySeverity::Success: return "success";
        case ActivitySeverity::Warning: return "warning";
        case ActivitySeverity::Alarm: return "alarm";
        default: return "info";
    }
}

static const char* activityRoleName_(uint8_t role)
{
    switch ((ActivityRole)role) {
        case ActivityRole::None: return "none";
        case ActivityRole::Filtration: return "filtration";
        case ActivityRole::Swg: return "swg";
        case ActivityRole::Robot: return "robot";
        case ActivityRole::Filling: return "filling";
        case ActivityRole::Ph: return "ph";
        case ActivityRole::Disinfection: return "disinfection";
        case ActivityRole::Heater: return "heater";
        default: return "unknown";
    }
}

static const char* activityActorKindName_(uint8_t kind)
{
    switch ((ActorKind)kind) {
        case ActorKind::System: return "system";
        case ActorKind::User: return "user";
        case ActorKind::Remote: return "remote";
        default: return "system";
    }
}

static const char* activityStateName_(uint8_t state)
{
    switch ((ActivityState)state) {
        case ActivityState::None: return "none";
        case ActivityState::RequestedOn: return "requested_on";
        case ActivityState::RequestedOff: return "requested_off";
        case ActivityState::On: return "on";
        case ActivityState::Off: return "off";
        default: return "unknown";
    }
}

struct ActivityJsonBufferWriter {
    ActivityJsonBufferWriter(char* output, size_t outputLen)
        : out(output), capacity(outputLen)
    {
        if (out && capacity > 0U) out[0] = '\0';
    }

    bool append(const char* text)
    {
        if (!ok || !text) return false;
        const size_t textLen = strlen(text);
        if (textLen >= remaining()) {
            ok = false;
            return false;
        }
        memcpy(out + length, text, textLen);
        length += textLen;
        out[length] = '\0';
        return true;
    }

    bool appendChar(char value)
    {
        if (!ok || remaining() <= 1U) {
            ok = false;
            return false;
        }
        out[length++] = value;
        out[length] = '\0';
        return true;
    }

    bool appendFormat(const char* format, ...)
    {
        if (!ok || !format || remaining() == 0U) {
            ok = false;
            return false;
        }
        va_list args;
        va_start(args, format);
        const int wrote = vsnprintf(out + length, remaining(), format, args);
        va_end(args);
        if (wrote < 0 || (size_t)wrote >= remaining()) {
            ok = false;
            return false;
        }
        length += (size_t)wrote;
        return true;
    }

    bool appendJsonString(const char* text)
    {
        if (!appendChar('"')) return false;
        if (text) {
            for (const char* p = text; *p != '\0' && ok; ++p) {
                switch (*p) {
                case '"': append("\\\""); break;
                case '\\': append("\\\\"); break;
                case '\b': append("\\b"); break;
                case '\f': append("\\f"); break;
                case '\n': append("\\n"); break;
                case '\r': append("\\r"); break;
                case '\t': append("\\t"); break;
                default:
                    appendChar(((uint8_t)*p < 0x20U) ? '?' : *p);
                    break;
                }
            }
        }
        return appendChar('"');
    }

    size_t remaining() const
    {
        return (out && length < capacity) ? (capacity - length) : 0U;
    }

    char* out = nullptr;
    size_t capacity = 0U;
    size_t length = 0U;
    bool ok = true;
};

struct ActivityLogChunkState {
    static constexpr size_t kPendingMax = 1024U;

    ~ActivityLogChunkState()
    {
        if (events) heap_caps_free(events);
        if (reservedBytes) releaseWebResponseBytes_(reservedBytes);
    }

    bool begin(const ActivityLogService* activityLog,
               const ActivityLogStats& statsSnapshot,
               uint16_t requestedOffset,
               uint16_t requestedLimit,
               bool descending)
    {
        stats = statsSnapshot;
        offset = requestedOffset;
        limit = requestedLimit;
        newestFirst = descending;

        if (!activityLog || !activityLog->readPage || stats.count == 0U ||
            offset >= stats.count || limit == 0U) {
            return true;
        }

        const uint16_t remaining = (uint16_t)(stats.count - offset);
        capacity = (limit < remaining) ? limit : remaining;
        const size_t bytes = (size_t)capacity * sizeof(ActivityEvent);
        if (!reserveWebResponseBytes_(bytes)) return false;
        reservedBytes = bytes;
        constexpr size_t kActivitySnapshotPsramReserve = 512U * 1024U;
        const size_t freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (freePsram < bytes || freePsram - bytes < kActivitySnapshotPsramReserve) return false;

        events = static_cast<ActivityEvent*>(
            heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (!events) {
            events = static_cast<ActivityEvent*>(
                heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
            );
        }
        if (!events) return false;

        const uint16_t readOffset =
            newestFirst ? (uint16_t)(stats.count - offset - capacity) : offset;
        count = activityLog->readPage(activityLog->ctx,
                                      readOffset,
                                      capacity,
                                      &ActivityLogChunkState::snapshotWriter,
                                      this);
        return true;
    }

    size_t fill(uint8_t* buffer, size_t maxLen)
    {
        if (!buffer || maxLen == 0U) return 0U;

        size_t written = 0U;
        while (written < maxLen) {
            if (pendingPos < pendingLen) {
                const size_t room = maxLen - written;
                const size_t left = pendingLen - pendingPos;
                const size_t copyLen = (left < room) ? left : room;
                memcpy(buffer + written, pending + pendingPos, copyLen);
                written += copyLen;
                pendingPos += copyLen;
                continue;
            }
            if (!prepareNext()) break;
        }
        return written;
    }

private:
    enum class Stage : uint8_t {
        Header,
        Events,
        Suffix,
        Done,
    };

    static bool snapshotWriter(void* ctx,
                               const ActivityEvent& event,
                               uint16_t,
                               uint16_t)
    {
        ActivityLogChunkState* self = static_cast<ActivityLogChunkState*>(ctx);
        if (!self || !self->events || self->count >= self->capacity) return false;
        self->events[self->count++] = event;
        return true;
    }

    bool prepareNext()
    {
        pendingLen = 0U;
        pendingPos = 0U;

        while (stage != Stage::Done) {
            if (stage == Stage::Header) {
                const bool complete =
                    count == 0U || ((uint32_t)offset + (uint32_t)count >= stats.count);
                const int32_t next = complete ? -1 : (int32_t)offset + (int32_t)count;
                ActivityJsonBufferWriter out(pending, sizeof(pending));
                out.appendFormat(
                    "{\"available\":%s,\"capacity\":%u,\"entries\":%u,\"dropped\":%lu,"
                    "\"persisted\":%lu,\"persist_dropped\":%lu,\"psram\":%s,\"spiffs\":%s,"
                    "\"offset\":%u,\"limit\":%u,\"count\":%u,\"next\":",
                    stats.capacity > 0U ? "true" : "false",
                    (unsigned)stats.capacity,
                    (unsigned)stats.count,
                    (unsigned long)stats.droppedCount,
                    (unsigned long)stats.persistedCount,
                    (unsigned long)stats.persistDropCount,
                    stats.psram ? "true" : "false",
                    stats.spiffs ? "true" : "false",
                    (unsigned)offset,
                    (unsigned)limit,
                    (unsigned)count);
                if (next < 0) out.append("null");
                else out.appendFormat("%ld", (long)next);
                out.appendFormat(",\"complete\":%s,\"order\":\"%s\",\"events\":[",
                                 complete ? "true" : "false",
                                 newestFirst ? "desc" : "asc");
                if (!out.ok) return false;
                pendingLen = out.length;
                stage = Stage::Events;
                return pendingLen > 0U;
            }

            if (stage == Stage::Events) {
                if (eventIndex < count) {
                    const uint16_t storedIndex =
                        newestFirst ? (uint16_t)(count - 1U - eventIndex) : eventIndex;
                    if (!formatEvent(events[storedIndex], eventIndex > 0U)) {
                        snprintf(pending, sizeof(pending), "%snull", eventIndex > 0U ? "," : "");
                        pendingLen = strlen(pending);
                    }
                    ++eventIndex;
                    return pendingLen > 0U;
                }
                stage = Stage::Suffix;
                continue;
            }

            if (stage == Stage::Suffix) {
                memcpy(pending, "]}", 3U);
                pendingLen = 2U;
                stage = Stage::Done;
                return true;
            }
        }
        return false;
    }

    bool formatEvent(const ActivityEvent& event, bool prependComma)
    {
        ActivityJsonBufferWriter out(pending, sizeof(pending));
        if (prependComma) out.appendChar(',');
        out.appendFormat(
            "{\"seq\":%lu,\"ts_ms\":%lu,\"epoch_s\":%lu,\"code\":%u,\"alarm_id\":%u,"
            "\"domain\":%u,\"source\":%u,\"severity\":%u,\"role\":%u,"
            "\"state\":%u,\"reason\":%u,\"slot\":%u",
            (unsigned long)event.seq,
            (unsigned long)event.ts_ms,
            (unsigned long)event.epoch_s,
            (unsigned)event.code,
            (unsigned)event.alarmId,
            (unsigned)event.domain,
            (unsigned)event.source,
            (unsigned)event.severity,
            (unsigned)event.role,
            (unsigned)event.state,
            (unsigned)event.reason,
            (unsigned)event.targetSlot);
        out.append(",\"actor_kind\":");
        out.appendJsonString(activityActorKindName_((uint8_t)event.actor.kind));
        out.append(",\"actor\":");
        out.appendJsonString(event.actor.username);
        out.append(",\"domain_name\":");
        out.appendJsonString(activityDomainName_(event.domain));
        out.append(",\"source_name\":");
        out.appendJsonString(activitySourceName_(event.source));
        out.append(",\"severity_name\":");
        out.appendJsonString(activitySeverityName_(event.severity));
        out.append(",\"role_name\":");
        out.appendJsonString(activityRoleName_(event.role));
        out.append(",\"state_name\":");
        out.appendJsonString(activityStateName_(event.state));
        out.append(",\"title\":");
        out.appendJsonString(event.title);
        out.append(",\"detail\":");
        out.appendJsonString(event.detail);
        out.append(",\"icon\":");
        out.appendJsonString(event.icon);
        out.appendChar('}');
        if (!out.ok) return false;
        pendingLen = out.length;
        return true;
    }

    ActivityLogStats stats{};
    ActivityEvent* events = nullptr;
    uint16_t capacity = 0U;
    uint16_t count = 0U;
    size_t reservedBytes = 0U;
    uint16_t offset = 0U;
    uint16_t limit = 0U;
    uint16_t eventIndex = 0U;
    bool newestFirst = false;
    Stage stage = Stage::Header;
    char pending[kPendingMax] = {0};
    size_t pendingLen = 0U;
    size_t pendingPos = 0U;
};

static void appendActivityModuleName_(char* out, size_t outLen, const char* moduleName)
{
    if (!out || outLen == 0U || !moduleName || moduleName[0] == '\0') return;
    const size_t used = strnlen(out, outLen);
    if (used >= outLen - 1U) return;

    size_t pos = used;
    if (pos > 0U) {
        if (pos + 2U >= outLen) return;
        out[pos++] = ',';
        out[pos++] = ' ';
    }

    for (const char* p = moduleName; *p != '\0' && pos + 1U < outLen; ++p) {
        const char c = *p;
        out[pos++] = (c == '"' || c == '\\' || c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
    }
    out[pos] = '\0';
}

static uint16_t summarizeConfigPatch_(const char* patchJson, char* modulesOut, size_t modulesOutLen)
{
    if (modulesOut && modulesOutLen > 0U) modulesOut[0] = '\0';
    if (!patchJson || patchJson[0] == '\0') return 0;

    DynamicJsonDocument doc(Limits::JsonConfigApplyBuf);
    const DeserializationError err = deserializeJson(doc, patchJson);
    if (err || !doc.is<JsonObjectConst>()) return 0;

    uint16_t fieldCount = 0;
    JsonObjectConst root = doc.as<JsonObjectConst>();
    for (JsonPairConst moduleKv : root) {
        const char* moduleName = moduleKv.key().c_str();
        JsonVariantConst moduleVar = moduleKv.value();
        if (!moduleVar.is<JsonObjectConst>()) continue;

        uint16_t moduleFieldCount = 0;
        JsonObjectConst moduleObj = moduleVar.as<JsonObjectConst>();
        for (JsonPairConst valueKv : moduleObj) {
            (void)valueKv;
            if (fieldCount < UINT16_MAX) ++fieldCount;
            if (moduleFieldCount < UINT16_MAX) ++moduleFieldCount;
        }
        if (moduleFieldCount > 0U) {
            appendActivityModuleName_(modulesOut, modulesOutLen, moduleName);
        }
    }
    return fieldCount;
}

const char* firmwareManifestCheckStateName_(FirmwareManifestCheckState state)
{
    switch (state) {
        case FirmwareManifestCheckState::Idle: return "idle";
        case FirmwareManifestCheckState::Queued: return "queued";
        case FirmwareManifestCheckState::Downloading: return "downloading";
        case FirmwareManifestCheckState::Ready: return "ready";
        case FirmwareManifestCheckState::Error: return "error";
        default: return "unknown";
    }
}

struct FirmwareManifestResponseChunkState {
    static constexpr size_t kPrefixReserve = 1280U;

    ~FirmwareManifestResponseChunkState()
    {
        if (data) heap_caps_free(data);
    }

    bool begin(const FirmwareUpdateService* service,
               const FirmwareManifestCheckSnapshot& snapshot)
    {
        if (!service || !service->copyManifestResult ||
            snapshot.state != FirmwareManifestCheckState::Ready ||
            snapshot.payloadLen == 0U) {
            return false;
        }

        char safeUrl[sizeof(snapshot.manifestUrl)] = {0};
        char current[48] = {0};
        char nextionModel[sizeof(snapshot.nextionDisplayModel)] = {0};
        char nextionCompatibility[sizeof(snapshot.nextionDisplayCompatibility)] = {0};
        char nextionPath[sizeof(snapshot.nextionArtifactPath)] = {0};
        char nextionVersion[sizeof(snapshot.nextionArtifactVersion)] = {0};
        char nextionUrl[sizeof(snapshot.nextionArtifactUrl)] = {0};
        snprintf(safeUrl, sizeof(safeUrl), "%s", snapshot.manifestUrl);
        snprintf(current, sizeof(current), "%s", FirmwareVersion::Full);
        snprintf(nextionModel, sizeof(nextionModel), "%s", snapshot.nextionDisplayModel);
        snprintf(nextionCompatibility, sizeof(nextionCompatibility), "%s", snapshot.nextionDisplayCompatibility);
        snprintf(nextionPath, sizeof(nextionPath), "%s", snapshot.nextionArtifactPath);
        snprintf(nextionVersion, sizeof(nextionVersion), "%s", snapshot.nextionArtifactVersion);
        snprintf(nextionUrl, sizeof(nextionUrl), "%s", snapshot.nextionArtifactUrl);
        sanitizeJsonString_(safeUrl);
        sanitizeJsonString_(current);
        sanitizeJsonString_(nextionModel);
        sanitizeJsonString_(nextionCompatibility);
        sanitizeJsonString_(nextionPath);
        sanitizeJsonString_(nextionVersion);
        sanitizeJsonString_(nextionUrl);

        capacity = kPrefixReserve + snapshot.payloadLen + 2U;
        data = static_cast<char*>(
            heap_caps_malloc(capacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (!data) return false;

        const int prefixWritten =
            snprintf(data,
                     kPrefixReserve,
                     "{\"ok\":true,\"request_id\":%lu,\"state\":\"ready\","
                     "\"manifest_url\":\"%s\",\"current\":{\"flowios3\":\"%s\","
                     "\"esp32s3\":\"%s\",\"waveshare\":\"%s\"},"
                     "\"nextion\":{\"display_detected\":%s,\"model\":\"%s\","
                     "\"compatibility\":\"%s\",\"artifact_selected\":%s,"
                     "\"artifact_path\":\"%s\",\"artifact_version\":\"%s\","
                     "\"artifact_url\":\"%s\",\"artifact_size\":%lu},\"manifest\":",
                     (unsigned long)snapshot.requestId,
                     safeUrl,
                     current,
                     current,
                     current,
                     snapshot.nextionDisplayDetected ? "true" : "false",
                     nextionModel,
                     nextionCompatibility,
                     snapshot.nextionArtifactSelected ? "true" : "false",
                     nextionPath,
                     nextionVersion,
                     nextionUrl,
                     (unsigned long)snapshot.nextionArtifactSize);
        if (prefixWritten <= 0 || (size_t)prefixWritten >= kPrefixReserve) return false;

        const size_t prefixLen = (size_t)prefixWritten;
        size_t copiedLen = 0U;
        if (!service->copyManifestResult(service->ctx,
                                         snapshot.requestId,
                                         data + prefixLen,
                                         capacity - prefixLen,
                                         &copiedLen) ||
            copiedLen != snapshot.payloadLen) {
            return false;
        }

        length = prefixLen + copiedLen;
        data[length++] = '}';
        data[length] = '\0';
        return true;
    }

    size_t fill(uint8_t* buffer, size_t maxLen)
    {
        if (!buffer || maxLen == 0U || !data || position >= length) return 0U;
        const size_t remaining = length - position;
        const size_t count = (remaining < maxLen) ? remaining : maxLen;
        memcpy(buffer, data + position, count);
        position += count;
        return count;
    }

    char* data = nullptr;
    size_t capacity = 0U;
    size_t length = 0U;
    size_t position = 0U;
};

const char* httpMethodName_(uint32_t method);
void addNoCacheHeaders_(AsyncWebServerResponse* response);

size_t tokenLenToSlash_(const char* s)
{
    size_t n = 0;
    if (!s) return 0;
    while (s[n] != '\0' && s[n] != '/') ++n;
    return n;
}

bool childTokenForPrefix_(const char* module,
                          const char* prefix,
                          size_t prefixLen,
                          const char*& childStart,
                          size_t& childLen,
                          bool& isExact)
{
    childStart = nullptr;
    childLen = 0;
    isExact = false;
    if (!module || module[0] == '\0') return false;

    if (prefixLen == 0) {
        childStart = module;
        childLen = tokenLenToSlash_(module);
        return childLen > 0;
    }

    if (strncmp(module, prefix, prefixLen) != 0) return false;
    const char sep = module[prefixLen];
    if (sep == '\0') {
        isExact = true;
        return false;
    }
    if (sep != '/') return false;

    childStart = module + prefixLen + 1;
    childLen = tokenLenToSlash_(childStart);
    return childLen > 0;
}

bool tokensEqual_(const char* a, size_t aLen, const char* b, size_t bLen)
{
    if (!a || !b) return false;
    if (aLen != bLen) return false;
    if (aLen == 0) return true;
    return strncmp(a, b, aLen) == 0;
}

struct HeapForensicSnapshot {
    uint32_t freeBytes = 0;
    uint32_t minFreeBytes = 0;
    uint32_t largestFreeBlock = 0;
};

struct SpiffsAssetForensicMeta {
    char assetName[24] = {0};
    uint32_t sizeBytes = 0;
    bool gzip = false;
};

HeapForensicSnapshot captureHeapForensicSnapshot_()
{
    HeapForensicSnapshot snap{};
    snap.freeBytes = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_8BIT);
    snap.minFreeBytes = (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_8BIT);
    snap.largestFreeBlock = (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
    return snap;
}

const char* pathBaseName_(const char* path)
{
    if (!path || path[0] == '\0') return "-";
    const char* slash = strrchr(path, '/');
    return (slash && slash[1] != '\0') ? (slash + 1) : path;
}

bool hasPathSuffix_(const char* path, const char* suffix)
{
    if (!path || !suffix) return false;
    const size_t pathLen = strlen(path);
    const size_t suffixLen = strlen(suffix);
    return pathLen >= suffixLen && strcmp(path + (pathLen - suffixLen), suffix) == 0;
}

bool isMinorWebAssetPath_(const char* path)
{
    return hasPathSuffix_(path, ".svg") || hasPathSuffix_(path, ".png") || hasPathSuffix_(path, ".ico");
}

bool isLightWebAssetPath_(const char* path)
{
    return path &&
           (strstr(path, "/webinterface/light.") != nullptr ||
            strstr(path, "/webinterface/prov.") != nullptr);
}

uint32_t fnv1a32_(const char* text)
{
    uint32_t h = 0x811C9DC5u;
    if (!text) return h;
    for (const unsigned char* p = (const unsigned char*)text; *p; ++p) {
        h ^= (uint32_t)(*p);
        h *= 0x01000193u;
    }
    return h;
}

bool tryAcquireAssetBuildSlot_()
{
    bool acquired = false;
    portENTER_CRITICAL(&gAssetBuildMux);
    if (gAssetBuildInFlight < kAssetBuildConcurrentLimit) {
        gAssetBuildInFlight = gAssetBuildInFlight + 1U;
        acquired = true;
    } else {
        gAssetBuildRejectCount = gAssetBuildRejectCount + 1U;
    }
    portEXIT_CRITICAL(&gAssetBuildMux);
    return acquired;
}

void releaseAssetBuildSlot_()
{
    portENTER_CRITICAL(&gAssetBuildMux);
    if (gAssetBuildInFlight > 0U) {
        gAssetBuildInFlight = gAssetBuildInFlight - 1U;
    }
    portEXIT_CRITICAL(&gAssetBuildMux);
}

void sendTinyBusyJson_(AsyncWebServerRequest* request, const char* reason)
{
    if (!request) return;
    uint32_t rejected = 0U;
    size_t reservedBytes = 0U;
    const uint32_t nowMs = millis();
    bool logRejection = false;
    portENTER_CRITICAL(&gWebResponseBudgetMux);
    rejected = ++gWebResponseRejectCount;
    reservedBytes = gWebResponseBytesReserved;
    if ((uint32_t)(nowMs - gWebResponseRejectLastLogMs) >= 2000U) {
        gWebResponseRejectLastLogMs = nowMs;
        logRejection = true;
    }
    portEXIT_CRITICAL(&gWebResponseBudgetMux);
    if (logRejection) {
        LOGW("web request refused count=%lu reason=%s psram=%lu web_reserved=%u",
             (unsigned long)rejected,
             reason ? reason : "busy",
             (unsigned long)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT),
             (unsigned)reservedBytes);
    }
    AsyncWebServerResponse* response =
        request->beginResponse(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"Busy\"}}");
    if (!response) {
        request->send(503, "text/plain", "Busy");
        return;
    }
    response->addHeader("Retry-After", "2");
    response->addHeader("X-Flow-Busy-Reason", reason ? reason : "busy");
    response->addHeader("Connection", "close");
    addNoCacheHeaders_(response);
    request->send(response);
}

bool shouldRejectAssetByFreeHeap_(const char* assetPath,
                                  uint32_t* freeBytesOut = nullptr,
                                  uint32_t* largestBytesOut = nullptr)
{
    const uint32_t freeInternal = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const uint32_t largestInternal =
        (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (freeBytesOut) *freeBytesOut = freeInternal;
    if (largestBytesOut) *largestBytesOut = largestInternal;
    const uint32_t minInternalFreeBytes = isLightWebAssetPath_(assetPath)
        ? kHeapGuardAssetInternalFreeBytesLight
        : isMinorWebAssetPath_(assetPath)
        ? kHeapGuardAssetInternalFreeBytesMinor
        : kHeapGuardAssetInternalFreeBytesMajor;
    const uint32_t minInternalLargestBytes = isLightWebAssetPath_(assetPath)
        ? kHeapGuardAssetInternalLargestBytesLight
        : isMinorWebAssetPath_(assetPath)
        ? kHeapGuardAssetInternalLargestBytesMinor
        : kHeapGuardAssetInternalLargestBytesMajor;
    return freeInternal < minInternalFreeBytes || largestInternal < minInternalLargestBytes;
}

void buildProvisioningApSsid_(char* out, size_t outLen)
{
    if (!out || outLen == 0U) return;
    const uint64_t chipId = ESP.getEfuseMac();
    const uint8_t b0 = (uint8_t)(chipId >> 16);
    const uint8_t b1 = (uint8_t)(chipId >> 8);
    const uint8_t b2 = (uint8_t)(chipId >> 0);
    snprintf(out, outLen, "flow.io-%s-%02X%02X%02X", FLOW_BUILD_PROFILE_NAME, b0, b1, b2);
}

bool isBlankText_(const char* text, size_t maxLen)
{
    if (!text) return true;
    const size_t len = strnlen(text, maxLen);
    if (len == 0U || len >= maxLen) return true;
    for (size_t i = 0; i < len; ++i) {
        if (!isspace((unsigned char)text[i])) return false;
    }
    return true;
}

void loadConfiguredDeviceName_(ConfigStore* cfgStore, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return;
    snprintf(out, outLen, "flowio");
    if (!cfgStore) return;

    char systemJson[128] = {0};
    if (!cfgStore->toJsonModule("system", systemJson, sizeof(systemJson), nullptr, false)) return;

    StaticJsonDocument<128> doc;
    if (deserializeJson(doc, systemJson) != DeserializationError::Ok || !doc.is<JsonObjectConst>()) return;

    const char* configured = doc.as<JsonObjectConst>()["devicename"] | "";
    if (isBlankText_(configured, outLen)) return;
    snprintf(out, outLen, "%s", configured);
}

bool isModuleFlagAndStringConfigured_(ConfigStore* cfgStore,
                                      const char* moduleName,
                                      const char* enabledKey,
                                      bool enabledDefault,
                                      const char* valueKey)
{
    if (!cfgStore || !moduleName || !enabledKey || !valueKey) return false;
    char moduleJson[512] = {0};
    if (!cfgStore->toJsonModule(moduleName, moduleJson, sizeof(moduleJson), nullptr, false)) return false;

    StaticJsonDocument<512> doc;
    const DeserializationError err = deserializeJson(doc, moduleJson);
    if (err || !doc.is<JsonObjectConst>()) return false;

    JsonObjectConst root = doc.as<JsonObjectConst>();
    const bool enabled = root[enabledKey] | enabledDefault;
    const char* value = root[valueKey] | "";
    return enabled && value && value[0] != '\0';
}

bool isProvisioningConfigured_(ConfigStore* cfgStore, bool requireMqtt)
{
    const bool wifiConfigured =
        isModuleFlagAndStringConfigured_(cfgStore, "wifi", "enabled", true, "ssid");
    if (!wifiConfigured) return false;
    if (!requireMqtt) return true;
    return isModuleFlagAndStringConfigured_(cfgStore, "mqtt", "enabled", false, "host");
}

void appendJsonFieldName_(Print& out, const char* key)
{
    out.print(",\"");
    out.print(key ? key : "");
    out.print("\":");
}

void appendJsonFieldValue_(Print& out, const char* key, JsonVariantConst value)
{
    appendJsonFieldName_(out, key);
    serializeJson(value, out);
}

bool dashboardSlotDegreeCUnit_(const char* unit);

void fillSpiffsAssetForensicMeta_(SpiffsAssetForensicMeta* out,
                                  const char* servedPath,
                                  uint32_t sizeBytes,
                                  bool gzip)
{
    if (!out) return;
    snprintf(out->assetName, sizeof(out->assetName), "%s", pathBaseName_(servedPath));
    out->sizeBytes = sizeBytes;
    out->gzip = gzip;
}

#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
void logHttpHeapForensic_(AsyncWebServerRequest* req,
                          const char* route,
                          uint32_t startUs,
                          const HeapForensicSnapshot& startHeap)
{
    const HeapForensicSnapshot endHeap = captureHeapForensicSnapshot_();
    const uint32_t elapsedUs = micros() - startUs;
    const long deltaFree = (long)endHeap.freeBytes - (long)startHeap.freeBytes;
    const uint32_t lowWaterDrop =
        (startHeap.minFreeBytes > endHeap.minFreeBytes) ? (startHeap.minFreeBytes - endHeap.minFreeBytes) : 0U;
    const char* method = req ? httpMethodName_(req->method()) : "?";
    LOGW("HTTPfx %s %s us=%lu f0=%lu f1=%lu df=%ld m1=%lu lo=%lu",
         method,
         route ? route : "?",
         (unsigned long)elapsedUs,
         (unsigned long)startHeap.freeBytes,
         (unsigned long)endHeap.freeBytes,
         deltaFree,
         (unsigned long)endHeap.minFreeBytes,
         (unsigned long)lowWaterDrop);
}

void logSpiffsAssetHeapForensic_(const char* stage,
                                 const SpiffsAssetForensicMeta& meta,
                                 uint32_t startUs,
                                 const HeapForensicSnapshot& startHeap)
{
    const HeapForensicSnapshot endHeap = captureHeapForensicSnapshot_();
    const uint32_t elapsedUs = micros() - startUs;
    const long deltaFree = (long)endHeap.freeBytes - (long)startHeap.freeBytes;
    const uint32_t lowWaterDrop =
        (startHeap.minFreeBytes > endHeap.minFreeBytes) ? (startHeap.minFreeBytes - endHeap.minFreeBytes) : 0U;
    LOGW("ASfx %s %s u=%lu f0=%lu f1=%lu d=%ld m=%lu l=%lu s=%lu z=%u",
         stage ? stage : "?",
         meta.assetName[0] ? meta.assetName : "-",
         (unsigned long)elapsedUs,
         (unsigned long)startHeap.freeBytes,
         (unsigned long)endHeap.freeBytes,
         deltaFree,
         (unsigned long)endHeap.minFreeBytes,
         (unsigned long)lowWaterDrop,
         (unsigned long)meta.sizeBytes,
         meta.gzip ? 1U : 0U);
}
#endif

uint32_t webAssetFingerprintFile_(uint32_t hash, const char* path)
{
    if (!path || path[0] == '\0' || !SPIFFS.exists(path)) {
        return hash ^ 0x9E3779B9UL;
    }

    File file = SPIFFS.open(path, FILE_READ);
    if (!file) {
        return hash ^ 0x85EBCA6BUL;
    }

    hash ^= (uint32_t)file.size();
    hash *= 16777619UL;

    uint8_t buffer[128];
    while (file.available()) {
        const size_t got = file.read(buffer, sizeof(buffer));
        for (size_t i = 0; i < got; ++i) {
            hash ^= (uint32_t)buffer[i];
            hash *= 16777619UL;
        }
    }
    return hash;
}

// Fingerprint of the web assets, written into the filesystem image by
// scripts/prepare_spiffs_data.py so the ESP32 does not re-read every asset.
bool readBuildWebAssetFingerprint_(char* out, size_t outLen)
{
    if (!out || outLen < 9U || !SPIFFS.exists("/webinterface/version.txt")) return false;
    File file = SPIFFS.open("/webinterface/version.txt", FILE_READ);
    if (!file) return false;
    const size_t got = file.readBytes(out, 8U);
    file.close();
    out[got] = '\0';
    if (got != 8U) return false;
    for (size_t i = 0; i < got; ++i) {
        const char c = out[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) return false;
    }
    return true;
}

const char* webAssetVersion_()
{
    static char version[64] = {0};
    if (version[0] != '\0') return version;

    char fingerprint[9] = {0};
    if (!readBuildWebAssetFingerprint_(fingerprint, sizeof(fingerprint))) {
        // Filesystem images built before version.txt: hash the assets.
        uint32_t hash = 2166136261UL;
        hash = webAssetFingerprintFile_(hash, "/webinterface/app-core.js.gz");
        hash = webAssetFingerprintFile_(hash, "/webinterface/app-core.css.gz");
        hash = webAssetFingerprintFile_(hash, "/webinterface/sh.html.gz");
        hash = webAssetFingerprintFile_(hash, "/webinterface/app.js.gz");
        hash = webAssetFingerprintFile_(hash, "/webinterface/modbus.js.gz");
        hash = webAssetFingerprintFile_(hash, "/wc/i.j.gz");
        snprintf(fingerprint, sizeof(fingerprint), "%08lx", (unsigned long)hash);
    }
    snprintf(version, sizeof(version), "%s-%s", FirmwareVersion::BuildRef, fingerprint);
    return version;
}

void addNoCacheHeaders_(AsyncWebServerResponse* response)
{
    if (!response) return;
    response->addHeader("Cache-Control", "no-cache, no-store, must-revalidate");
    response->addHeader("Pragma", "no-cache");
    response->addHeader("Expires", "0");
}

void addVersionedAssetCacheHeaders_(AsyncWebServerResponse* response)
{
    if (!response) return;
    response->addHeader("Cache-Control", "public, max-age=31536000, immutable");
}

bool isCurrentWebAssetVersionRequest_(AsyncWebServerRequest* request)
{
    if (!request || !request->hasParam("v")) return false;
    const AsyncWebParameter* versionParam = request->getParam("v");
    if (!versionParam) return false;
    const char* currentVersion = webAssetVersion_();
    if (!currentVersion || currentVersion[0] == '\0') return false;
    const String& requestedVersion = versionParam->value();
    return requestedVersion.length() == strlen(currentVersion) &&
           strcmp(requestedVersion.c_str(), currentVersion) == 0;
}

void addCacheAwareAssetHeaders_(AsyncWebServerRequest* request, AsyncWebServerResponse* response)
{
    if (!request || !response) return;
    if (isCurrentWebAssetVersionRequest_(request)) {
        addVersionedAssetCacheHeaders_(response);
    } else {
        addNoCacheHeaders_(response);
    }
}

int flowCfgApplyHttpStatus_(const char* ackJson)
{
    if (!ackJson || ackJson[0] == '\0') return 500;
    if (strstr(ackJson, "\"code\":\"BadCfgJson\"")) return 400;
    if (strstr(ackJson, "\"code\":\"ArgsTooLarge\"") || strstr(ackJson, "\"code\":\"CfgTruncated\"")) return 413;
    if (strstr(ackJson, "\"code\":\"NotReady\"")) return 503;
    if (strstr(ackJson, "\"code\":\"CfgApplyFailed\"")) return 409;
    if (strstr(ackJson, "\"code\":\"IoError\"")) return 502;
    if (strstr(ackJson, "\"code\":\"Failed\"")) return 502;
    return 500;
}

bool parseFlowStatusDomainParam_(const char* raw, FlowStatusDomain& domainOut)
{
    if (!raw || raw[0] == '\0') return false;
    if (strcasecmp(raw, "system") == 0) {
        domainOut = FlowStatusDomain::System;
        return true;
    }
    if (strcasecmp(raw, "wifi") == 0) {
        domainOut = FlowStatusDomain::Wifi;
        return true;
    }
    if (strcasecmp(raw, "mqtt") == 0) {
        domainOut = FlowStatusDomain::Mqtt;
        return true;
    }
    if (strcasecmp(raw, "i2c") == 0) {
        domainOut = FlowStatusDomain::I2c;
        return true;
    }
    if (strcasecmp(raw, "pool") == 0) {
        domainOut = FlowStatusDomain::Pool;
        return true;
    }
    return false;
}

const char* httpMethodName_(uint32_t method)
{
    switch (method) {
    case HTTP_GET: return "GET";
    case HTTP_POST: return "POST";
    case HTTP_PUT: return "PUT";
    case HTTP_PATCH: return "PATCH";
    case HTTP_DELETE: return "DELETE";
    case HTTP_OPTIONS: return "OPTIONS";
    default: return "OTHER";
    }
}

const char* runtimeUiWireTypeName_(RuntimeUiWireType type)
{
    switch (type) {
    case RuntimeUiWireType::NotFound: return "not_found";
    case RuntimeUiWireType::Unavailable: return "unavailable";
    case RuntimeUiWireType::Bool: return "bool";
    case RuntimeUiWireType::Int32: return "int32";
    case RuntimeUiWireType::UInt32: return "uint32";
    case RuntimeUiWireType::Float32: return "float";
    case RuntimeUiWireType::Float64: return "double";
    case RuntimeUiWireType::Enum: return "enum";
    case RuntimeUiWireType::String: return "string";
    default: return "unknown";
    }
}

constexpr size_t kMaxRuntimeHttpIds = 48U;

void printRuntimeValuePrefix_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, const char* type, const char* unit,
                              int8_t precision = VALUE_PRECISION_NONE,
                              const ValueMetadata* displayMetadata = nullptr)
{
    if (!firstValue) out.print(',');
    firstValue = false;
    out.print("{\"id\":");
    out.print((unsigned)id);
    out.print(",\"key\":");
    printJsonEscaped_(out, key);
    out.print(",\"type\":");
    printJsonEscaped_(out, type);
    if (unit && unit[0] != '\0') {
        out.print(",\"unit\":");
        printJsonEscaped_(out, unit);
    }
    if (precision >= 0) {
        out.print(",\"precision\":");
        out.print((int)precision);
    }
    if (displayMetadata) {
        out.print(",\"has_display_range\":");
        out.print(displayMetadata->hasDisplayRange ? "true" : "false");
        if (displayMetadata->hasDisplayRange) {
            out.print(",\"display_min\":"); out.print(displayMetadata->displayMin, 8);
            out.print(",\"display_max\":"); out.print(displayMetadata->displayMax, 8);
        }
    }
}

void printRuntimeBool_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, bool value)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "bool", nullptr);
    out.print(",\"value\":");
    out.print(value ? "true" : "false");
    out.print('}');
}

void printRuntimeI32_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, int32_t value, const char* unit = nullptr)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "int32", unit);
    out.print(",\"value\":");
    out.print((int32_t)value);
    out.print('}');
}

void printRuntimeU32_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, uint32_t value, const char* unit = nullptr)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "uint32", unit);
    out.print(",\"value\":");
    out.print((unsigned long)value);
    out.print('}');
}

void printRuntimeF32_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, float value, const char* unit = nullptr,
                      int8_t precision = VALUE_PRECISION_NONE)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "float", unit, precision);
    out.print(",\"value\":");
    out.print(value, precision >= 0 ? (int)precision : 3);
    out.print('}');
}

void printRuntimeString_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, const char* value)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "string", nullptr);
    out.print(",\"value\":");
    printJsonEscaped_(out, value ? value : "");
    out.print('}');
}

void printRuntimeUnavailable_(Print& out, bool& firstValue, RuntimeUiId id, const char* key, const char* type)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, type, nullptr);
    out.print(",\"status\":\"unavailable\"}");
}

// Emits a boolean runtime value with the elapsed time (ms) since the value
// last changed, so clients can render "since xxh xxmn" without tracking state.
void printRuntimeBoolWithSince_(Print& out,
                                bool& firstValue,
                                RuntimeUiId id,
                                const char* key,
                                bool value,
                                bool hasSince,
                                uint32_t sinceMs,
                                const ActuatorControlState* control = nullptr)
{
    printRuntimeValuePrefix_(out, firstValue, id, key, "bool", nullptr);
    out.print(",\"value\":");
    out.print(value ? "true" : "false");
    if (hasSince) {
        out.print(",\"since_ms\":");
        out.print((unsigned long)sinceMs);
    }
    if (control) {
        out.print(",\"control\":");
        StaticJsonDocument<512> doc;
        writeActuatorControlJson(doc, *control);
        serializeJson(doc, out);
    }
    out.print('}');
}

void waveshareLoadMqttServer_(ConfigStore* cfgStore, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return;
    out[0] = '\0';
    if (!cfgStore) return;

    char moduleJson[320] = {0};
    bool truncated = false;
    if (!cfgStore->toJsonModule("mqtt", moduleJson, sizeof(moduleJson), &truncated, true)) return;

    StaticJsonDocument<384> doc;
    if (deserializeJson(doc, moduleJson)) return;
    JsonObjectConst root = doc.as<JsonObjectConst>();
    if (root.isNull()) return;

    const char* host = root["host"] | "";
    const int32_t port = root["port"] | 0;
    if (!host || host[0] == '\0') return;
    if (port > 0) {
        snprintf(out, outLen, "%s:%ld", host, (long)port);
    } else {
        snprintf(out, outLen, "%s", host);
    }
}

void waveshareLoadAlarmMasks_(const AlarmService* alarmSvc,
                             uint32_t& activeMask,
                             uint32_t& resettableMask,
                             uint32_t& conditionMask)
{
    activeMask = 0U;
    resettableMask = 0U;
    conditionMask = 0U;
    if (!alarmSvc || !alarmSvc->listIds || !alarmSvc->buildAlarmState) return;

    AlarmId ids[Limits::Alarm::MaxAlarms] = {};
    const uint8_t count = alarmSvc->listIds(alarmSvc->ctx, ids, (uint8_t)Limits::Alarm::MaxAlarms);
    for (uint8_t i = 0; i < count; ++i) {
        char stateJson[144] = {0};
        if (!alarmSvc->buildAlarmState(alarmSvc->ctx, ids[i], stateJson, sizeof(stateJson))) continue;

        StaticJsonDocument<192> doc;
        if (deserializeJson(doc, stateJson)) continue;
        const uint8_t slot = doc["slot"] | 255U;
        if (slot >= 32U) continue;
        const uint32_t bit = (1UL << slot);

        const uint8_t active = doc["a"] | 0U;
        const uint8_t resettable = doc["r"] | 0U;
        const uint8_t cond = doc["c"] | 0U;
        if (active != 0U) activeMask |= bit;
        if (resettable != 0U) resettableMask |= bit;
        if (cond == 1U) conditionMask |= bit;
    }
}

struct WaveshareRuntimeContext {
    bool poolModeLoaded = false;
    bool poolModeAvailable = false;
    PoolOperatingConfiguration poolConfiguration{};
    bool mqttServerLoaded = false;
    char mqttServer[96] = {0};
    bool alarmMasksLoaded = false;
    uint32_t alarmActiveMask = 0U;
    uint32_t alarmResettableMask = 0U;
    uint32_t alarmConditionMask = 0U;
    bool systemStatsLoaded = false;
    SystemStatsSnapshot systemStats{};
};

void waveshareEnsurePoolMode_(WaveshareRuntimeContext& ctx, const PoolConfigurationService* service)
{
    if (ctx.poolModeLoaded) return;
    ctx.poolModeLoaded = true;
    ctx.poolModeAvailable = service && service->getOperatingConfiguration &&
        service->getOperatingConfiguration(service->ctx, &ctx.poolConfiguration);
}

void waveshareEnsureMqttServer_(WaveshareRuntimeContext& ctx, ConfigStore* cfgStore)
{
    if (ctx.mqttServerLoaded) return;
    ctx.mqttServerLoaded = true;
    waveshareLoadMqttServer_(cfgStore, ctx.mqttServer, sizeof(ctx.mqttServer));
}

void waveshareEnsureAlarmMasks_(WaveshareRuntimeContext& ctx, const AlarmService* alarmSvc)
{
    if (ctx.alarmMasksLoaded) return;
    ctx.alarmMasksLoaded = true;
    waveshareLoadAlarmMasks_(alarmSvc, ctx.alarmActiveMask, ctx.alarmResettableMask, ctx.alarmConditionMask);
}

void waveshareEnsureSystemStats_(WaveshareRuntimeContext& ctx)
{
    if (ctx.systemStatsLoaded) return;
    ctx.systemStatsLoaded = true;
    SystemStats::collect(ctx.systemStats);
}

void wavesharePrintUnavailableByManifestType_(Print& out, bool& firstValue, RuntimeUiId id)
{
    const RuntimeUiManifestItem* item = findRuntimeUiManifestItem(id);
    printRuntimeUnavailable_(out, firstValue, id, item ? item->key : "", item ? item->type : "unknown");
}

IoId waveshareConfiguredWaterTemperatureInput_(const PoolConfigurationService* poolCfgSvc);

bool appendWaveshareLocalRuntimeValue_(Print& out,
                                      DataStore* dataStore,
                                      ConfigStore* cfgStore,
                                      const AlarmService* alarmSvc,
                                      const PoolConfigurationService* poolCfgSvc,
                                      RuntimeUiId id,
                                      bool& firstValue,
                                      WaveshareRuntimeContext& ctx)
{
    if (!dataStore) {
        wavesharePrintUnavailableByManifestType_(out, firstValue, id);
        return true;
    }

    if (runtimeDataValueId(id) != VALUE_INVALID) {
        ValueSnapshot value{}; ValueMetadata metadata{};
        const auto* item = findRuntimeUiManifestItem(id);
        // pool.water_temp is a semantic measurement: its configured I/O input
        // can differ from the legacy manifest mapping to analog a04.
        ValueId sourceId = runtimeDataValueId(id);
        if (id == 2201U) {
            const IoId selected = waveshareConfiguredWaterTemperatureInput_(poolCfgSvc);
            if (selected >= IO_ID_AI_BASE && selected < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints))
                sourceId = ValueIds::Analog + uint8_t(selected - IO_ID_AI_BASE);
        }
        if (!readAvailableDataValue(dataStore->values, sourceId, value, metadata) ||
            !metadata.usable) {
            wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            return true;
        }
        const bool integer64 = metadata.type == ValueType::UInt64;
        char number[40];
        if (integer64) snprintf(number, sizeof(number), "%llu", (unsigned long long)value.value.u64);
        else if (!formatValueNumber(number, sizeof(number), valueAsDouble(metadata.type, value.value), metadata.precision)) return false;
        printRuntimeValuePrefix_(out, firstValue, id, item->key, integer64 ? "string" : "double", metadata.displayUnit,
                                 metadata.precision, &metadata);
        out.print(",\"value\":");
        if (integer64) printJsonEscaped_(out, number); else out.print(number);
        out.print('}');
        return true;
    }

    switch (id) {
        case 901:
            waveshareEnsureAlarmMasks_(ctx, alarmSvc);
            printRuntimeU32_(out, firstValue, id, "alarms.active_mask", ctx.alarmActiveMask);
            return true;
        case 902:
            waveshareEnsureAlarmMasks_(ctx, alarmSvc);
            printRuntimeU32_(out, firstValue, id, "alarms.resettable_mask", ctx.alarmResettableMask);
            return true;
        case 903:
            waveshareEnsureAlarmMasks_(ctx, alarmSvc);
            printRuntimeU32_(out, firstValue, id, "alarms.condition_mask", ctx.alarmConditionMask);
            return true;
        case 2401: {
            waveshareEnsurePoolMode_(ctx, poolCfgSvc);
            if (!ctx.poolModeAvailable) {
                wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            } else {
                printRuntimeValuePrefix_(out, firstValue, id, "pool.operating_mode", "enum", nullptr);
                out.print(",\"value\":");
                out.print(unsigned(ctx.poolConfiguration.operatingMode));
                if (ctx.poolConfiguration.modeSinceValid) {
                    out.print(",\"since_ms\":");
                    out.print((unsigned long)ctx.poolConfiguration.modeSinceMs);
                }
                out.print('}');
            }
            return true;
        }
        case 2305:
            printRuntimeU32_(out, firstValue, id, "pool.device_count", poolDeviceRuntimeCount(*dataStore));
            return true;
        case 2301:
        case 2302:
        case 2303:
        case 2304:
        case 2306:
        case 2307:
        case 2308:
        case 2309: {
            uint8_t slot = PoolIds::DeviceFiltrationPump;
            const char* key = "pool.filtration_on";
            if (id == 2302) {
                slot = PoolIds::DevicePhPump;
                key = "pool.ph_pump_on";
            } else if (id == 2303) {
                slot = PoolIds::DeviceChlorinePump;
                key = "pool.chlorine_pump_on";
            } else if (id == 2304) {
                slot = PoolIds::DeviceRobot;
                key = "pool.robot_on";
            } else if (id == 2306) {
                slot = PoolIds::DeviceFillPump;
                key = "pool.fill_pump_on";
            } else if (id == 2307) {
                slot = PoolIds::DeviceChlorineGenerator;
                key = "pool.chlorine_generator_on";
            } else if (id == 2308) {
                slot = PoolIds::DeviceLights;
                key = "pool.lights_on";
            } else if (id == 2309) {
                slot = PoolIds::DeviceWaterHeater;
                key = "pool.heater_on";
            }

            PoolDeviceRuntimeStateEntry state{};
            if (!poolDeviceRuntimeState(*dataStore, slot, state)) {
                wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            } else {
                const uint32_t sinceMs = (uint32_t)(millis() - state.actualOnSinceMs);
                printRuntimeBoolWithSince_(out, firstValue, id, key, state.actualOn, true, sinceMs, &state.control);
            }
            return true;
        }
        case 2101:
            printRuntimeBool_(out, firstValue, id, "mqtt.ready", mqttReady(*dataStore));
            return true;
        case 2102:
            waveshareEnsureMqttServer_(ctx, cfgStore);
            if (ctx.mqttServer[0] == '\0') {
                wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            } else {
                printRuntimeString_(out, firstValue, id, "mqtt.server", ctx.mqttServer);
            }
            return true;
        case 2103:
            printRuntimeU32_(out, firstValue, id, "mqtt.rx_drop", mqttRxDrop(*dataStore));
            return true;
        case 2104:
            printRuntimeU32_(out, firstValue, id, "mqtt.parse_fail", mqttParseFail(*dataStore));
            return true;
        case 2105:
            printRuntimeU32_(out, firstValue, id, "mqtt.handler_fail", mqttHandlerFail(*dataStore));
            return true;
        case 2106:
            printRuntimeU32_(out, firstValue, id, "mqtt.oversize_drop", mqttOversizeDrop(*dataStore));
            return true;
        case 2201:
        case 2202:
        case 2203:
        case 2204:
        case 2206: {
            const IoId waterTemperatureIoId = waveshareConfiguredWaterTemperatureInput_(poolCfgSvc);
            uint8_t runtimeIndex = waterTemperatureIoId >= IO_ID_AI_BASE &&
                waterTemperatureIoId < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints)
                ? uint8_t(waterTemperatureIoId - IO_ID_AI_BASE) : 4U;
            const char* key = "pool.water_temp";
            if (id == 2202) {
                runtimeIndex = 5;
                key = "pool.air_temp";
            } else if (id == 2203) {
                runtimeIndex = 1;
                key = "pool.ph";
            } else if (id == 2204) {
                runtimeIndex = 0;
                key = "pool.orp";
            } else if (id == 2206) {
                runtimeIndex = 2;
                key = "pool.psi";
            }

            const char* unit = nullptr;
            ValueSnapshot source{};
            ValueMetadata metadata{};
            if (dataStore->values.read(ValueIds::Analog + runtimeIndex, source, &metadata) &&
                metadata.displayUnit[0] != '\0') {
                unit = metadata.displayUnit;
            }

            float value = 0.0f;
            if (!ioEndpointFloat(*dataStore, runtimeIndex, value)) {
                wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            } else {
                printRuntimeF32_(out, firstValue, id, key, value, unit);
            }
            return true;
        }
        case 2205: {
            const uint8_t runtimeIndex = 20;
            float value = 0.0f;
            if (ioEndpointFloat(*dataStore, runtimeIndex, value)) {
                printRuntimeF32_(out, firstValue, id, "pool.water_counter", value);
                return true;
            }
            int32_t counterInt = 0;
            if (ioEndpointInt(*dataStore, runtimeIndex, counterInt)) {
                printRuntimeF32_(out, firstValue, id, "pool.water_counter", (float)counterInt);
                return true;
            }
            wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            return true;
        }
        case 2207:
        case 2208:
        case 2209:
        case 2210:
        case 2211:
        case 2212:
        case 2213:
        case 2214:
            wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            return true;
        case 1801:
            printRuntimeString_(out, firstValue, id, "system.firmware", FirmwareVersion::Full);
            return true;
        case 1802:
            waveshareEnsureSystemStats_(ctx);
            printRuntimeU32_(out, firstValue, id, "system.uptime_ms", (uint32_t)ctx.systemStats.uptimeMs, "ms");
            return true;
        case 1803:
            waveshareEnsureSystemStats_(ctx);
            printRuntimeU32_(out, firstValue, id, "system.heap_free", ctx.systemStats.heap.freeBytes, "B");
            return true;
        case 1804:
            waveshareEnsureSystemStats_(ctx);
            printRuntimeU32_(out, firstValue, id, "system.heap_min_free", ctx.systemStats.heap.minFreeBytes, "B");
            return true;
        case 1301:
            printRuntimeBool_(out, firstValue, id, "time.ready", timeReady(*dataStore) || timeSource(*dataStore) != TimeSource::None);
            return true;
        case 1302:
            printRuntimeString_(out, firstValue, id, "time.source", timeSourceText(*dataStore));
            return true;
        case 1303:
            printRuntimeString_(out, firstValue, id, "time.quality", timeQualityText(*dataStore));
            return true;
        case 1001:
            printRuntimeBool_(out, firstValue, id, "wifi.ready", networkReady(*dataStore));
            return true;
        case 1002: {
            const IpV4 ip = networkIp(*dataStore);
            char ipText[16] = {0};
            snprintf(ipText, sizeof(ipText), "%u.%u.%u.%u", (unsigned)ip.b[0], (unsigned)ip.b[1], (unsigned)ip.b[2], (unsigned)ip.b[3]);
            printRuntimeString_(out, firstValue, id, "wifi.ip", ipText);
            return true;
        }
        case 1003:
            if (!WiFi.isConnected()) {
                wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            } else {
                printRuntimeI32_(out, firstValue, id, "wifi.rssi", (int32_t)WiFi.RSSI(), "dBm");
            }
            return true;
        case 1004:
            printRuntimeString_(out, firstValue, id, "network.type", (networkReady(*dataStore) && !WiFi.isConnected()) ? "ethernet" : "wifi");
            return true;
        default:
            wavesharePrintUnavailableByManifestType_(out, firstValue, id);
            return true;
    }
}

void sendWaveshareLocalRuntimeValuesResponse_(AsyncWebServerRequest* request,
                                             DataStore* dataStore,
                                             ConfigStore* cfgStore,
                                             const AlarmService* alarmSvc,
                                             const PoolConfigurationService* poolCfgSvc,
                                             const RuntimeUiId* ids,
                                             size_t idCount)
{
    if (!request || !dataStore) {
        if (request) request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.values.local\"}}");
        return;
    }
    if (!ids || idCount == 0U) {
        request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"runtime.values.ids\"}}");
        return;
    }

    WaveshareRuntimeContext ctx{};
    AsyncResponseStream* response = request->beginResponseStream("application/json");
    addNoCacheHeaders_(response);
    response->print("{\"ok\":true,\"values\":[");
    bool firstValue = true;
    for (size_t i = 0U; i < idCount; ++i) {
        (void)appendWaveshareLocalRuntimeValue_(*response, dataStore, cfgStore, alarmSvc, poolCfgSvc, ids[i], firstValue, ctx);
    }
    response->print("]}");
    request->send(response);
}

bool waveshareBuildStatusDomainJson_(FlowStatusDomain domain,
                                    DataStore* dataStore,
                                    ConfigStore* cfgStore,
                                    const AlarmService* alarmSvc,
                                    const PoolConfigurationService* poolCfgSvc,
                                    char* out,
                                    size_t outLen)
{
    if (!out || outLen == 0U) return false;
    out[0] = '\0';

    WaveshareRuntimeContext ctx{};
    StaticJsonDocument<768> doc;
    doc["ok"] = true;

    if (domain == FlowStatusDomain::System) {
        char deviceName[48] = {0};
        loadConfiguredDeviceName_(cfgStore, deviceName, sizeof(deviceName));
        waveshareEnsureSystemStats_(ctx);
        doc["devicename"] = deviceName;
        doc["fw"] = FirmwareVersion::Full;
        doc["upms"] = (uint64_t)ctx.systemStats.uptimeMs64;
        JsonObject time = doc.createNestedObject("time");
        time["rdy"] = dataStore ? (timeReady(*dataStore) || timeSource(*dataStore) != TimeSource::None) : false;
        time["src"] = dataStore ? timeSourceText(*dataStore) : "none";
        time["src_id"] = dataStore ? (uint8_t)timeSource(*dataStore) : 0U;
        time["qlt"] = dataStore ? timeQualityText(*dataStore) : "invalid";
        time["qlt_id"] = dataStore ? (uint8_t)timeQuality(*dataStore) : 0U;
        time["last_ntp"] = dataStore ? (uint32_t)timeLastNtpSyncUtc(*dataStore) : 0U;
        time["last_rtc"] = dataStore ? (uint32_t)timeLastRtcSyncUtc(*dataStore) : 0U;
        JsonObject heap = doc.createNestedObject("heap");
        heap["free"] = ctx.systemStats.heap.freeBytes;
        heap["min_free"] = ctx.systemStats.heap.minFreeBytes;
        heap["larg"] = ctx.systemStats.heap.largestFreeBlock;
        heap["frag"] = ctx.systemStats.heap.fragPercent;
        heap["internal_free"] = ctx.systemStats.heap.internalFreeBytes;
        heap["internal_min"] = ctx.systemStats.heap.internalMinFreeBytes;
        heap["internal_larg"] = ctx.systemStats.heap.internalLargestFreeBlock;
        heap["internal_frag"] = ctx.systemStats.heap.internalFragPercent;
        return serializeJson(doc, out, outLen) > 0U;
    }

    if (domain == FlowStatusDomain::Wifi) {
        JsonObject wifi = doc.createNestedObject("wifi");
        const bool wifiUp = dataStore ? networkReady(*dataStore) : false;
        const bool wifiConnected = WiFi.isConnected();
        const bool ethernetActive = wifiUp && !wifiConnected;
        wifi["rdy"] = wifiUp;
        wifi["typ"] = ethernetActive ? "ethernet" : "wifi";
        IpV4 ip = dataStore ? networkIp(*dataStore) : IpV4{{0, 0, 0, 0}};
        char ipText[20] = {0};
        snprintf(ipText, sizeof(ipText), "%u.%u.%u.%u", (unsigned)ip.b[0], (unsigned)ip.b[1], (unsigned)ip.b[2], (unsigned)ip.b[3]);
        wifi["ip"] = ipText;
        uint8_t mac[6] = {0};
        if (ethernetActive) {
            ETH.macAddress(mac);
        } else {
            WiFi.macAddress(mac);
        }
        char macText[18] = {0};
        snprintf(macText, sizeof(macText), "%02X:%02X:%02X:%02X:%02X:%02X",
                 (unsigned)mac[0], (unsigned)mac[1], (unsigned)mac[2],
                 (unsigned)mac[3], (unsigned)mac[4], (unsigned)mac[5]);
        wifi["mac"] = macText;
        if (wifiUp && wifiConnected) {
            wifi["rssi"] = (int32_t)WiFi.RSSI();
            wifi["hrss"] = true;
        } else {
            wifi["rssi"] = 0;
            wifi["hrss"] = false;
        }
        return serializeJson(doc, out, outLen) > 0U;
    }

    if (domain == FlowStatusDomain::Mqtt) {
        JsonObject mqtt = doc.createNestedObject("mqtt");
        mqtt["rdy"] = dataStore ? mqttReady(*dataStore) : false;
        waveshareEnsureMqttServer_(ctx, cfgStore);
        mqtt["srv"] = ctx.mqttServer;
        mqtt["rxdrp"] = dataStore ? mqttRxDrop(*dataStore) : 0U;
        mqtt["prsf"] = dataStore ? mqttParseFail(*dataStore) : 0U;
        mqtt["hndf"] = dataStore ? mqttHandlerFail(*dataStore) : 0U;
        mqtt["ovr"] = dataStore ? mqttOversizeDrop(*dataStore) : 0U;
        return serializeJson(doc, out, outLen) > 0U;
    }

    if (domain == FlowStatusDomain::Pool) {
        JsonObject pool = doc.createNestedObject("pool");
        waveshareEnsurePoolMode_(ctx, poolCfgSvc);
        const auto& config = ctx.poolConfiguration;
        pool["has"] = ctx.poolModeAvailable;
        pool["mode"] = uint8_t(config.operatingMode);
        // Legacy display status bits are derived, read-only projections.
        pool["auto"] = config.filtrationAutoMode;
        pool["wint"] = poolFrostProtection(config.operatingMode);
        pool["pha"] = config.phAutoMode;
        pool["ora"] = config.orpAutoMode;

        auto setFloat = [&](const char* key, uint8_t runtimeIndex, uint8_t decimals) {
            float value = 0.0f;
            if (!dataStore || !ioEndpointFloat(*dataStore, runtimeIndex, value)) {
                pool[key] = nullptr;
                return;
            }
            const float scale = (decimals == 2U) ? 100.0f : (decimals == 1U ? 10.0f : 1.0f);
            const float rounded = (decimals == 0U) ? roundf(value) : (roundf(value * scale) / scale);
            pool[key] = rounded;
        };
        setFloat("wat", 4, 1U);
        setFloat("air", 5, 1U);
        setFloat("ph", 1, 2U);
        setFloat("orp", 0, 0U);

        auto setDevice = [&](const char* key, uint8_t slot) {
            PoolDeviceRuntimeStateEntry state{};
            if (!dataStore || !poolDeviceRuntimeState(*dataStore, slot, state)) {
                pool[key] = nullptr;
                return;
            }
            pool[key] = state.actualOn;
        };
        setDevice("fil", PoolIds::DeviceFiltrationPump);
        setDevice("php", PoolIds::DevicePhPump);
        setDevice("clp", PoolIds::DeviceChlorinePump);
        setDevice("rbt", PoolIds::DeviceRobot);
        return serializeJson(doc, out, outLen) > 0U;
    }

    if (domain == FlowStatusDomain::I2c) {
        JsonObject i2c = doc.createNestedObject("i2c");
        i2c["ena"] = false;
        i2c["sta"] = false;
        i2c["adr"] = 0;
        i2c["req"] = 0;
        i2c["breq"] = 0;
        i2c["bcrc"] = 0;
        i2c["bfmt"] = 0;
        i2c["seen"] = false;
        i2c["ago"] = 0;
        i2c["lnk"] = true;
        i2c["sup_ip"] = "0.0.0.0";
        return serializeJson(doc, out, outLen) > 0U;
    }

    if (domain == FlowStatusDomain::Alarm) {
        waveshareEnsureAlarmMasks_(ctx, alarmSvc);
        JsonObject alm = doc.createNestedObject("alm");
        const uint32_t activeMask = ctx.alarmActiveMask;
        uint8_t count = 0U;
        for (uint8_t bit = 0U; bit < 32U; ++bit) {
            if ((activeMask & (1UL << bit)) != 0U) ++count;
        }
        alm["cnt"] = count;
        JsonArray codes = alm.createNestedArray("codes");
        for (uint8_t bit = 0U; bit < 32U; ++bit) {
            if ((activeMask & (1UL << bit)) == 0U) continue;
            char code[20] = {0};
            snprintf(code, sizeof(code), "alarm_%u", (unsigned)(bit + 1U));
            codes.add(code);
        }
        return serializeJson(doc, out, outLen) > 0U;
    }

    return false;
}

bool sendWaveshareStatusCompactResponse_(AsyncWebServerRequest* request,
                                        DataStore* dataStore,
                                        ConfigStore* cfgStore,
                                        const AlarmService* alarmSvc,
                                        const PoolConfigurationService* poolCfgSvc)
{
    if (!request) return false;
    struct StatusBuffers {
        char systemJson[640]{};
        char wifiJson[320]{};
        char mqttJson[384]{};
        char poolJson[512]{};
        char i2cJson[256]{};
    };
    auto buffers = makeSpiRamObject<StatusBuffers>();
    if (!buffers) return false;
    auto& systemJson = buffers->systemJson;
    auto& wifiJson = buffers->wifiJson;
    auto& mqttJson = buffers->mqttJson;
    auto& poolJson = buffers->poolJson;
    auto& i2cJson = buffers->i2cJson;
    if (!waveshareBuildStatusDomainJson_(FlowStatusDomain::System, dataStore, cfgStore, alarmSvc, poolCfgSvc, systemJson, sizeof(systemJson))) return false;
    if (!waveshareBuildStatusDomainJson_(FlowStatusDomain::Wifi, dataStore, cfgStore, alarmSvc, poolCfgSvc, wifiJson, sizeof(wifiJson))) return false;
    if (!waveshareBuildStatusDomainJson_(FlowStatusDomain::Mqtt, dataStore, cfgStore, alarmSvc, poolCfgSvc, mqttJson, sizeof(mqttJson))) return false;
    if (!waveshareBuildStatusDomainJson_(FlowStatusDomain::Pool, dataStore, cfgStore, alarmSvc, poolCfgSvc, poolJson, sizeof(poolJson))) return false;
    if (!waveshareBuildStatusDomainJson_(FlowStatusDomain::I2c, dataStore, cfgStore, alarmSvc, poolCfgSvc, i2cJson, sizeof(i2cJson))) return false;

    SpiRamJsonDocument systemDoc(768);
    SpiRamJsonDocument wifiDoc(512);
    SpiRamJsonDocument mqttDoc(512);
    SpiRamJsonDocument poolDoc(640);
    SpiRamJsonDocument i2cDoc(320);
    if (systemDoc.capacity() < 768 || wifiDoc.capacity() < 512 ||
        mqttDoc.capacity() < 512 || poolDoc.capacity() < 640 || i2cDoc.capacity() < 320) return false;
    if (deserializeJson(systemDoc, systemJson)) return false;
    if (deserializeJson(wifiDoc, wifiJson)) return false;
    if (deserializeJson(mqttDoc, mqttJson)) return false;
    if (deserializeJson(poolDoc, poolJson)) return false;
    if (deserializeJson(i2cDoc, i2cJson)) return false;

    AsyncResponseStream* response = request->beginResponseStream("application/json");
    addNoCacheHeaders_(response);
    response->print("{\"ok\":true");
    JsonObjectConst systemRoot = systemDoc.as<JsonObjectConst>();
    if (!systemRoot["devicename"].isNull()) appendJsonFieldValue_(*response, "devicename", systemRoot["devicename"]);
    if (!systemRoot["fw"].isNull()) appendJsonFieldValue_(*response, "fw", systemRoot["fw"]);
    if (!systemRoot["upms"].isNull()) appendJsonFieldValue_(*response, "upms", systemRoot["upms"]);
    if (!systemRoot["heap"].isNull()) appendJsonFieldValue_(*response, "heap", systemRoot["heap"]);

    JsonObjectConst wifiRoot = wifiDoc.as<JsonObjectConst>();
    if (!wifiRoot["wifi"].isNull()) appendJsonFieldValue_(*response, "wifi", wifiRoot["wifi"]);
    JsonObjectConst mqttRoot = mqttDoc.as<JsonObjectConst>();
    if (!mqttRoot["mqtt"].isNull()) appendJsonFieldValue_(*response, "mqtt", mqttRoot["mqtt"]);
    JsonObjectConst poolRoot = poolDoc.as<JsonObjectConst>();
    if (!poolRoot["pool"].isNull()) appendJsonFieldValue_(*response, "pool", poolRoot["pool"]);
    JsonObjectConst i2cRoot = i2cDoc.as<JsonObjectConst>();
    if (!i2cRoot["i2c"].isNull()) appendJsonFieldValue_(*response, "i2c", i2cRoot["i2c"]);
    if (dataStore) {
        response->print(",\"time\":{");
        response->print("\"rdy\":");
        response->print((timeReady(*dataStore) || timeSource(*dataStore) != TimeSource::None) ? "true" : "false");
        response->print(",\"src\":");
        printJsonEscaped_(*response, timeSourceText(*dataStore));
        response->print(",\"src_id\":");
        response->print((unsigned)timeSource(*dataStore));
        response->print(",\"qlt\":");
        printJsonEscaped_(*response, timeQualityText(*dataStore));
        response->print(",\"qlt_id\":");
        response->print((unsigned)timeQuality(*dataStore));
        response->print(",\"last_ntp\":");
        response->print((unsigned long)timeLastNtpSyncUtc(*dataStore));
        response->print(",\"last_rtc\":");
        response->print((unsigned long)timeLastRtcSyncUtc(*dataStore));
        response->print('}');
    }

    response->print("}");
    request->send(response);
    return true;
}

struct WaveshareDashboardSlotConfig {
    bool enabled = true;
    RuntimeUiId runtimeUiId = 0U;
    char label[24] = {0};
    uint8_t colorId = 0U;
};

struct WaveshareAlarmDashboardSlotConfig {
    bool enabled = true;
    uint16_t alarmId = 0U;
    char label[24] = {0};
    uint8_t colorId = 0U;
};

struct WaveshareAlarmDashboardSlotState {
    bool available = false;
    bool latched = false;
    bool resettable = false;
    bool conditionKnown = false;
    bool conditionTrue = false;
    bool lastChangeValid = false;
    uint32_t lastChangeMs = 0U;
};

struct WaveshareDashboardRuntimeValue : DataValuePresentation {
    char unit[UnitTextCapacity] = {0};
    int8_t precision = VALUE_PRECISION_NONE;
};

constexpr uint8_t kWaveshareDashboardSensorSlotCount = 10U;
constexpr size_t kWebDashboardMaxSensorSelections = 64U;

/**
 * Runtime UI ids of each data value, built once from the generated manifest.
 * /api/data/values lists hundreds of values: scanning the 1344 manifest items
 * for each of them blocked the web task for seconds.
 */
class DataValueRuntimeIdIndex {
public:
    /** Calls @p emit for each runtime id bound to @p valueId. */
    template <typename Emit>
    bool forEach(uint16_t valueId, Emit&& emit)
    {
        if (!ensure_() || valueId >= ValueIds::Capacity) return false;
        for (uint16_t i = offsets_[valueId]; i < offsets_[valueId + 1U]; ++i) emit(ids_[i]);
        return true;
    }

private:
    bool ensure_()
    {
        if (offsets_) return true;
        const size_t offsetCount = size_t(ValueIds::Capacity) + 1U;
        auto* offsets = static_cast<uint16_t*>(
            heap_caps_calloc(offsetCount, sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        auto* ids = static_cast<RuntimeUiId*>(
            heap_caps_malloc(kRuntimeUiManifestItemCount * sizeof(RuntimeUiId), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!offsets || !ids) {
            heap_caps_free(offsets);
            heap_caps_free(ids);
            return false;
        }
        // Counting sort by data value: offsets[v]..offsets[v + 1] hold value v.
        for (const auto& ui : kRuntimeUiManifestItems)
            if (ui.dataValueId < ValueIds::Capacity) ++offsets[ui.dataValueId + 1U];
        for (size_t v = 1U; v < offsetCount; ++v) offsets[v] = uint16_t(offsets[v] + offsets[v - 1U]);
        uint16_t* next = static_cast<uint16_t*>(
            heap_caps_malloc(offsetCount * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!next) {
            heap_caps_free(offsets);
            heap_caps_free(ids);
            return false;
        }
        memcpy(next, offsets, offsetCount * sizeof(uint16_t));
        for (const auto& ui : kRuntimeUiManifestItems)
            if (ui.dataValueId < ValueIds::Capacity) ids[next[ui.dataValueId]++] = ui.id;
        heap_caps_free(next);
        ids_ = ids;
        offsets_ = offsets;
        return true;
    }

    uint16_t* offsets_ = nullptr;
    RuntimeUiId* ids_ = nullptr;
};

/**
 * Hardware behind each IO input (IO_BACKEND_*), read once per input: the
 * binding is resolved at boot and stays fixed until the next restart.
 */
class IoInputBackendCache {
public:
    static constexpr uint8_t kUnknown = 0xFFU;
    IoInputBackendCache()
    {
        memset(analog_, kUnknown, sizeof(analog_));
        memset(digital_, kUnknown, sizeof(digital_));
    }
    uint8_t get(const IOServiceV2* io, IoId id)
    {
        uint8_t* slot = slotFor_(id);
        if (!slot) return kUnknown;
        if (*slot == kUnknown && io && io->meta) {
            IoEndpointMeta meta{};
            if (io->meta(io->ctx, id, &meta) == IO_OK) *slot = meta.backend;
        }
        return *slot;
    }

private:
    uint8_t* slotFor_(IoId id)
    {
        if (id >= IO_ID_AI_BASE && id < IO_ID_AI_BASE + kSlots) return &analog_[id - IO_ID_AI_BASE];
        if (id >= IO_ID_DI_BASE && id < IO_ID_DI_BASE + kSlots) return &digital_[id - IO_ID_DI_BASE];
        return nullptr;
    }
    static constexpr uint8_t kSlots = 32U;
    uint8_t analog_[kSlots];
    uint8_t digital_[kSlots];
};

DataValueRuntimeIdIndex gDataValueRuntimeIds;
IoInputBackendCache gIoInputBackends;
// Dashboard sonde display: a=automatic, r=bar, c=semicircular dial, f=propeller, l=two-state lamp, v=value only.
constexpr const char* kWebSondeDisplayModes = "arcflv";
constexpr const char* kWebSensorSelectionNvsKey = "hmiwbsns";
constexpr const char* kWebSensorPresentationNvsKey = "hmiwbprs"; // Legacy 32-card NVS string
constexpr const char* kWebSensorPresentationBlobNvsKey = "hmiwbprb"; // Full 64-card NVS blob

// Optional compact JSON [id, name, color, mode] tuples. Selected IDs and
// ordering remain authoritative in the already-persisted runtime_ui_ids.
bool webValidatePresentationEntries_(JsonArrayConst entries, const RuntimeUiId* ids, size_t count)
{
    if (entries.size() > kWebDashboardMaxSensorSelections) return false;
    RuntimeUiId seen[kWebDashboardMaxSensorSelections] = {};
    size_t seenCount = 0U;
    for (JsonVariantConst entry : entries) {
        if (!entry.is<JsonArrayConst>()) return false;
        JsonArrayConst item = entry.as<JsonArrayConst>();
        if ((item.size() != 4U && item.size() != 6U) || (!item[0].is<unsigned>() && !item[0].is<int>()) ||
            !item[1].is<const char*>() || !item[2].is<const char*>() ||
            !item[3].is<const char*>()) return false;
        const long rawId = item[0].as<long>();
        if (rawId <= 0 || rawId > 65535) return false;
        const RuntimeUiId id = (RuntimeUiId)rawId;
        const char* name = item[1].as<const char*>();
        const char* color = item[2].as<const char*>();
        const char* mode = item[3].as<const char*>();
        if (!name || strlen(name) > 48U || !color || strlen(color) != 7U ||
            color[0] != '#' || !mode || strlen(mode) != 1U ||
            !strchr(kWebSondeDisplayModes, mode[0])) return false;
        if (item.size() == 6U) {
            if ((!item[4].is<float>() && !item[4].is<double>() && !item[4].is<int>() && !item[4].is<long>()) ||
                (!item[5].is<float>() && !item[5].is<double>() && !item[5].is<int>() && !item[5].is<long>())) return false;
            const double lower = item[4].as<double>();
            const double upper = item[5].as<double>();
            if (!isfinite(lower) || !isfinite(upper) || !(upper > lower)) return false;
        }
        for (size_t i = 1U; i < 7U; ++i) {
            if (!isxdigit((unsigned char)color[i])) return false;
        }
        bool selected = ids == nullptr;
        for (size_t i = 0U; ids && i < count; ++i) {
            if (ids[i] == id) { selected = true; break; }
        }
        if (!selected) return false;
        for (size_t i = 0U; i < seenCount; ++i) if (seen[i] == id) return false;
        seen[seenCount++] = id;
    }
    return true;
}

bool webValidateSensorPresentation_(const char* json, const RuntimeUiId* ids, size_t count)
{
    if (!json || json[0] == '\0') return true;
    SpiRamJsonDocument doc(16384);
    if (doc.capacity() < 16384 || deserializeJson(doc, json) || !doc.is<JsonArrayConst>()) return false;
    return webValidatePresentationEntries_(doc.as<JsonArrayConst>(), ids, count);
}

bool webValidatePresentationConfigText_(const char* json)
{
    return json && strlen(json) < 12288U &&
        webValidateSensorPresentation_(json, nullptr, 0U);
}

// The independent Web selection is a compact comma-separated list of RuntimeUiIds.
// '-' denotes a deliberately empty list; a missing NVS key triggers a one-time TFT copy.
bool webParseSensorSelection_(const char* csv, RuntimeUiId* ids, size_t capacity, size_t& count)
{
    count = 0U;
    if (!csv || !ids || capacity == 0U) return false;
    if (csv[0] == '\0' || strcmp(csv, "-") == 0) return true;
    const char* cursor = csv;
    while (*cursor != '\0') {
        char* end = nullptr;
        const unsigned long parsed = strtoul(cursor, &end, 10);
        if (!end || end == cursor || parsed == 0UL || parsed > 65535UL ||
            (*end != ',' && *end != '\0') || count >= capacity) return false;
        const RuntimeUiId id = (RuntimeUiId)parsed;
        for (size_t i = 0U; i < count; ++i) {
            if (ids[i] == id) return false;
        }
        ids[count++] = id;
        if (*end == '\0') break;
        cursor = end + 1;
        if (*cursor == '\0') return false;
    }
    return true;
}

constexpr uint8_t kWaveshareAlarmDashboardSlotCount = 8U;
constexpr uint8_t kWaveshareDashboardDefaultEnabledSlots = 8U;
constexpr RuntimeUiId kWaveshareDashboardDefaultRuntimeUiIds[kWaveshareDashboardSensorSlotCount] = {
    makeRuntimeUiId(ModuleId::Io, 1),
    makeRuntimeUiId(ModuleId::Io, 2),
    makeRuntimeUiId(ModuleId::Io, 3),
    makeRuntimeUiId(ModuleId::Io, 4),
    makeRuntimeUiId(ModuleId::Io, 5),
    makeRuntimeUiId(ModuleId::Io, 8),
    makeRuntimeUiId(ModuleId::Io, 7),
    makeRuntimeUiId(ModuleId::Io, 6),
    0U,
    0U,
};
constexpr const char* kWaveshareDashboardDefaultLabels[kWaveshareDashboardSensorSlotCount] = {
    "Eau",
    "Air",
    "pH",
    "ORP",
    "Compteur",
    "BME680",
    "BMP280",
    "Water Pressure",
    "Mesure 9",
    "Mesure 10",
};
constexpr uint8_t kWaveshareDashboardDefaultColorIds[kWaveshareDashboardSensorSlotCount] = {
    0U,
    1U,
    2U,
    3U,
    4U,
    5U,
    6U,
    7U,
    8U,
    9U,
};
constexpr uint16_t kWaveshareAlarmDashboardDefaultIds[kWaveshareAlarmDashboardSlotCount] = {
    (uint16_t)AlarmId::PoolPsiLow,
    (uint16_t)AlarmId::PoolPsiHigh,
    (uint16_t)AlarmId::PoolPhTankLow,
    (uint16_t)AlarmId::PoolChlorineTankLow,
    (uint16_t)AlarmId::PoolPhPumpMaxUptime,
    (uint16_t)AlarmId::PoolChlorinePumpMaxUptime,
    (uint16_t)AlarmId::PoolWaterLevelLow,
    (uint16_t)AlarmId::PoolWaterLevelLow,
};
constexpr bool kWaveshareAlarmDashboardDefaultEnabled[kWaveshareAlarmDashboardSlotCount] = {
    true,
    true,
    true,
    true,
    true,
    true,
    true,
    false,
};
constexpr const char* kWaveshareAlarmDashboardDefaultLabels[kWaveshareAlarmDashboardSlotCount] = {
    "Pression basse",
    "Pression haute",
    "pH vide",
    "Chlore vide",
    "pH uptime",
    "ORP uptime",
    "Eau basse",
    "",
};
constexpr uint8_t kWaveshareAlarmDashboardDefaultColorIds[kWaveshareAlarmDashboardSlotCount] = {
    17U,
    17U,
    8U,
    10U,
    9U,
    7U,
    5U,
    19U,
};
constexpr const char* kWaveshareDashboardColorHex[] = {
    "#4A90E2", "#20C5D8", "#54C27A", "#A97CF4", "#27B7C8", "#39B8F2", "#79C7F2",
    "#F29B6B", "#E96AAE", "#F3A65A", "#E9CF54", "#7BC47F", "#9CCC4A", "#B388FF",
    "#8C9EFF", "#6EC6FF", "#B7D64A", "#F28B82", "#D7A184", "#A8B2BF", "#FFFFFF",
};

const char* waveshareDashboardColorHex_(uint8_t colorId, uint8_t slot)
{
    const uint8_t colorCount = (uint8_t)(sizeof(kWaveshareDashboardColorHex) / sizeof(kWaveshareDashboardColorHex[0]));
    if (colorId < colorCount) return kWaveshareDashboardColorHex[colorId];
    if (slot < kWaveshareDashboardSensorSlotCount) {
        const uint8_t fallbackId = kWaveshareDashboardDefaultColorIds[slot];
        if (fallbackId < colorCount) return kWaveshareDashboardColorHex[fallbackId];
    }
    return "#FFFFFF";
}

const char* waveshareAlarmDashboardLabel_(uint16_t alarmId)
{
    switch ((AlarmId)alarmId) {
        case AlarmId::PoolPsiLow: return "Pression basse";
        case AlarmId::PoolPsiHigh: return "Pression haute";
        case AlarmId::PoolPhTankLow: return "pH vide";
        case AlarmId::PoolChlorineTankLow: return "Chlore vide";
        case AlarmId::PoolPhPumpMaxUptime: return "pH uptime";
        case AlarmId::PoolChlorinePumpMaxUptime: return "ORP uptime";
        case AlarmId::PoolWaterLevelLow: return "Eau basse";
        case AlarmId::None:
        default: return "Alarme";
    }
}

void waveshareDashboardFallbackLabel_(RuntimeUiId id, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return;
    out[0] = '\0';
    const RuntimeUiManifestItem* item = findRuntimeUiManifestItem(id);
    const char* key = (item && item->key) ? item->key : "";
    const char* src = strrchr(key, '.');
    src = src ? (src + 1) : key;
    if (!src || src[0] == '\0') {
        snprintf(out, outLen, "Mesure");
        return;
    }

    bool upperNext = true;
    size_t j = 0U;
    for (size_t i = 0U; src[i] != '\0' && (j + 1U) < outLen; ++i) {
        char ch = src[i];
        if (ch == '_' || ch == '-') {
            out[j++] = ' ';
            upperNext = true;
            continue;
        }
        if (upperNext && ch >= 'a' && ch <= 'z') ch = (char)(ch - ('a' - 'A'));
        out[j++] = ch;
        upperNext = false;
    }
    out[j] = '\0';
}

void waveshareLoadDashboardSlotConfig_(ConfigStore* cfgStore, uint8_t slot, WaveshareDashboardSlotConfig& out)
{
    out.enabled = slot < kWaveshareDashboardDefaultEnabledSlots;
    out.runtimeUiId = (slot < kWaveshareDashboardSensorSlotCount) ? kWaveshareDashboardDefaultRuntimeUiIds[slot] : 0U;
    out.colorId = (slot < kWaveshareDashboardSensorSlotCount) ? kWaveshareDashboardDefaultColorIds[slot] : 0U;
    snprintf(out.label,
             sizeof(out.label),
             "%s",
             (slot < kWaveshareDashboardSensorSlotCount) ? kWaveshareDashboardDefaultLabels[slot] : "Mesure");
    if (!cfgStore || slot >= kWaveshareDashboardSensorSlotCount) return;

    char moduleName[32] = {0};
    snprintf(moduleName, sizeof(moduleName), "tft/s3/sensors/slot%02u", (unsigned)slot);
    char moduleJson[384] = {0};
    bool truncated = false;
    if (!cfgStore->toJsonModule(moduleName, moduleJson, sizeof(moduleJson), &truncated, true) || truncated) return;

    StaticJsonDocument<448> doc;
    if (deserializeJson(doc, moduleJson)) return;
    if (doc.containsKey("enabled")) out.enabled = doc["enabled"].as<bool>();
    if (doc.containsKey("runtime_ui_id")) out.runtimeUiId = (RuntimeUiId)(doc["runtime_ui_id"].as<uint32_t>() & 0xFFFFU);
    if (doc.containsKey("color_id")) out.colorId = (uint8_t)(doc["color_id"].as<uint32_t>() & 0xFFU);
    if (doc.containsKey("label")) {
        const char* label = doc["label"].as<const char*>();
        snprintf(out.label, sizeof(out.label), "%s", label ? label : "");
    }
}

void waveshareLoadAlarmDashboardSlotConfig_(ConfigStore* cfgStore, uint8_t slot, WaveshareAlarmDashboardSlotConfig& out)
{
    out.enabled = (slot < kWaveshareAlarmDashboardSlotCount) ? kWaveshareAlarmDashboardDefaultEnabled[slot] : false;
    out.alarmId = (slot < kWaveshareAlarmDashboardSlotCount) ? kWaveshareAlarmDashboardDefaultIds[slot] : 0U;
    out.colorId = (slot < kWaveshareAlarmDashboardSlotCount) ? kWaveshareAlarmDashboardDefaultColorIds[slot] : 0U;
    snprintf(out.label,
             sizeof(out.label),
             "%s",
             (slot < kWaveshareAlarmDashboardSlotCount) ? kWaveshareAlarmDashboardDefaultLabels[slot] : "");
    if (!cfgStore || slot >= kWaveshareAlarmDashboardSlotCount) return;

    char moduleName[32] = {0};
    snprintf(moduleName, sizeof(moduleName), "tft/s3/alarms/slot%02u", (unsigned)slot);
    char moduleJson[384] = {0};
    bool truncated = false;
    if (!cfgStore->toJsonModule(moduleName, moduleJson, sizeof(moduleJson), &truncated, true) || truncated) return;

    StaticJsonDocument<448> doc;
    if (deserializeJson(doc, moduleJson)) return;
    if (doc.containsKey("enabled")) out.enabled = doc["enabled"].as<bool>();
    if (doc.containsKey("alarm_id")) out.alarmId = (uint16_t)(doc["alarm_id"].as<uint32_t>() & 0xFFFFU);
    if (doc.containsKey("color_id")) out.colorId = (uint8_t)(doc["color_id"].as<uint32_t>() & 0xFFU);
    if (doc.containsKey("label")) {
        const char* label = doc["label"].as<const char*>();
        snprintf(out.label, sizeof(out.label), "%s", label ? label : "");
    }
}

bool waveshareSetDashboardRuntimeFromIoValue_(const IoValue& value, WaveshareDashboardRuntimeValue& out)
{
    if (!value.valid) return false;
    out.available = true;
    if (value.type == IO_VAL_BOOL) {
        out.wireType = RuntimeUiWireType::Bool;
        out.boolValue = value.v.b != 0U;
        return true;
    }
    if (value.type == IO_VAL_INT32) {
        out.wireType = RuntimeUiWireType::Int32;
        out.i32Value = value.v.i32;
        return true;
    }
    out.wireType = RuntimeUiWireType::Float32;
    out.f32Value = value.v.f;
    return true;
}

bool waveshareReadDashboardIoValue_(const IOServiceV2* ioSvc, IoId ioId, WaveshareDashboardRuntimeValue& out)
{
    if (!ioSvc || !ioSvc->readValue) return false;
    IoValue value{};
    if (ioSvc->readValue(ioSvc->ctx, ioId, &value) != IO_OK) return false;
    return waveshareSetDashboardRuntimeFromIoValue_(value, out);
}

bool waveshareReadDashboardIoBackendValue_(const IOServiceV2* ioSvc,
                                          uint8_t backend,
                                          uint8_t channel,
                                          WaveshareDashboardRuntimeValue& out)
{
    if (!ioSvc || !ioSvc->count || !ioSvc->idAt || !ioSvc->meta) return false;
    const uint8_t count = ioSvc->count(ioSvc->ctx);
    for (uint8_t i = 0U; i < count; ++i) {
        IoId ioId = IO_ID_INVALID;
        if (ioSvc->idAt(ioSvc->ctx, i, &ioId) != IO_OK) continue;
        IoEndpointMeta meta{};
        if (ioSvc->meta(ioSvc->ctx, ioId, &meta) != IO_OK) continue;
        if (meta.backend == backend && meta.channel == channel) {
            return waveshareReadDashboardIoValue_(ioSvc, ioId, out);
        }
    }
    return false;
}



// Resolve the configured water input, rather than assuming analog a04.
// The gate itself remains solely in IOModule's shared exposure layer.
IoId waveshareConfiguredWaterTemperatureInput_(const PoolConfigurationService* poolCfgSvc)
{
    PoolSensorPublicationPolicy policy{};
    if (poolCfgSvc && poolCfgSvc->getSensorPublicationPolicy &&
        poolCfgSvc->getSensorPublicationPolicy(poolCfgSvc->ctx, PoolPublishedSensor::WaterTemperature, &policy) &&
        policy.ioId >= IO_ID_AI_BASE && policy.ioId < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints))
        return IoId(policy.ioId);
    return ioIdFromSlot(analogInputSlot(4));
}

bool waveshareReadDashboardPoolSensorDataStore_(DataStore* dataStore,
                                               uint8_t valueId,
                                               IoId waterTemperatureIoId,
                                               WaveshareDashboardRuntimeValue& out)
{
    if (!dataStore) return false;

    uint8_t runtimeIndex = waterTemperatureIoId >= IO_ID_AI_BASE &&
        waterTemperatureIoId < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints)
        ? uint8_t(waterTemperatureIoId - IO_ID_AI_BASE) : 4U;
    if (valueId == 2U) {
        runtimeIndex = 5;
    } else if (valueId == 3U) {
        runtimeIndex = 1;
    } else if (valueId == 4U) {
        runtimeIndex = 0;
    } else if (valueId == 5U) {
        runtimeIndex = 20;
    } else if (valueId == 6U) {
        runtimeIndex = 2;
    } else if (valueId != 1U) {
        return false;
    }

    float value = 0.0f;
    if (ioEndpointFloat(*dataStore, runtimeIndex, value)) {
        out.available = true;
        out.wireType = RuntimeUiWireType::Float32;
        out.f32Value = value;
        return true;
    }
    if (valueId == 5U) {
        int32_t counterInt = 0;
        if (ioEndpointInt(*dataStore, runtimeIndex, counterInt)) {
            out.available = true;
            out.wireType = RuntimeUiWireType::Float32;
            out.f32Value = (float)counterInt;
            return true;
        }
    }
    return false;
}

bool waveshareReadDashboardRuntimeValue_(DataStore* dataStore,
                                        ConfigStore* cfgStore,
                                        const AlarmService* alarmSvc,
                                        const IOServiceV2* ioSvc,
                                        const PoolConfigurationService* poolCfgSvc,
                                        RuntimeUiId id,
                                        WaveshareDashboardRuntimeValue& out,
                                        WaveshareRuntimeContext& ctx)
{
    if (!findRuntimeUiManifestItem(id)) return false;
    if (runtimeDataValueId(id) != VALUE_INVALID) {
        ValueMetadata metadata{};
        bool haveData = false;
        if (dataStore && id == 2201U) {
            const IoId selected = waveshareConfiguredWaterTemperatureInput_(poolCfgSvc);
            if (selected >= IO_ID_AI_BASE && selected < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints)) {
                const ValueId actual = ValueIds::Analog + uint8_t(selected - IO_ID_AI_BASE);
                haveData = presentDataValueById(dataStore->values, actual, out, metadata) && out.available;
            }
        } else if (dataStore) {
            haveData = presentDataValue(dataStore->values, id, out, metadata);
        }
        if (!haveData) return false;
        out.precision = metadata.precision;
        snprintf(out.unit, sizeof(out.unit), "%s", metadata.displayUnit);
        return true;
    }

    const ModuleId module = (ModuleId)runtimeUiModuleId(id);
    const uint8_t valueId = runtimeUiValueId(id);
    switch (module) {
        case ModuleId::Alarm:
            waveshareEnsureAlarmMasks_(ctx, alarmSvc);
            out.available = true;
            out.wireType = RuntimeUiWireType::UInt32;
            if (valueId == 1U) out.u32Value = ctx.alarmActiveMask;
            else if (valueId == 2U) out.u32Value = ctx.alarmResettableMask;
            else if (valueId == 3U) out.u32Value = ctx.alarmConditionMask;
            else return false;
            return true;

        case ModuleId::PoolLogic:
            waveshareEnsurePoolMode_(ctx, poolCfgSvc);
            if (!ctx.poolModeAvailable || valueId != 1U) return false;
            out.available = true;
            out.wireType = RuntimeUiWireType::Enum;
            out.u32Value = uint8_t(ctx.poolConfiguration.operatingMode);
            return true;

        case ModuleId::PoolDevice: {
            if (!dataStore) return false;
            if (valueId == 5U) {
                out.available = true;
                out.wireType = RuntimeUiWireType::UInt32;
                out.u32Value = poolDeviceRuntimeCount(*dataStore);
                return true;
            }
            uint8_t deviceSlot = 0xFFU;
            if (valueId == 1U) deviceSlot = PoolIds::DeviceFiltrationPump;
            else if (valueId == 2U) deviceSlot = PoolIds::DevicePhPump;
            else if (valueId == 3U) deviceSlot = PoolIds::DeviceChlorinePump;
            else if (valueId == 4U) deviceSlot = PoolIds::DeviceRobot;
            else return false;

            PoolDeviceRuntimeStateEntry state{};
            if (!poolDeviceRuntimeState(*dataStore, deviceSlot, state)) return false;
            out.available = true;
            out.wireType = RuntimeUiWireType::Bool;
            out.boolValue = state.actualOn;
            return true;
        }

        case ModuleId::Mqtt:
            if (!dataStore) return false;
            out.available = true;
            if (valueId == 1U) {
                out.wireType = RuntimeUiWireType::Bool;
                out.boolValue = mqttReady(*dataStore);
                return true;
            }
            if (valueId == 2U) {
                waveshareEnsureMqttServer_(ctx, cfgStore);
                if (ctx.mqttServer[0] == '\0') return false;
                out.wireType = RuntimeUiWireType::String;
                snprintf(out.stringValue, sizeof(out.stringValue), "%s", ctx.mqttServer);
                return true;
            }
            out.wireType = RuntimeUiWireType::UInt32;
            if (valueId == 3U) out.u32Value = mqttRxDrop(*dataStore);
            else if (valueId == 4U) out.u32Value = mqttParseFail(*dataStore);
            else if (valueId == 5U) out.u32Value = mqttHandlerFail(*dataStore);
            else if (valueId == 6U) out.u32Value = mqttOversizeDrop(*dataStore);
            else return false;
            return true;

        case ModuleId::Io:

            if (valueId >= 1U && valueId <= 6U) {
                IoId ioId = waveshareConfiguredWaterTemperatureInput_(poolCfgSvc);
                if (valueId == 2U) ioId = ioIdFromSlot(analogInputSlot(5));
                else if (valueId == 3U) ioId = ioIdFromSlot(analogInputSlot(1));
                else if (valueId == 4U) ioId = ioIdFromSlot(analogInputSlot(0));
                else if (valueId == 5U) ioId = ioIdFromSlot(digitalInputSlot(PoolInputSlots::WaterMeter));
                else if (valueId == 6U) ioId = ioIdFromSlot(analogInputSlot(2));
                const bool ok = waveshareReadDashboardIoValue_(ioSvc, ioId, out) ||
                                waveshareReadDashboardPoolSensorDataStore_(dataStore, valueId, waveshareConfiguredWaterTemperatureInput_(poolCfgSvc), out);
                if (dataStore && ioId >= IO_ID_AI_BASE &&
                    ioId < (IoId)(IO_ID_AI_BASE + Limits::Io::MaxAnalogEndpoints)) {
                    ValueSnapshot source{};
                    ValueMetadata metadata{};
                    if (dataStore->values.read(ValueIds::Analog + (uint8_t)(ioId - IO_ID_AI_BASE), source, &metadata)) {
                        snprintf(out.unit, sizeof(out.unit), "%s", metadata.displayUnit);
                    }
                }
                return ok;
            }
            if (valueId == 7U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BMP280, 0U, out);
            if (valueId == 8U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BME680, 0U, out);
            if (valueId == 9U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BMP280, 1U, out);
            if (valueId == 10U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_SHT40, 0U, out);
            if (valueId == 11U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_SHT40, 1U, out);
            if (valueId == 12U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BME680, 1U, out);
            if (valueId == 13U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BME680, 2U, out);
            if (valueId == 14U) return waveshareReadDashboardIoBackendValue_(ioSvc, IO_BACKEND_BME680, 3U, out);
            return false;

        case ModuleId::System:
            out.available = true;
            if (valueId == 1U) {
                out.wireType = RuntimeUiWireType::String;
                snprintf(out.stringValue, sizeof(out.stringValue), "%s", FirmwareVersion::Full);
                return true;
            }
            waveshareEnsureSystemStats_(ctx);
            out.wireType = RuntimeUiWireType::UInt32;
            if (valueId == 2U) out.u32Value = (uint32_t)ctx.systemStats.uptimeMs;
            else if (valueId == 3U) out.u32Value = ctx.systemStats.heap.freeBytes;
            else if (valueId == 4U) out.u32Value = ctx.systemStats.heap.minFreeBytes;
            else return false;
            return true;

        case ModuleId::Wifi:
            if (!dataStore) return false;
            out.available = true;
            if (valueId == 1U) {
                out.wireType = RuntimeUiWireType::Bool;
                out.boolValue = networkReady(*dataStore);
                return true;
            }
            if (valueId == 2U) {
                const IpV4 ip = networkIp(*dataStore);
                out.wireType = RuntimeUiWireType::String;
                snprintf(out.stringValue,
                         sizeof(out.stringValue),
                         "%u.%u.%u.%u",
                         (unsigned)ip.b[0],
                         (unsigned)ip.b[1],
                         (unsigned)ip.b[2],
                         (unsigned)ip.b[3]);
                return true;
            }
            if (valueId == 3U) {
                if (!WiFi.isConnected()) return false;
                out.wireType = RuntimeUiWireType::Int32;
                out.i32Value = (int32_t)WiFi.RSSI();
                return true;
            }
            return false;

        default:
            return false;
    }
}

void waveshareTrimDashboardSlotFloat_(char* text)
{
    if (!text) return;
    char* dot = strchr(text, '.');
    if (!dot) return;
    char* end = text + strlen(text);
    while (end > dot && end[-1] == '0') --end;
    if (end > dot && end[-1] == '.') --end;
    *end = '\0';
    if (strcmp(text, "-0") == 0) snprintf(text, 4, "0");
}

uint8_t waveshareDashboardSlotDecimals_(RuntimeUiId id, RuntimeUiWireType type, const char* unit)
{
    if (type != RuntimeUiWireType::Float32) return 0U;
    if (id == makeRuntimeUiId(ModuleId::Io, 3)) return 2U;
    if (id == makeRuntimeUiId(ModuleId::Io, 6)) return 2U;
    if (unit && strcmp(unit, "mV") == 0) return 0U;
    return 1U;
}

void waveshareFormatDashboardRuntimeValue_(RuntimeUiId id,
                                          const WaveshareDashboardRuntimeValue& value,
                                          char* valueOut,
                                          size_t valueOutLen,
                                          char* unitOut,
                                          size_t unitOutLen)
{
    if (valueOut && valueOutLen > 0U) valueOut[0] = '\0';
    if (unitOut && unitOutLen > 0U) unitOut[0] = '\0';
    if (!valueOut || valueOutLen == 0U || !unitOut || unitOutLen == 0U || !value.available) {
        if (valueOut && valueOutLen > 0U) snprintf(valueOut, valueOutLen, "Indisponible");
        return;
    }

    if (id == 2401 && value.wireType == RuntimeUiWireType::Enum && poolModeValid(value.u32Value)) {
        snprintf(valueOut, valueOutLen, "%s", poolOperatingModeName(static_cast<PoolOperatingMode>(value.u32Value)));
        return;
    }

    const RuntimeUiManifestItem* item = findRuntimeUiManifestItem(id);
    const char* unit = (value.unit[0] != '\0') ? value.unit : ((item && item->unit) ? item->unit : "");
    if (unit && unit[0] != '\0') {
        snprintf(unitOut, unitOutLen, "%s", dashboardSlotDegreeCUnit_(unit) ? "\xC2\xB0""C" : unit);
    }

    switch (value.wireType) {
        case RuntimeUiWireType::Bool:
            unitOut[0] = '\0';
            snprintf(valueOut, valueOutLen, "%s", value.boolValue ? "Actif" : "Arret");
            return;
        case RuntimeUiWireType::Int32:
            snprintf(valueOut, valueOutLen, "%ld", (long)value.i32Value);
            return;
        case RuntimeUiWireType::UInt32:
        case RuntimeUiWireType::Enum:
            snprintf(valueOut, valueOutLen, "%lu", (unsigned long)value.u32Value);
            return;
        case RuntimeUiWireType::Float64:
            if (!formatValueNumber(valueOut, valueOutLen, value.f64Value, value.precision))
                snprintf(valueOut, valueOutLen, "Indisponible");
            return;
        case RuntimeUiWireType::Float32: {
            // Calculated values carry their own display precision; keep it verbatim
            // so the dashboard matches the published Home Assistant value.
            const bool derivedPrecision = value.precision >= 0;
            const uint8_t decimals = derivedPrecision
                ? (uint8_t)value.precision
                : waveshareDashboardSlotDecimals_(id, value.wireType, unit);
            if (decimals > 0U) {
                snprintf(valueOut, valueOutLen, "%.*f", (int)decimals, (double)value.f32Value);
                if (!derivedPrecision) waveshareTrimDashboardSlotFloat_(valueOut);
            } else {
                snprintf(valueOut, valueOutLen, "%ld", lroundf(value.f32Value));
            }
            return;
        }
        case RuntimeUiWireType::String:
            unitOut[0] = '\0';
            snprintf(valueOut, valueOutLen, "%s", value.stringValue);
            return;
        case RuntimeUiWireType::NotFound:
        case RuntimeUiWireType::Unavailable:
        default:
            unitOut[0] = '\0';
            snprintf(valueOut, valueOutLen, "Indisponible");
            return;
    }
}

const char* waveshareIoBackendLabel_(uint8_t backend)
{
    switch (backend) {
        case IO_BACKEND_GPIO: return "GPIO";
        case IO_BACKEND_PCF8574: return "PCF8574";
        case IO_BACKEND_ADS1115_INT: return "ADS1115 int";
        case IO_BACKEND_ADS1115_EXT_DIFF: return "ADS1115 ext";
        case IO_BACKEND_DS18B20: return "DS18B20";
        case IO_BACKEND_SHT40: return "SHT40";
        case IO_BACKEND_BMP280: return "BMP280";
        case IO_BACKEND_BME680: return "BME680";
        case IO_BACKEND_INA226: return "INA226";
        case IO_BACKEND_TCA9554: return "TCA9554";
        case IO_BACKEND_MCP23017: return "MCP23017";
        case IO_BACKEND_INTERNAL_VALUE: return "Internal value";
        case IO_BACKEND_MQTT_EXTERNAL: return "MQTT externe";
        default: return "unknown";
    }
}

const char* waveshareIoSlotKindLabel_(uint8_t kind)
{
    switch (kind) {
        case IO_SLOT_ANALOG_INPUT: return "analog_in";
        case IO_SLOT_DIGITAL_INPUT: return "digital_in";
        case IO_SLOT_DIGITAL_OUTPUT: return "digital_out";
        default: return "unknown";
    }
}

const char* waveshareIoPortKindLabel_(uint8_t kind)
{
    switch (kind) {
        case IO_PORT_KIND_GPIO_INPUT: return "gpio_input";
        case IO_PORT_KIND_GPIO_OUTPUT: return "gpio_output";
        case IO_PORT_KIND_PCF8574_OUTPUT: return "pcf8574_output";
        case IO_PORT_KIND_ADS_INTERNAL_SINGLE: return "ads1115_internal";
        case IO_PORT_KIND_ADS_EXTERNAL_DIFF: return "ads1115_external_diff";
        case IO_PORT_KIND_DS18_WATER: return "ds18b20_water";
        case IO_PORT_KIND_DS18_AIR: return "ds18b20_air";
        case IO_PORT_KIND_INA226: return "ina226";
        case IO_PORT_KIND_SHT40: return "sht40";
        case IO_PORT_KIND_BMP280: return "bmp280";
        case IO_PORT_KIND_BME680: return "bme680";
        case IO_PORT_KIND_TCA9554_OUTPUT: return "tca9554_output";
        case IO_PORT_KIND_MCP23017_OUTPUT: return "mcp23017_output";
        case IO_PORT_KIND_MCP23017_INPUT: return "mcp23017_input";
        case IO_PORT_KIND_MQTT_EXTERNAL: return "mqtt_external";
        default: return "none";
    }
}

const char* waveshareIoPortDirectionLabel_(uint8_t kind)
{
    switch (kind) {
        case IO_PORT_KIND_GPIO_INPUT:
        case IO_PORT_KIND_ADS_INTERNAL_SINGLE:
        case IO_PORT_KIND_ADS_EXTERNAL_DIFF:
        case IO_PORT_KIND_DS18_WATER:
        case IO_PORT_KIND_DS18_AIR:
        case IO_PORT_KIND_INA226:
        case IO_PORT_KIND_SHT40:
        case IO_PORT_KIND_BMP280:
        case IO_PORT_KIND_BME680:
        case IO_PORT_KIND_MCP23017_INPUT:
        case IO_PORT_KIND_MQTT_EXTERNAL:
            return "input";
        case IO_PORT_KIND_GPIO_OUTPUT:
        case IO_PORT_KIND_PCF8574_OUTPUT:
        case IO_PORT_KIND_TCA9554_OUTPUT:
        case IO_PORT_KIND_MCP23017_OUTPUT:
            return "output";
        default:
            return "unknown";
    }
}

const char* wavesharePoolDeviceBlockReasonLabel_(uint8_t reason)
{
    switch (reason) {
        case POOL_DEVICE_BLOCK_NONE: return "";
        case POOL_DEVICE_BLOCK_DISABLED: return "disabled";
        case POOL_DEVICE_BLOCK_INTERLOCK: return "interlock";
        case POOL_DEVICE_BLOCK_IO_ERROR: return "io_error";
        case POOL_DEVICE_BLOCK_MAX_UPTIME: return "max_uptime";
        case POOL_DEVICE_BLOCK_NO_FLOW: return "no_flow";
        case POOL_DEVICE_BLOCK_UNBOUND: return "unbound";
        case POOL_DEVICE_BLOCK_IO_DISABLED: return "io_disabled";
        default: return "blocked";
    }
}

bool waveshareIoPortBackendChannel_(const IOBindingPortSpec& spec, uint8_t& backendOut, uint8_t& channelOut)
{
    switch (spec.kind) {
        case IO_PORT_KIND_GPIO_INPUT:
        case IO_PORT_KIND_GPIO_OUTPUT:
            backendOut = IO_BACKEND_GPIO;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_PCF8574_OUTPUT:
            backendOut = IO_BACKEND_PCF8574;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_ADS_INTERNAL_SINGLE:
            backendOut = IO_BACKEND_ADS1115_INT;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_ADS_EXTERNAL_DIFF:
            backendOut = IO_BACKEND_ADS1115_EXT_DIFF;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_DS18_WATER:
        case IO_PORT_KIND_DS18_AIR:
            backendOut = IO_BACKEND_DS18B20;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_INA226:
            backendOut = IO_BACKEND_INA226;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_SHT40:
            backendOut = IO_BACKEND_SHT40;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_BMP280:
            backendOut = IO_BACKEND_BMP280;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_BME680:
            backendOut = IO_BACKEND_BME680;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_TCA9554_OUTPUT:
            backendOut = IO_BACKEND_TCA9554;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_MCP23017_OUTPUT:
        case IO_PORT_KIND_MCP23017_INPUT:
            backendOut = IO_BACKEND_MCP23017;
            channelOut = spec.channel;
            return true;
        case IO_PORT_KIND_MQTT_EXTERNAL:
            backendOut = IO_BACKEND_MQTT_EXTERNAL;
            channelOut = 0U;
            return true;
        default:
            return false;
    }
}

bool waveshareIoPortMatchesMeta_(const IOBindingPortSpec& spec, const IoEndpointMeta& meta)
{
    return meta.bindingPort != IO_PORT_INVALID && spec.portId == meta.bindingPort;
}

const IOBindingPortSpec* waveshareFindPortForMeta_(const IoEndpointMeta& meta)
{
    using namespace Profiles::Waveshare::IoLayout;
    for (const IOBindingPortSpec& spec : kBindingPorts) {
        if (waveshareIoPortMatchesMeta_(spec, meta)) return &spec;
    }
    return nullptr;
}

const DomainIoSlotBinding* waveshareFindDomainBinding_(DomainSlotId domainSlot)
{
    for (const DomainIoSlotBinding& binding : PoolDomain::kDomainIoSlots) {
        if (binding.domainSlot == domainSlot) return &binding;
    }
    return nullptr;
}

const DomainSlotPreset* waveshareFindDomainSlotPreset_(DomainSlotId domainSlot)
{
    for (const DomainSlotPreset& preset : PoolDomain::kDomainSlots) {
        if (preset.id == domainSlot) return &preset;
    }
    return nullptr;
}

void waveshareFormatIoValue_(const IoEndpointMeta& meta, const IoValue& value, char* out, size_t outLen)
{
    if (!out || outLen == 0U) return;
    out[0] = '\0';
    if (!value.valid) {
        snprintf(out, outLen, "-");
        return;
    }
    if (value.type == IO_VAL_BOOL) {
        snprintf(out, outLen, "%s", value.v.b ? "on" : "off");
        return;
    }
    if (value.type == IO_VAL_INT32) {
        snprintf(out, outLen, "%ld", (long)value.v.i32);
        return;
    }
    int precision = (int)meta.precision;
    if (precision < 0) precision = 0;
    if (precision > 4) precision = 4;
    snprintf(out, outLen, "%.*f", precision, (double)value.v.f);
    waveshareTrimDashboardSlotFloat_(out);
}

struct WaveshareIoSummaryState {
    DomainSlotId domainSlot = DOMAIN_SLOT_INVALID;
    DomainSlotRuntimeState state = DomainSlotRuntimeState::Sleeping;
    const char* reason = "";
    bool active = false;
    bool manuallyDisabled = false;
    bool hidden = false;
    bool errorState = false;
    IoEndpointMeta meta{};
    IoValue value{};
    bool hasMeta = false;
    bool hasValue = false;
    bool hasBindingPort = false;
    bool hasPoolDevice = false;
    PoolDeviceSvcMeta poolMeta{};
    uint8_t poolActualOn = 0U;
    uint32_t poolActualTsMs = 0U;
};

WaveshareIoSummaryState waveshareIoSummaryStateForSlot_(const DomainStatusService* domainStatusSvc,
                                                        DomainSlotId domainSlot)
{
    WaveshareIoSummaryState out{};
    out.domainSlot = domainSlot;
    DomainSlotStatus shared{};
    if (!domainStatusSvc || !domainStatusSvc->slotStatus ||
        !domainStatusSvc->slotStatus(domainStatusSvc->ctx, domainSlot, &shared)) {
        out.reason = "not_configured";
        return out;
    }

    out.state = shared.state;
    out.active = shared.active != 0U;
    out.manuallyDisabled = shared.state == DomainSlotRuntimeState::ManuallyDisabled;
    out.errorState = shared.error != 0U;
    out.hidden = shared.state == DomainSlotRuntimeState::Hidden;
    out.meta = shared.meta;
    out.value = shared.value;
    out.hasMeta = shared.hasMeta != 0U;
    out.hasValue = shared.hasValue != 0U;
    out.hasBindingPort = shared.hasBindingPort != 0U;
    out.hasPoolDevice = shared.hasPoolDevice != 0U;
    out.poolMeta = shared.poolMeta;
    out.poolActualOn = shared.poolActualOn;
    out.poolActualTsMs = shared.poolActualTsMs;
    out.reason = (shared.reason == DomainSlotStatusReason::PoolDeviceBlocked)
        ? wavesharePoolDeviceBlockReasonLabel_(shared.poolMeta.blockReason)
        : domainSlotStatusReasonName(shared.reason);
    return out;
}

const WaveshareIoSummaryState* waveshareFindIoSummaryState_(const WaveshareIoSummaryState* states,
                                                           size_t stateCount,
                                                           DomainSlotId domainSlot)
{
    if (!states) return nullptr;
    for (size_t i = 0U; i < stateCount; ++i) {
        if (states[i].domainSlot == domainSlot) return &states[i];
    }
    return nullptr;
}

struct WaveshareBindingPortState {
    IoId ioId = IO_ID_INVALID;
    uint32_t tsMs = 0U;
    char valueText[32] = {0};
    uint8_t state = IO_RUNTIME_SLEEPING;
    uint8_t reason = IO_RUNTIME_REASON_NONE;
    bool bound = false;
    bool valueOk = false;
};

void waveshareCollectBindingPortStates_(const IOServiceV2* ioSvc,
                                        WaveshareBindingPortState* states,
                                        size_t stateCount)
{
    using namespace Profiles::Waveshare::IoLayout;
    if (!states || stateCount == 0U || !ioSvc || !ioSvc->count || !ioSvc->idAt || !ioSvc->meta) return;

    if (ioSvc->bindingPortStatus) {
        for (size_t portIndex = 0U; portIndex < stateCount; ++portIndex) {
            IoRuntimeStatus runtime{};
            if (ioSvc->bindingPortStatus(ioSvc->ctx, kBindingPorts[portIndex].portId, &runtime) != IO_OK) continue;
            states[portIndex].state = runtime.state;
            states[portIndex].reason = runtime.reason;
        }
    }

    const uint8_t endpointCount = ioSvc->count(ioSvc->ctx);
    for (uint8_t i = 0U; i < endpointCount; ++i) {
        IoId ioId = IO_ID_INVALID;
        if (ioSvc->idAt(ioSvc->ctx, i, &ioId) != IO_OK) continue;

        IoEndpointMeta meta{};
        if (ioSvc->meta(ioSvc->ctx, ioId, &meta) != IO_OK) continue;
        const IOBindingPortSpec* port = waveshareFindPortForMeta_(meta);
        if (!port) continue;

        const size_t portIndex = (size_t)(port - kBindingPorts);
        if (portIndex >= stateCount || states[portIndex].bound) continue;

        WaveshareBindingPortState& state = states[portIndex];
        state.bound = true;
        state.ioId = ioId;

        IoRuntimeStatus runtime{};
        if (ioSvc->runtimeStatus && ioSvc->runtimeStatus(ioSvc->ctx, ioId, &runtime) == IO_OK) {
            state.state = runtime.state;
            state.reason = runtime.reason;
            if (runtime.state != IO_RUNTIME_ACTIVE) continue;
        }

        IoValue value{};
        if (!ioSvc->readValue || ioSvc->readValue(ioSvc->ctx, ioId, &value) != IO_OK || !value.valid) {
            state.state = IO_RUNTIME_ERROR;
            state.reason = IO_RUNTIME_REASON_READ_FAILED;
            continue;
        }
        state.valueOk = true;
        state.state = IO_RUNTIME_ACTIVE;
        state.reason = IO_RUNTIME_REASON_NONE;
        state.tsMs = value.tsMs;
        waveshareFormatIoValue_(meta, value, state.valueText, sizeof(state.valueText));
    }
}

void wavesharePrintPoolDeviceJson_(Print& response, const WaveshareIoSummaryState& state)
{
    if (!state.hasPoolDevice) {
        response.print("null");
        return;
    }
    response.print("{\"slot\":");
    response.print((unsigned)state.poolMeta.slot);
    response.print(",\"label\":");
    printJsonEscaped_(response, state.poolMeta.label);
    response.print(",\"enabled\":");
    response.print(state.poolMeta.enabled ? "true" : "false");
    response.print(",\"actual_on\":");
    response.print(state.poolActualOn ? "true" : "false");
    response.print(",\"interlock_state\":");
    response.print(static_cast<unsigned>(state.poolMeta.interlockState));
    response.print(",\"block_code\":");
    response.print(static_cast<unsigned>(state.poolMeta.blockReason));
    response.print(",\"block_reason\":");
    printJsonEscaped_(response, wavesharePoolDeviceBlockReasonLabel_(state.poolMeta.blockReason));
    response.print(",\"control\":");
    StaticJsonDocument<512> control;
    writeActuatorControlJson(control, state.poolMeta.control);
    serializeJson(control, response);
    response.print("}");
}

// Cablage IOSlots enumerates real IO endpoints, not just PoolDomain bindings.
// Walk the stable logical ranges in ConfigStore order, preserving all IoIds.
template <typename Visit>
void waveshareForEachIoEndpoint_(const IOServiceV2* ioSvc, Visit visit)
{
    if (!ioSvc || !ioSvc->meta) return;
    struct Family { IoId base; uint8_t count; const char* kind; };
    const Family families[] = {
        {IO_ID_AI_BASE, (uint8_t)Limits::Io::MaxAnalogEndpoints, "analog_in"},
        {IO_ID_DI_BASE, (uint8_t)Limits::Io::MaxDigitalInputs, "digital_in"},
        {IO_ID_DO_BASE, (uint8_t)Limits::Io::MaxDigitalOutputs, "digital_out"},
    };
    for (const Family& family : families) {
        for (uint8_t slot = 0U; slot < family.count; ++slot) {
            const IoId ioId = (IoId)(family.base + slot);
            IoEndpointMeta meta{};
            if (ioSvc->meta(ioSvc->ctx, ioId, &meta) != IO_OK) continue;
            visit(ioId, slot, family.kind, meta);
        }
    }
}

DomainSlotId waveshareDomainForIoEndpoint_(IoId ioId)
{
    for (const DomainIoSlotBinding& binding : PoolDomain::kDomainIoSlots) {
        if (ioIdFromSlot(binding.ioSlot) == ioId) return binding.domainSlot;
    }
    return DOMAIN_SLOT_INVALID;
}

struct WaveshareIoResponseSnapshot {
    static constexpr size_t kBindingPortCount =
        sizeof(Profiles::Waveshare::IoLayout::kBindingPorts) /
        sizeof(Profiles::Waveshare::IoLayout::kBindingPorts[0]);
    static constexpr size_t kDomainSlotCount =
        sizeof(PoolDomain::kDomainSlots) / sizeof(PoolDomain::kDomainSlots[0]);

    WaveshareBindingPortState bindingStates[kBindingPortCount]{};
    WaveshareIoSummaryState domainStates[kDomainSlotCount]{};
    uint16_t bindingActive = 0U;
    uint16_t bindingManuallyDisabled = 0U;
    uint16_t bindingError = 0U;
    uint16_t bindingHidden = 0U;
    uint16_t ioTotal = 0U;
    uint16_t ioActive = 0U;
    uint16_t ioManuallyDisabled = 0U;
    uint16_t ioError = 0U;
    uint16_t ioHidden = 0U;
    DomainStatusSummary domainSummary{};
    uint8_t driverActive[11] = {0};
    uint8_t driverManuallyDisabled[11] = {0};
    uint8_t driverError[11] = {0};
    uint8_t driverHidden[11] = {0};
};

void waveshareCollectIoResponseSnapshot_(const IOServiceV2* ioSvc,
                                         const DomainStatusService* domainStatusSvc,
                                         WaveshareIoResponseSnapshot& snapshot)
{
    waveshareCollectBindingPortStates_(ioSvc,
                                       snapshot.bindingStates,
                                       WaveshareIoResponseSnapshot::kBindingPortCount);
    for (const WaveshareBindingPortState& state : snapshot.bindingStates) {
        if (state.state == IO_RUNTIME_ACTIVE) ++snapshot.bindingActive;
        else if (state.state == IO_RUNTIME_MANUALLY_DISABLED) ++snapshot.bindingManuallyDisabled;
        else if (state.state == IO_RUNTIME_ERROR) ++snapshot.bindingError;
        else if (state.state == IO_RUNTIME_HIDDEN) ++snapshot.bindingHidden;
    }

    snapshot.domainSummary.total = (uint16_t)WaveshareIoResponseSnapshot::kDomainSlotCount;
    for (size_t i = 0U; i < WaveshareIoResponseSnapshot::kDomainSlotCount; ++i) {
        const DomainSlotPreset& preset = PoolDomain::kDomainSlots[i];
        WaveshareIoSummaryState& state = snapshot.domainStates[i];
        state = waveshareIoSummaryStateForSlot_(domainStatusSvc, preset.id);
        if (state.active) ++snapshot.domainSummary.active;
        else if (state.manuallyDisabled) ++snapshot.domainSummary.manuallyDisabled;
        else if (state.errorState) ++snapshot.domainSummary.error;
        else if (state.hidden) ++snapshot.domainSummary.hidden;
        else ++snapshot.domainSummary.sleeping;
    }

    // Count all exposed endpoints, including i08-i15 and a06-a23.
    waveshareForEachIoEndpoint_(ioSvc, [&](IoId ioId, uint8_t, const char*, const IoEndpointMeta& meta) {
        ++snapshot.ioTotal;
        IoRuntimeStatus runtime{};
        if (!ioSvc->runtimeStatus ||
            ioSvc->runtimeStatus(ioSvc->ctx, ioId, &runtime) != IO_OK) return;
        const uint8_t backend = meta.backend;
        if (runtime.state == IO_RUNTIME_ACTIVE) {
            ++snapshot.ioActive;
            if (backend < 11U) ++snapshot.driverActive[backend];
        } else if (runtime.state == IO_RUNTIME_MANUALLY_DISABLED) {
            ++snapshot.ioManuallyDisabled;
            if (backend < 11U) ++snapshot.driverManuallyDisabled[backend];
        } else if (runtime.state == IO_RUNTIME_HIDDEN) {
            ++snapshot.ioHidden;
            if (backend < 11U) ++snapshot.driverHidden[backend];
        } else if (runtime.state == IO_RUNTIME_ERROR) {
            ++snapshot.ioError;
            if (backend < 11U) ++snapshot.driverError[backend];
        }
    });
}

void wavesharePrintBindingResolutionJson_(Print& response, const IoEndpointMeta& meta)
{
    response.print(",\"source_value\":");
    response.print((unsigned)meta.sourceValue);
    response.print(",\"configured_source_value\":");
    response.print((unsigned)meta.configuredSourceValue);
    response.print(",\"primary_binding_port\":");
    response.print((unsigned)meta.bindingConfig.primaryPort);
    response.print(",\"secondary_binding_port\":");
    response.print((unsigned)meta.bindingConfig.secondaryPort);
    response.print(",\"resolved_binding_port\":");
    response.print((unsigned)meta.bindingPort);
    response.print(",\"binding_selection\":");
    printJsonEscaped_(response, meta.bindingResolution.selection == IOBindingSelection::Primary ? "primary" :
                               meta.bindingResolution.selection == IOBindingSelection::Secondary ? "secondary" : "none");
    response.print(",\"binding_reason\":");
    printJsonEscaped_(response, ioBindingReasonName(meta.bindingResolution.reason));
    response.print(",\"binding_restart_required\":");
    const auto& boot = meta.bindingResolution.bootConfig;
    const bool pending = meta.sourceValue != meta.configuredSourceValue ||
                         (meta.sourceValue == 0xFFFFu && (boot.primaryPort != meta.bindingConfig.primaryPort ||
                         boot.secondaryPort != meta.bindingConfig.secondaryPort));
    response.print(pending ? "true" : "false");
}

void wavesharePrintIoSlotTopologyJson_(Print& response,
                                       const WaveshareIoSummaryState& state,
                                       const DomainIoSlotBinding& binding,
                                       const DomainSlotPreset* domainPreset)
{
    response.print("{\"io_slot\":");
    printJsonEscaped_(response, waveshareIoSlotKindLabel_(ioSlotKind(binding.ioSlot)));
    response.print(",\"io_slot_index\":");
    response.print((unsigned)ioSlotIndex(binding.ioSlot));
    response.print(",\"io_id\":");
    response.print((unsigned)ioIdFromSlot(binding.ioSlot));
    response.print(",\"io_id_label\":");
    printJsonEscaped_(response, "");
    response.print(",\"domain_slot_id\":");
    response.print((unsigned)binding.domainSlot);
    response.print(",\"kind\":");
    printJsonEscaped_(response, waveshareIoSlotKindLabel_(ioSlotKind(binding.ioSlot)));
    const IOBindingPortSpec* port = state.hasMeta ? waveshareFindPortForMeta_(state.meta) : nullptr;
    uint8_t portBackend = IO_BACKEND_GPIO;
    uint8_t portChannel = 0U;
    const bool hasPort = port && waveshareIoPortBackendChannel_(*port, portBackend, portChannel);
    response.print(",\"driver\":");
    printJsonEscaped_(response, hasPort ? waveshareIoBackendLabel_(portBackend) : "");
    response.print(",\"channel\":");
    if (hasPort) response.print((unsigned)portChannel);
    else response.print("null");
    response.print(",\"binding_port\":");
    response.print(port ? (unsigned)port->portId : 0U);
    if (state.hasMeta) wavesharePrintBindingResolutionJson_(response, state.meta);
    response.print(",\"label\":");
    printJsonEscaped_(response, domainPreset && domainPreset->displayName ? domainPreset->displayName : "");
    response.print(",\"config_name\":");
    printJsonEscaped_(response, state.hasMeta ? state.meta.name : "");
    response.print("}");
}

void wavesharePrintIoSlotRuntimeJson_(Print& response,
                                      const WaveshareIoSummaryState& state,
                                      const DomainIoSlotBinding& binding)
{
    char valueText[32] = {0};
    if (state.hasValue) waveshareFormatIoValue_(state.meta, state.value, valueText, sizeof(valueText));
    response.print("{\"domain_slot_id\":");
    response.print((unsigned)binding.domainSlot);
    response.print(",\"io_slot\":");
    printJsonEscaped_(response, waveshareIoSlotKindLabel_(ioSlotKind(binding.ioSlot)));
    response.print(",\"io_slot_index\":");
    response.print((unsigned)ioSlotIndex(binding.ioSlot));
    response.print(",\"io_id\":");
    response.print((unsigned)ioIdFromSlot(binding.ioSlot));
    if (state.hasMeta) wavesharePrintBindingResolutionJson_(response, state.meta);
    response.print(",\"state\":");
    printJsonEscaped_(response, domainSlotRuntimeStateName(state.state));
    response.print(",\"last_value\":");
    printJsonEscaped_(response, valueText[0] != '\0' ? valueText : "-");
    response.print(",\"ts_ms\":");
    response.print(state.hasValue ? (unsigned long)state.value.tsMs : 0UL);
    response.print(",\"reason\":");
    printJsonEscaped_(response, state.reason);
    response.print(",\"error\":");
    printJsonEscaped_(response, state.errorState ? state.reason : "");
    response.print(",\"pool_device\":");
    wavesharePrintPoolDeviceJson_(response, state);
    response.print("}");
}

void buildWaveshareIoTopologyResponse_(Print& response,
                                       const WaveshareIoResponseSnapshot& snapshot,
                                       uint32_t revision,
                                       const IOServiceV2* ioSvc)
{
    using namespace Profiles::Waveshare::IoLayout;
    response.print("{\"ok\":true,\"schema\":4,\"revision\":");
    response.print((unsigned long)revision);
    response.print(",\"binding_ports\":[");
    bool first = true;
    for (size_t portIndex = 0U; portIndex < WaveshareIoResponseSnapshot::kBindingPortCount; ++portIndex) {
        const IOBindingPortSpec& spec = kBindingPorts[portIndex];
        uint8_t backend = IO_BACKEND_GPIO;
        uint8_t channel = 0U;
        (void)waveshareIoPortBackendChannel_(spec, backend, channel);
        if (!first) response.print(',');
        response.print("{\"port_id\":");
        response.print((unsigned)spec.portId);
        response.print(",\"board_port\":");
        printJsonEscaped_(response, spec.boardLabel ? spec.boardLabel : "");
        response.print(",\"kind\":");
        printJsonEscaped_(response, waveshareIoPortKindLabel_(spec.kind));
        response.print(",\"direction\":");
        printJsonEscaped_(response, waveshareIoPortDirectionLabel_(spec.kind));
        response.print(",\"driver\":");
        printJsonEscaped_(response, waveshareIoBackendLabel_(backend));
        response.print(",\"channel\":");
        response.print((unsigned)channel);
        response.print("}");
        first = false;
    }

    response.print("],\"io_slots\":[");
    first = true;
    waveshareForEachIoEndpoint_(ioSvc, [&](IoId ioId, uint8_t slot, const char* kind, const IoEndpointMeta& meta) {
        if (!first) response.print(',');
        first = false;
        const DomainSlotId domainId = waveshareDomainForIoEndpoint_(ioId);
        const DomainSlotPreset* preset = domainId == DOMAIN_SLOT_INVALID
            ? nullptr : waveshareFindDomainSlotPreset_(domainId);
        const IOBindingPortSpec* port = waveshareFindPortForMeta_(meta);
        uint8_t backend = IO_BACKEND_GPIO;
        uint8_t channel = 0U;
        const bool hasPort = port && waveshareIoPortBackendChannel_(*port, backend, channel);
        response.print("{\"io_slot\":");
        printJsonEscaped_(response, kind);
        response.print(",\"io_slot_index\":");
        response.print((unsigned)slot);
        response.print(",\"io_id\":");
        response.print((unsigned)ioId);
        response.print(",\"domain_slot_id\":");
        response.print((unsigned)domainId);
        response.print(",\"kind\":");
        printJsonEscaped_(response, kind);
        response.print(",\"driver\":");
        printJsonEscaped_(response, hasPort ? waveshareIoBackendLabel_(backend) : "");
        response.print(",\"channel\":");
        if (hasPort) response.print((unsigned)channel);
        else response.print("null");
        response.print(",\"binding_port\":");
        response.print(port ? (unsigned)port->portId : 0U);
        wavesharePrintBindingResolutionJson_(response, meta);
        response.print(",\"label\":");
        printJsonEscaped_(response, preset && preset->displayName ? preset->displayName : "");
        response.print(",\"config_name\":");
        printJsonEscaped_(response, meta.name);
        response.print("}");
    });

    response.print("],\"domain_slots\":[");
    first = true;
    for (size_t i = 0U; i < WaveshareIoResponseSnapshot::kDomainSlotCount; ++i) {
        const DomainSlotPreset& preset = PoolDomain::kDomainSlots[i];
        const DomainIoSlotBinding* binding = waveshareFindDomainBinding_(preset.id);
        const IoSlotId ioSlot = binding ? binding->ioSlot : IO_SLOT_INVALID;
        const WaveshareIoSummaryState& state = snapshot.domainStates[i];
        if (!first) response.print(',');
        response.print("{\"domain_slot_id\":");
        response.print((unsigned)preset.id);
        response.print(",\"endpoint_id\":");
        printJsonEscaped_(response, preset.endpointId ? preset.endpointId : "");
        response.print(",\"io_name\":");
        printJsonEscaped_(response, state.hasMeta ? state.meta.name : "");
        response.print(",\"display_name\":");
        printJsonEscaped_(response, preset.displayName ? preset.displayName : "");
        response.print(",\"slot_kind\":");
        printJsonEscaped_(response, waveshareIoSlotKindLabel_(preset.slotKind));
        response.print(",\"io_slot\":");
        printJsonEscaped_(response, ioSlot == IO_SLOT_INVALID ? "" : waveshareIoSlotKindLabel_(ioSlotKind(ioSlot)));
        response.print(",\"io_slot_index\":");
        response.print(ioSlot == IO_SLOT_INVALID ? 0U : (unsigned)ioSlotIndex(ioSlot));
        response.print("}");
        first = false;
    }
    response.print("]}");
}

void buildWaveshareIoRuntimeResponse_(Print& response,
                                      const WaveshareIoResponseSnapshot& snapshot,
                                      uint32_t topologyRevision,
                                      const IOServiceV2* ioSvc)
{
    using namespace Profiles::Waveshare::IoLayout;
    response.print("{\"ok\":true,\"schema\":4,\"topology_revision\":");
    response.print((unsigned long)topologyRevision);
    response.print(",\"summary\":{");
    response.print("\"binding_ports_total\":");
    response.print((unsigned)WaveshareIoResponseSnapshot::kBindingPortCount);
    response.print(",\"binding_ports_active\":");
    response.print((unsigned)snapshot.bindingActive);
    response.print(",\"binding_ports_manually_disabled\":");
    response.print((unsigned)snapshot.bindingManuallyDisabled);
    response.print(",\"binding_ports_hidden\":");
    response.print((unsigned)snapshot.bindingHidden);
    response.print(",\"binding_ports_error\":");
    response.print((unsigned)snapshot.bindingError);
    response.print(",\"io_slots_total\":");
    response.print((unsigned)snapshot.ioTotal);
    response.print(",\"io_slots_active\":");
    response.print((unsigned)snapshot.ioActive);
    response.print(",\"io_slots_manually_disabled\":");
    response.print((unsigned)snapshot.ioManuallyDisabled);
    response.print(",\"io_slots_hidden\":");
    response.print((unsigned)snapshot.ioHidden);
    response.print(",\"io_slots_error\":");
    response.print((unsigned)snapshot.ioError);
    response.print(",\"domain_slots_total\":");
    response.print((unsigned)(sizeof(PoolDomain::kDomainSlots) / sizeof(PoolDomain::kDomainSlots[0])));
    response.print(",\"domain_slots_active\":");
    response.print((unsigned)snapshot.domainSummary.active);
    response.print(",\"domain_slots_manually_disabled\":");
    response.print((unsigned)snapshot.domainSummary.manuallyDisabled);
    response.print(",\"domain_slots_hidden\":");
    response.print((unsigned)snapshot.domainSummary.hidden);
    response.print(",\"domain_slots_error\":");
    response.print((unsigned)snapshot.domainSummary.error);
    response.print(",\"error_slots\":");
    response.print((unsigned)snapshot.domainSummary.error);
    response.print("},\"drivers\":[");
    bool first = true;
    for (uint8_t backend = 0U; backend < 11U; ++backend) {
        if (snapshot.driverActive[backend] == 0U &&
            snapshot.driverManuallyDisabled[backend] == 0U &&
            snapshot.driverError[backend] == 0U &&
            snapshot.driverHidden[backend] == 0U) continue;
        if (!first) response.print(',');
        response.print("{\"driver\":");
        printJsonEscaped_(response, waveshareIoBackendLabel_(backend));
        response.print(",\"active_slots\":");
        response.print((unsigned)snapshot.driverActive[backend]);
        response.print(",\"manually_disabled_slots\":");
        response.print((unsigned)snapshot.driverManuallyDisabled[backend]);
        response.print(",\"hidden_slots\":");
        response.print((unsigned)snapshot.driverHidden[backend]);
        response.print(",\"error_slots\":");
        response.print((unsigned)snapshot.driverError[backend]);
        response.print("}");
        first = false;
    }

    response.print("],\"binding_ports\":[");
    first = true;
    for (size_t portIndex = 0U; portIndex < WaveshareIoResponseSnapshot::kBindingPortCount; ++portIndex) {
        const IOBindingPortSpec& spec = kBindingPorts[portIndex];
        const WaveshareBindingPortState& state = snapshot.bindingStates[portIndex];
        if (!first) response.print(',');
        response.print("{\"port_id\":");
        response.print((unsigned)spec.portId);
        response.print(",\"io_id\":");
        response.print(state.bound ? (unsigned)state.ioId : (unsigned)IO_ID_INVALID);
        response.print(",\"io_id_label\":");
        printJsonEscaped_(response, state.bound ? "" : "Non affecte");
        response.print(",\"state\":");
        printJsonEscaped_(response, ioRuntimeStateName(state.state));
        response.print(",\"reason\":");
        printJsonEscaped_(response, ioRuntimeReasonName(state.reason));
        response.print(",\"last_value\":");
        printJsonEscaped_(response, state.valueOk ? state.valueText : "-");
        response.print(",\"ts_ms\":");
        response.print(state.valueOk ? (unsigned long)state.tsMs : 0UL);
        response.print("}");
        first = false;
    }

    response.print("],\"io_slots\":[");
    first = true;
    waveshareForEachIoEndpoint_(ioSvc, [&](IoId ioId, uint8_t slot, const char* kind, const IoEndpointMeta& meta) {
        if (!first) response.print(',');
        first = false;
        IoRuntimeStatus runtime{};
        const bool hasRuntime = ioSvc->runtimeStatus &&
            ioSvc->runtimeStatus(ioSvc->ctx, ioId, &runtime) == IO_OK;
        IoValue value{};
        const bool hasValue = hasRuntime && runtime.state == IO_RUNTIME_ACTIVE &&
            ioSvc->readValue && ioSvc->readValue(ioSvc->ctx, ioId, &value) == IO_OK && value.valid;
        char valueText[32]{};
        if (hasValue) waveshareFormatIoValue_(meta, value, valueText, sizeof(valueText));
        response.print("{\"io_id\":");
        response.print((unsigned)ioId);
        response.print(",\"domain_slot_id\":");
        response.print((unsigned)waveshareDomainForIoEndpoint_(ioId));
        response.print(",\"io_slot\":");
        printJsonEscaped_(response, kind);
        response.print(",\"io_slot_index\":");
        response.print((unsigned)slot);
        wavesharePrintBindingResolutionJson_(response, meta);
        response.print(",\"state\":");
        printJsonEscaped_(response, hasRuntime ? ioRuntimeStateName(runtime.state) : "sleeping");
        response.print(",\"reason\":");
        printJsonEscaped_(response, hasRuntime ? ioRuntimeReasonName(runtime.reason) : "not_ready");
        response.print(",\"last_value\":");
        printJsonEscaped_(response, hasValue ? valueText : "-");
        response.print(",\"ts_ms\":");
        response.print(hasValue ? (unsigned long)value.tsMs : 0UL);
        response.print(",\"error\":");
        printJsonEscaped_(response, hasRuntime && runtime.state == IO_RUNTIME_ERROR
            ? ioRuntimeReasonName(runtime.reason) : "");
        response.print("}");
    });

    response.print("],\"domain_slots\":[");
    first = true;
    for (size_t i = 0U; i < WaveshareIoResponseSnapshot::kDomainSlotCount; ++i) {
        const DomainSlotPreset& preset = PoolDomain::kDomainSlots[i];
        if (!first) response.print(',');
        const WaveshareIoSummaryState& state = snapshot.domainStates[i];
        char valueText[32] = {0};
        if (state.hasValue) waveshareFormatIoValue_(state.meta, state.value, valueText, sizeof(valueText));
        response.print("{\"domain_slot_id\":");
        response.print((unsigned)preset.id);
        response.print(",\"state\":");
        printJsonEscaped_(response, domainSlotRuntimeStateName(state.state));
        response.print(",\"reason\":");
        printJsonEscaped_(response, state.reason);
        response.print(",\"last_value\":");
        printJsonEscaped_(response, valueText[0] != '\0' ? valueText : "-");
        response.print(",\"pool_device\":");
        wavesharePrintPoolDeviceJson_(response, state);
        response.print("}");
        first = false;
    }

    response.print("],\"error_slots\":[");
    first = true;
    for (size_t i = 0U; i < WaveshareIoResponseSnapshot::kDomainSlotCount; ++i) {
        const DomainSlotPreset& preset = PoolDomain::kDomainSlots[i];
        const DomainIoSlotBinding* binding = waveshareFindDomainBinding_(preset.id);
        const IoSlotId ioSlot = binding ? binding->ioSlot : IO_SLOT_INVALID;
        const WaveshareIoSummaryState& state = snapshot.domainStates[i];
        if (!state.errorState) continue;
        if (!first) response.print(',');
        response.print("{\"domain_slot_id\":");
        response.print((unsigned)preset.id);
        response.print(",\"label\":");
        printJsonEscaped_(response, preset.displayName ? preset.displayName : "");
        response.print(",\"io_slot\":");
        printJsonEscaped_(response, ioSlot == IO_SLOT_INVALID ? "" : waveshareIoSlotKindLabel_(ioSlotKind(ioSlot)));
        response.print(",\"error\":");
        printJsonEscaped_(response, state.errorState ? state.reason : "");
        response.print("}");
        first = false;
    }
    response.print("]}");
}

bool waveshareReadAlarmDashboardSlotState_(const AlarmService* alarmSvc,
                                          uint16_t alarmId,
                                          WaveshareAlarmDashboardSlotState& out)
{
    out = WaveshareAlarmDashboardSlotState{};
    if (!alarmSvc || !alarmSvc->buildAlarmState || alarmId == 0U) return false;

    char stateJson[144] = {0};
    if (!alarmSvc->buildAlarmState(alarmSvc->ctx, (AlarmId)alarmId, stateJson, sizeof(stateJson))) return false;

    StaticJsonDocument<192> doc;
    if (deserializeJson(doc, stateJson)) return false;
    out.available = true;
    out.latched = (doc["a"] | 0U) != 0U;
    out.resettable = alarmSvc->isResettable &&
                     alarmSvc->isResettable(alarmSvc->ctx, (AlarmId)alarmId);
    const uint8_t condition = doc["c"] | 2U;
    out.conditionKnown = condition != (uint8_t)AlarmCondState::Unknown;
    out.conditionTrue = condition == (uint8_t)AlarmCondState::True;
    if (doc.containsKey("lc")) {
        out.lastChangeValid = true;
        out.lastChangeMs = doc["lc"] | 0U;
    }
    return true;
}

void sendWaveshareDashboardSlotsResponse_(Print& response,
                                         bool& firstSlot,
                                         DataStore* dataStore,
                                         ConfigStore* cfgStore,
                                         const AlarmService* alarmSvc,
                                         const IOServiceV2* ioSvc,
                                         const PoolConfigurationService* poolCfgSvc,
                                         const char* webSelectionCsv,
                                         const char* webPresentationJson)
{
    // Existing installations without per-item styling need no JSON pool.
    const bool hasPresentation = webPresentationJson && webPresentationJson[0] != '\0';
    SpiRamJsonDocument presentationDoc(hasPresentation ? 16384 : 0U);
    const bool presentationOk = hasPresentation && presentationDoc.capacity() >= 16384 &&
        !deserializeJson(presentationDoc, webPresentationJson) &&
        presentationDoc.is<JsonArrayConst>() &&
        webValidatePresentationEntries_(presentationDoc.as<JsonArrayConst>(), nullptr, 0U);
    JsonArrayConst presentations = presentationOk
        ? presentationDoc.as<JsonArrayConst>() : JsonArrayConst();
    RuntimeUiId selected[kWebDashboardMaxSensorSelections] = {};
    size_t selectedCount = 0U;
    if (!webParseSensorSelection_(webSelectionCsv, selected,
                                  kWebDashboardMaxSensorSelections, selectedCount)) return;
    WaveshareRuntimeContext ctx{};
    for (size_t i = 0U; i < selectedCount; ++i) {
        WaveshareDashboardSlotConfig slot{};
        slot.enabled = true;
        slot.runtimeUiId = selected[i];
        slot.colorId = (uint8_t)(i % (sizeof(kWaveshareDashboardColorHex) / sizeof(kWaveshareDashboardColorHex[0])));
        // Preserve the familiar labels and colours for the original TFT defaults.
        // Never consult live TFT slot settings after the Web selection was cloned.
        for (uint8_t legacy = 0U; legacy < kWaveshareDashboardSensorSlotCount; ++legacy) {
            if (kWaveshareDashboardDefaultRuntimeUiIds[legacy] == slot.runtimeUiId) {
                snprintf(slot.label, sizeof(slot.label), "%s", kWaveshareDashboardDefaultLabels[legacy]);
                slot.colorId = kWaveshareDashboardDefaultColorIds[legacy];
                break;
            }
        }

        char label[64] = {0};
        snprintf(label, sizeof(label), "%s", slot.label);
        if (label[0] == '\0' && runtimeDataValueId(slot.runtimeUiId) != VALUE_INVALID) {
            ValueSnapshot value{}; ValueMetadata metadata{};
            if (dataStore) dataStore->values.read(runtimeDataValueId(slot.runtimeUiId), value, &metadata);
            snprintf(label, sizeof(label), "%s", dataValueLabel(runtimeDataValueId(slot.runtimeUiId), metadata));
        }
        if (label[0] == '\0') {
            const uint8_t valueId = runtimeUiValueId(slot.runtimeUiId);
            if ((ModuleId)runtimeUiModuleId(slot.runtimeUiId) == ModuleId::Io &&
                valueId >= IO_RUNTIME_UI_DERIVED_BASE &&
                valueId < IO_RUNTIME_UI_DERIVED_BASE + ValueIds::DerivedCapacity) {
                (void)ioReadDerivedValueName(cfgStore,
                                             (uint8_t)(valueId - IO_RUNTIME_UI_DERIVED_BASE),
                                             label,
                                             sizeof(label));
            }
        }
        if (label[0] == '\0') waveshareDashboardFallbackLabel_(slot.runtimeUiId, label, sizeof(label));

        const char* tileColor = waveshareDashboardColorHex_(slot.colorId, (uint8_t)i);
        char tileMode = 'a'; // one of kWebSondeDisplayModes
        bool customRange = false;
        double customMin = 0.0, customMax = 0.0;
        for (JsonVariantConst entry : presentations) {
            JsonArrayConst item = entry.as<JsonArrayConst>();
            if (item.isNull() || item[0].as<unsigned>() != (unsigned)slot.runtimeUiId) continue;
            const char* friendly = item[1].as<const char*>();
            const char* color = item[2].as<const char*>();
            const char* mode = item[3].as<const char*>();
            // Legacy Web card labels remain in NVS after an update. Upgrade
            // only the previous factory label for this one pressure metric.
            if (friendly && friendly[0]) {
                const char* visibleName =
                    slot.runtimeUiId == makeRuntimeUiId(ModuleId::Io, 6) &&
                    strcmp(friendly, "PSI") == 0 ? "Water Pressure" : friendly;
                snprintf(label, sizeof(label), "%s", visibleName);
            }
            if (color && color[0]) tileColor = color;
            if (mode && mode[0]) tileMode = mode[0];
            if (item.size() == 6U) {
                customMin = item[4].as<double>();
                customMax = item[5].as<double>();
                customRange = true;
            }
            break;
        }

        WaveshareDashboardRuntimeValue runtimeValue{};
        const bool available = slot.enabled &&
                               waveshareReadDashboardRuntimeValue_(dataStore,
                                                                  cfgStore,
                                                                  alarmSvc,
                                                                  ioSvc,
                                                                  poolCfgSvc,
                                                                  slot.runtimeUiId,
                                                                  runtimeValue,
                                                                  ctx);
        runtimeValue.available = available;

        char valueText[40] = {0};
        char unitText[12] = {0};
        waveshareFormatDashboardRuntimeValue_(slot.runtimeUiId,
                                             runtimeValue,
                                             valueText,
                                             sizeof(valueText),
                                             unitText,
                                             sizeof(unitText));

        if (!firstSlot) response.print(',');
        response.print("{\"slot\":");
        response.print((unsigned)i);
        response.print(",\"enabled\":");
        response.print(slot.enabled ? "true" : "false");
        response.print(",\"runtime_ui_id\":");
        response.print((unsigned long)slot.runtimeUiId);
        response.print(",\"label\":");
        printJsonEscaped_(response, label[0] != '\0' ? label : "Mesure");
        response.print(",\"value\":");
        printJsonEscaped_(response, valueText);
        response.print(",\"unit\":");
        printJsonEscaped_(response, unitText);
        response.print(",\"bg_color\":");
        printJsonEscaped_(response, tileColor);
        response.print(",\"display_mode\":");
        char modeText[] = {tileMode, '\0'};
        printJsonEscaped_(response, modeText);
        if (customRange) {
            response.print(",\"range_min\":");
            response.print(customMin, 6);
            response.print(",\"range_max\":");
            response.print(customMax, 6);
        }
        response.print(",\"available\":");
        response.print(available ? "true" : "false");
        response.print("}");
        firstSlot = false;
    }
}

void sendWaveshareAlarmDashboardSlotsResponse_(Print& response,
                                              bool& firstSlot,
                                              ConfigStore* cfgStore,
                                              const AlarmService* alarmSvc)
{
    for (uint8_t i = 0U; i < kWaveshareAlarmDashboardSlotCount; ++i) {
        WaveshareAlarmDashboardSlotConfig slot{};
        waveshareLoadAlarmDashboardSlotConfig_(cfgStore, i, slot);

        char label[32] = {0};
        if (slot.enabled) {
            snprintf(label, sizeof(label), "%s", slot.label);
            if (label[0] == '\0') {
                snprintf(label, sizeof(label), "%s", waveshareAlarmDashboardLabel_(slot.alarmId));
            }
        }

        WaveshareAlarmDashboardSlotState state{};
        const bool available = slot.enabled &&
                               waveshareReadAlarmDashboardSlotState_(alarmSvc, slot.alarmId, state);
        state.available = available;

        if (!firstSlot) response.print(',');
        response.print("{\"slot\":");
        response.print((unsigned)i);
        response.print(",\"enabled\":");
        response.print(slot.enabled ? "true" : "false");
        response.print(",\"alarm_id\":");
        response.print((unsigned)slot.alarmId);
        response.print(",\"label\":");
        printJsonEscaped_(response, label);
        response.print(",\"bg_color\":");
        printJsonEscaped_(response, waveshareDashboardColorHex_(slot.colorId, i));
        response.print(",\"available\":");
        response.print(available ? "true" : "false");
        response.print(",\"latched\":");
        response.print(state.latched ? "true" : "false");
        response.print(",\"resettable\":");
        response.print(state.resettable ? "true" : "false");
        response.print(",\"condition_known\":");
        response.print(state.conditionKnown ? "true" : "false");
        response.print(",\"condition_true\":");
        response.print(state.conditionTrue ? "true" : "false");
        response.print(",\"since_ms\":");
        if (state.lastChangeValid) {
            response.print((unsigned long)(uint32_t)(millis() - state.lastChangeMs));
        } else {
            response.print("null");
        }
        response.print("}");
        firstSlot = false;
    }
}


bool parseRuntimeUiIdsCsv_(const char* raw, RuntimeUiId* idsOut, size_t capacity, size_t& countOut)
{
    countOut = 0U;
    if (!raw || !idsOut || capacity == 0U) return false;

    uint32_t current = 0U;
    bool hasDigit = false;

    auto flushCurrent = [&]() -> bool {
        if (!hasDigit) return true;
        if (countOut >= capacity || current == 0U || current > 65535U) return false;
        idsOut[countOut++] = (RuntimeUiId)current;
        current = 0U;
        hasDigit = false;
        return true;
    };

    for (const char* p = raw; *p != '\0'; ++p) {
        const char ch = *p;
        if (ch >= '0' && ch <= '9') {
            hasDigit = true;
            current = (current * 10U) + (uint32_t)(ch - '0');
            if (current > 65535U) return false;
            continue;
        }
        if (ch == ',' || ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            if (ch == ',') {
                if (!flushCurrent()) return false;
            }
            continue;
        }
        return false;
    }

    return flushCurrent() && countOut > 0U;
}

bool dashboardSlotDegreeCUnit_(const char* unit)
{
    if (!unit || unit[0] == '\0') return false;
    if ((uint8_t)unit[0] == 0xB0 && unit[1] == 'C' && unit[2] == '\0') return true;
    return (uint8_t)unit[0] == 0xC2 && (uint8_t)unit[1] == 0xB0 && unit[2] == 'C' && unit[3] == '\0';
}


struct HttpLatencyScope {
#if FLOW_PERFORMANCE_DIAGNOSTICS
    AsyncWebServerRequest* req;
    const char* route;
    uint32_t startUs;
    uint32_t infoMs;
    uint32_t warnMs;
#endif
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
    HeapForensicSnapshot startHeap;
#endif

    HttpLatencyScope(AsyncWebServerRequest* request,
                     const char* routePath,
                     uint32_t infoThresholdMs = kHttpLatencyInfoMs,
                     uint32_t warnThresholdMs = kHttpLatencyWarnMs)
#if FLOW_PERFORMANCE_DIAGNOSTICS
        : req(request),
          route(routePath),
          startUs(micros()),
          infoMs(infoThresholdMs),
          warnMs((warnThresholdMs > infoThresholdMs) ? warnThresholdMs : (infoThresholdMs + 1U))
#endif
    {
#if !FLOW_PERFORMANCE_DIAGNOSTICS
        (void)request;
        (void)routePath;
        (void)infoThresholdMs;
        (void)warnThresholdMs;
#endif
        if (gHttpActivityHook) {
            gHttpActivityHook(gHttpActivityHookCtx);
        }
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        startHeap = captureHeapForensicSnapshot_();
#endif
    }

    ~HttpLatencyScope()
    {
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        logHttpHeapForensic_(req, route, startUs, startHeap);
#endif
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint32_t elapsedUs = micros() - startUs;
        const uint32_t elapsedMs = elapsedUs / 1000U;
        if (elapsedMs < infoMs) return;

        const char* method = req ? httpMethodName_(req->method()) : "?";
        const uint32_t heapFree = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        const uint32_t heapLargest =
            (uint32_t)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (elapsedMs >= warnMs) {
            LOGW("HTTP slow %s %s latency=%lums heap=%lu largest=%lu",
                 method,
                 route ? route : "?",
                 (unsigned long)elapsedMs,
                 (unsigned long)heapFree,
                 (unsigned long)heapLargest);
        } else {
            LOGI("HTTP %s %s latency=%lums heap=%lu largest=%lu",
                 method,
                 route ? route : "?",
                 (unsigned long)elapsedMs,
                 (unsigned long)heapFree,
                 (unsigned long)heapLargest);
        }
#endif
    }
};

const UartSpec* webBridgeUartSpec_(const BoardSpec& board)
{
    return boardFindUart(board, "bridge");
}
} // namespace

static const char kWebInterfaceFallbackPage[] PROGMEM = R"HTML(
<!doctype html>
<html lang="fr">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>flow.io Rescue</title>
<style>
  :root { color-scheme: dark; --bg:#07111f; --panel:#101c2f; --panel2:#13243b; --line:#29415f; --text:#edf4ff; --muted:#a9bad2; --accent:#41c7b7; --warn:#ffd166; --bad:#ff7b8a; }
  * { box-sizing: border-box; }
  body { margin: 0; background: var(--bg); color: var(--text); font-family: Arial, Helvetica, sans-serif; }
  header { padding: 18px 16px 14px; border-bottom: 1px solid var(--line); background: #0a1728; }
  main { width: min(980px, 100%); margin: 0 auto; padding: 14px; }
  h1 { margin: 0; font-size: 24px; letter-spacing: 0; }
  h2 { margin: 0 0 12px; font-size: 17px; }
  p { margin: 8px 0 0; color: var(--muted); line-height: 1.45; }
  .grid { display: grid; grid-template-columns: repeat(auto-fit, minmax(270px, 1fr)); gap: 12px; }
  section { background: var(--panel); border: 1px solid var(--line); border-radius: 6px; padding: 14px; }
  label { display: block; margin: 10px 0 4px; color: var(--muted); font-size: 13px; }
  input, select { width: 100%; min-height: 38px; border: 1px solid var(--line); border-radius: 5px; background: #071422; color: var(--text); padding: 8px 10px; font-size: 15px; }
  input[type="checkbox"] { width: auto; min-height: 0; margin-right: 8px; }
  button { min-height: 38px; border: 1px solid #55d5c8; border-radius: 5px; background: #0c5e58; color: white; padding: 8px 12px; font-size: 14px; font-weight: 700; cursor: pointer; }
  button.secondary { border-color: var(--line); background: var(--panel2); color: var(--text); }
  button.warn { border-color: #d5a530; background: #705316; }
  button:disabled { opacity: .55; cursor: wait; }
  .row { display: flex; gap: 8px; flex-wrap: wrap; margin-top: 12px; }
  .row > * { flex: 1 1 150px; }
  .status { white-space: pre-wrap; word-break: break-word; min-height: 42px; margin-top: 10px; padding: 10px; border-radius: 5px; background: #071422; border: 1px solid #1d314a; color: var(--muted); font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-size: 12px; line-height: 1.4; }
  .ok { color: var(--accent); }
  .bad { color: var(--bad); }
  .note { color: var(--warn); }
  .wide { grid-column: 1 / -1; }
  a { color: #8bdff4; }
</style>
</head>
<body>
<header>
  <h1>flow.io Rescue</h1>
  <p>Console minimale embarquee dans le firmware Waveshare. Elle reste disponible meme si la partition SPIFFS ne contient plus l'interface web.</p>
</header>
<main>
  <section class="wide">
    <h2>Etat</h2>
    <div class="row">
      <button class="secondary" id="refresh" type="button">Rafraichir</button>
      <button class="secondary" id="scan" type="button">Scanner le réseau</button>
      <a href="/webinterface?full=1" style="align-self:center">Essayer l'interface complete</a>
    </div>
    <div class="status" id="status">Chargement...</div>
  </section>

  <div class="grid">
    <section>
      <h2>Réseau Waveshare</h2>
      <label><input id="wifiEnabled" type="checkbox" checked />Activer le réseau station</label>
      <label for="wifiList">Reseaux detectes</label>
      <select id="wifiList"><option value="">Saisie manuelle</option></select>
      <label for="ssid">SSID</label>
      <input id="ssid" autocomplete="off" />
      <label for="pass">Mot de passe</label>
      <input id="pass" type="password" autocomplete="off" />
      <div class="row">
        <button id="saveWifi" type="button">Enregistrer réseau</button>
      </div>
      <div class="status" id="wifiMsg">-</div>
    </section>

    <section>
      <h2>Serveur d'upgrade</h2>
      <label for="host">Hote HTTP</label>
      <input id="host" placeholder="192.168.1.10:8000" autocomplete="off" />
      <label for="basePath">Chemin de base</label>
      <input id="basePath" placeholder="/binary" autocomplete="off" />
      <div class="row">
        <button id="saveFwCfg" type="button">Enregistrer</button>
        <button class="secondary" id="checkManifest" type="button">Manifest</button>
      </div>
      <div class="status" id="fwCfgMsg">-</div>
    </section>

    <section class="wide">
      <h2>Upgrade de secours</h2>
      <p>Renseigner une URL explicite vers l'image a installer.</p>
      <label for="waveshareUrl">URL explicite firmware Waveshare</label>
      <input id="waveshareUrl" placeholder="http://serveur/binary/waveshare.bin" autocomplete="off" />
      <label for="spiffsUrl">URL explicite image SPIFFS</label>
      <input id="spiffsUrl" placeholder="http://serveur/binary/waveshare-spiffs.bin" autocomplete="off" />
      <div class="row">
        <button class="warn" id="updateSpiffs" type="button">Upgrade SPIFFS</button>
        <button class="warn" id="updateWaveshare" type="button">Upgrade Waveshare</button>
      </div>
      <div class="status" id="updateMsg">-</div>
    </section>
  </div>
</main>
<script>
(() => {
  const $ = (id) => document.getElementById(id);
  const status = $("status");
  const wifiMsg = $("wifiMsg");
  const fwCfgMsg = $("fwCfgMsg");
  const updateMsg = $("updateMsg");
  const buttons = Array.from(document.querySelectorAll("button"));

  const setBusy = (busy) => buttons.forEach((b) => { b.disabled = busy; });
  const formBody = (data) => {
    const body = new URLSearchParams();
    Object.keys(data).forEach((k) => {
      if (data[k] !== undefined && data[k] !== null) body.set(k, data[k]);
    });
    return body;
  };
  const api = async (url, options = {}) => {
    const res = await fetch(url, Object.assign({ cache: "no-store" }, options));
    const text = await res.text();
    let json = null;
    try { json = text ? JSON.parse(text) : null; } catch (_) {}
    if (!res.ok || (json && json.ok === false)) {
      const msg = json && json.err ? (json.err.msg || json.err.code || "failed") : (text || res.statusText);
      throw new Error(msg);
    }
    return json || { ok: true, text };
  };
  const put = (node, obj, cls) => {
    node.className = "status" + (cls ? " " + cls : "");
    node.textContent = typeof obj === "string" ? obj : JSON.stringify(obj, null, 2);
  };

  async function refreshAll() {
    setBusy(true);
    try {
      const [meta, net, wifi, fw, fwst] = await Promise.all([
        api("/api/web/meta").catch((e) => ({ ok:false, err:e.message })),
        api("/api/network/mode").catch((e) => ({ ok:false, err:e.message })),
        api("/api/wifi/config").catch((e) => ({ ok:false, err:e.message })),
        api("/api/fwupdate/config").catch((e) => ({ ok:false, err:e.message })),
        api("/api/fwupdate/status").catch((e) => ({ ok:false, err:e.message }))
      ]);
      if (wifi.ok !== false) {
        $("wifiEnabled").checked = wifi.enabled !== false;
        $("ssid").value = wifi.ssid || "";
        $("pass").value = wifi.pass || "";
      }
      if (fw.ok !== false) {
        $("host").value = fw.update_host || "";
        $("basePath").value = fw.update_path || "";
      }
      put(status, { web: meta, network: net, updater: fwst }, "ok");
    } catch (e) {
      put(status, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function scanWifi() {
    setBusy(true);
    try {
      await api("/api/wifi/scan", { method: "POST", body: formBody({ force: "1" }) });
      put(wifiMsg, "Scan lance, attente des resultats...", "note");
      let scan = null;
      let lastErr = null;
      for (let attempt = 0; attempt < 8; ++attempt) {
        try {
          scan = await api("/api/wifi/scan");
          const list = $("wifiList");
          list.innerHTML = '<option value="">Saisie manuelle</option>';
          (scan.networks || []).forEach((net) => {
            const opt = document.createElement("option");
            opt.value = net.ssid || "";
            opt.textContent = `${net.ssid || "<hidden>"} (${net.rssi} dBm)`;
            list.appendChild(opt);
          });
          put(wifiMsg, scan, "ok");
          if (!scan.running && !scan.requested) break;
        } catch (e) {
          lastErr = e;
        }
        await new Promise((resolve) => setTimeout(resolve, 450));
      }
      if (!scan && lastErr) throw lastErr;
    } catch (e) {
      put(wifiMsg, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function saveWifi() {
    setBusy(true);
    try {
      const out = await api("/api/wifi/config", {
        method: "POST",
        body: formBody({
          enabled: $("wifiEnabled").checked ? "1" : "0",
          ssid: $("ssid").value.trim(),
          pass: $("pass").value
        })
      });
      put(wifiMsg, out.reboot_scheduled ? "Réseau enregistre. Redemarrage planifie." : "Réseau enregistre.", "ok");
      await refreshAll();
    } catch (e) {
      put(wifiMsg, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function saveFwConfig() {
    setBusy(true);
    try {
      const out = await api("/api/fwupdate/config", {
        method: "POST",
        body: formBody({
          update_host: $("host").value.trim(),
          update_path: $("basePath").value.trim()
        })
      });
      put(fwCfgMsg, out, "ok");
      await refreshAll();
    } catch (e) {
      put(fwCfgMsg, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function checkManifest() {
    setBusy(true);
    try {
      const started = await api("/api/fwupdate/check", { method: "POST" });
      const requestId = Number(started && started.request_id);
      if (!Number.isFinite(requestId) || requestId <= 0) {
        throw new Error("identifiant de vérification invalide");
      }
      const deadline = Date.now() + 85000;
      let out = null;
      while (Date.now() < deadline) {
        out = await api("/api/fwupdate/check?request_id=" + encodeURIComponent(String(requestId)));
        if (out && out.state === "ready") break;
        if (!out || (out.state !== "queued" && out.state !== "downloading")) {
          throw new Error("état de vérification inattendu");
        }
        await new Promise((resolve) => setTimeout(resolve, 450));
      }
      if (!out || out.state !== "ready") {
        throw new Error("délai de vérification du manifest dépassé");
      }
      put(fwCfgMsg, out, "ok");
    } catch (e) {
      put(fwCfgMsg, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function startUpdate(target) {
    const isSpiffs = target === "spiffs";
    const url = (isSpiffs ? $("spiffsUrl").value : $("waveshareUrl").value).trim();
    const label = isSpiffs ? "SPIFFS" : "Waveshare";
    if (!confirm("Lancer l'upgrade " + label + " ?")) return;
    setBusy(true);
    try {
      const out = await api("/fwupdate/" + target, {
        method: "POST",
        body: formBody(url ? { url } : {})
      });
      put(updateMsg, out, "ok");
      pollStatus();
    } catch (e) {
      put(updateMsg, e.message, "bad");
    } finally {
      setBusy(false);
    }
  }

  async function pollStatus() {
    try {
      const out = await api("/api/fwupdate/status");
      put(updateMsg, out, out.state === "error" ? "bad" : "ok");
      if (out.busy || out.pending || ["queued","downloading","flashing","rebooting"].includes(out.state)) {
        setTimeout(pollStatus, 1500);
      }
    } catch (e) {
      put(updateMsg, e.message, "bad");
    }
  }

  $("wifiList").addEventListener("change", () => {
    if ($("wifiList").value) $("ssid").value = $("wifiList").value;
  });
  $("refresh").addEventListener("click", refreshAll);
  $("scan").addEventListener("click", scanWifi);
  $("saveWifi").addEventListener("click", saveWifi);
  $("saveFwCfg").addEventListener("click", saveFwConfig);
  $("checkManifest").addEventListener("click", checkManifest);
  $("updateSpiffs").addEventListener("click", () => startUpdate("spiffs"));
  $("updateWaveshare").addEventListener("click", () => startUpdate("waveshare"));
  refreshAll();
  pollStatus();
})();
</script>
</body>
</html>
)HTML";

static const char kWebSerialLogPage[] PROGMEM = R"HTML(
<!doctype html>
<html lang="fr">
<head>
<meta charset="utf-8" />
<meta name="viewport" content="width=device-width, initial-scale=1" />
<title>flow.io - Logs locaux</title>
<style>
  :root { color-scheme: dark; }
  html, body { margin: 0; padding: 0; background: #091220; color: #dbeafe; font-family: "SFMono-Regular", Menlo, Monaco, Consolas, monospace; }
  .top { display: flex; align-items: center; justify-content: space-between; gap: 10px; padding: 10px 12px; background: #0f1b2f; border-bottom: 1px solid #1d304f; }
  .status { font-size: 12px; opacity: 0.9; }
  .actions { display: flex; gap: 8px; }
  button, a { border: 1px solid #2b4b78; background: #142742; color: #dbeafe; text-decoration: none; border-radius: 6px; padding: 6px 10px; font-size: 12px; }
  button:hover, a:hover { background: #1d3963; cursor: pointer; }
  #out { white-space: pre-wrap; word-break: break-word; margin: 0; padding: 12px; height: calc(100vh - 56px); overflow: auto; font-size: 12px; line-height: 1.35; }
  .line { display: block; }
  .log-d { color: #93c5fd; }
  .log-i { color: #86efac; }
  .log-w { color: #fde68a; }
  .log-e { color: #fca5a5; font-weight: 600; }
  .log-t { color: #d8b4fe; }
  .ansi-red { color: #f87171; }
  .ansi-green { color: #4ade80; }
  .ansi-yellow { color: #facc15; }
  .ansi-blue { color: #60a5fa; }
  .ansi-magenta { color: #c084fc; }
  .ansi-cyan { color: #22d3ee; }
  .ansi-white { color: #e5e7eb; }
  .ansi-gray { color: #9ca3af; }
</style>
</head>
<body>
  <div class="top">
    <div class="status" id="status">Connexion...</div>
    <div class="actions">
      <button id="bootlog" type="button">Boot</button>
      <button id="runtimelog" type="button">Runtime</button>
      <button id="pause" type="button">Pause</button>
      <button id="clear" type="button">Clear</button>
      <button id="exporttxt" type="button">Exporter TXT</button>
      <a href="/webinterface">Retour UI</a>
    </div>
  </div>
  <pre id="out"></pre>
<script>
(() => {
  const out = document.getElementById('out');
  const status = document.getElementById('status');
  const bootlogBtn = document.getElementById('bootlog');
  const runtimeLogBtn = document.getElementById('runtimelog');
  const pauseBtn = document.getElementById('pause');
  const clearBtn = document.getElementById('clear');
  const exportBtn = document.getElementById('exporttxt');
  let paused = false;
  let ws = null;

  const MAX_LINES = 1200;

  const levelClassFor = (line) => {
    if (line.includes("][E][")) return "log-e";
    if (line.includes("][W][")) return "log-w";
    if (line.includes("][I][")) return "log-i";
    if (line.includes("][D][")) return "log-d";
    if (line.includes("][T][")) return "log-t";
    return "";
  };

  const ansiClassForCode = (code) => {
    if (code === 31) return "ansi-red";
    if (code === 32) return "ansi-green";
    if (code === 33) return "ansi-yellow";
    if (code === 34) return "ansi-blue";
    if (code === 35) return "ansi-magenta";
    if (code === 36) return "ansi-cyan";
    if (code === 37) return "ansi-white";
    if (code === 90) return "ansi-gray";
    return "";
  };

  const appendChunk = (parent, text, cls) => {
    if (!text) return;
    const span = document.createElement("span");
    if (cls) span.className = cls;
    span.textContent = text;
    parent.appendChild(span);
  };

  const appendAnsiAware = (parent, line, baseClass) => {
    const re = /\x1b\[([0-9;]*)m/g;
    let cursor = 0;
    let activeAnsi = "";
    let found = false;
    let m;
    while ((m = re.exec(line)) !== null) {
      found = true;
      const start = m.index;
      appendChunk(parent, line.slice(cursor, start), activeAnsi || baseClass);
      const codes = (m[1] || "0").split(";");
      for (const codeText of codes) {
        const code = Number(codeText || "0");
        if (code === 0) {
          activeAnsi = "";
          continue;
        }
        const mapped = ansiClassForCode(code);
        if (mapped) activeAnsi = mapped;
      }
      cursor = re.lastIndex;
    }
    if (!found) {
      appendChunk(parent, line, baseClass);
      return;
    }
    appendChunk(parent, line.slice(cursor), activeAnsi || baseClass);
  };

  const trimLines = () => {
    while (out.childNodes.length > MAX_LINES) {
      out.removeChild(out.firstChild);
    }
  };

  const append = (line, force = false) => {
    if (paused && !force) return;
    const row = document.createElement("span");
    row.className = "line";
    appendAnsiAware(row, line, levelClassFor(line));
    out.appendChild(row);
    trimLines();
    out.scrollTop = out.scrollHeight;
  };

  const open = () => {
    const scheme = location.protocol === "https:" ? "wss" : "ws";
    ws = new WebSocket(`${scheme}://${location.host}/wslog`);
    ws.onopen = () => { status.textContent = "Connecté à /wslog"; };
    ws.onmessage = (ev) => { append(String(ev.data || "")); };
    ws.onclose = () => {
      status.textContent = "Déconnecté, reconnexion...";
      setTimeout(open, 1200);
    };
    ws.onerror = () => {
      status.textContent = "Erreur WebSocket";
    };
  };

  const loadBootLogs = async () => {
    const limit = 64;
    let offset = 0;
    let loaded = 0;
    let entries = 0;
    let dropped = 0;
    let state = "unknown";
    out.textContent = "";
    paused = true;
    pauseBtn.textContent = "Reprendre";
    bootlogBtn.disabled = true;
    status.textContent = "Boot logs : chargement...";
    try {
      while (true) {
        const response = await fetch(`/api/logs/boot?offset=${encodeURIComponent(offset)}&limit=${limit}`);
        if (!response.ok) throw new Error(`HTTP ${response.status}`);
        const page = await response.json();
        const lines = Array.isArray(page.lines) ? page.lines : [];
        entries = Number(page.entries) || 0;
        dropped = Number(page.dropped) || 0;
        state = String(page.state || "unknown");
        if (offset === 0) {
          append(`===== BOOT LOGS BEGIN - ${entries} lignes disponibles, dropped=${dropped}, state=${state} =====`, true);
        }
        for (const line of lines) append(String(line || ""), true);
        loaded += Number(page.count) || lines.length;
        status.textContent = `Boot logs : ${loaded}/${entries} lignes affichees, ${dropped} perdues, etat=${state}`;
        if (page.complete || page.next == null || Number(page.count) === 0) break;
        offset = Number(page.next);
        if (!Number.isFinite(offset) || offset < 0) break;
        await new Promise((resolve) => setTimeout(resolve, 10));
      }
      append(`===== BOOT LOGS END - ${loaded}/${entries} lignes affichees =====`, true);
      status.textContent = `Boot logs : ${loaded}/${entries} lignes affichees, ${dropped} perdues, etat=${state}`;
    } catch (err) {
      const msg = `Impossible de charger les logs de boot : ${err && err.message ? err.message : String(err)}`;
      append(msg, true);
      status.textContent = msg;
      console.error(err);
    } finally {
      bootlogBtn.disabled = false;
    }
  };

  exportBtn.addEventListener('click', () => {
    // Export exactly the lines currently shown, including boot/runtime history.
    // No extra request or device-side buffer allocation is required.
    const lines = Array.from(out.querySelectorAll('.line'), (node) => node.textContent || '');
    if (!lines.length) {
      status.textContent = "Aucun log à exporter";
      return;
    }
    const blob = new Blob([lines.join('\\n') + '\\n'], { type: 'text/plain;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const link = document.createElement('a');
    const stamp = new Date().toISOString().replace(/[:.]/g, '-');
    link.href = url;
    link.download = 'flowio-logs-' + stamp + '.txt';
    document.body.appendChild(link);
    link.click();
    link.remove();
    setTimeout(() => URL.revokeObjectURL(url), 1000);
  });

  pauseBtn.addEventListener('click', () => {
    paused = !paused;
    pauseBtn.textContent = paused ? "Reprendre" : "Pause";
  });
  bootlogBtn.addEventListener('click', () => {
    loadBootLogs();
  });
  runtimeLogBtn.addEventListener('click', async () => {
    let after = 0;
    let loaded = 0;
    let newest = 0;
    out.textContent = "";
    paused = true;
    pauseBtn.textContent = "Reprendre";
    runtimeLogBtn.disabled = true;
    status.textContent = 'Runtime : chargement de l’historique...';
    try {
      while (true) {
        const throughParam = newest ? `&through=${encodeURIComponent(newest)}` : '';
        const response = await fetch(`/api/logs/runtime?after=${encodeURIComponent(after)}&limit=64${throughParam}`);
        if (!response.ok) throw new Error(`HTTP ${response.status}`);
        const page = await response.json();
        if (!newest) newest = Number(page.newest) || 0;
        const lost = Number(page.lost) || 0;
        if (lost > 0) append(`===== ${lost} logs écrasés avant lecture; historique borné à ${page.capacity} entrées =====`, true);
        const lines = Array.isArray(page.lines) ? page.lines : [];
        for (const entry of lines) append(String(entry && entry.line ? entry.line : ''), true);
        loaded += Number(page.count) || lines.length;
        const next = Number(page.next);
        status.textContent = `Runtime : ${loaded} lignes lues, curseur ${after}/${newest}, pertes=${page.dropped || 0}`;
        if (page.complete || !Number.isFinite(next) || next <= after) break;
        after = next;
        await new Promise(resolve => setTimeout(resolve, 10));
      }
    } catch (err) {
      const msg = `Impossible de charger les logs runtime : ${err && err.message ? err.message : String(err)}`;
      append(msg, true);
      status.textContent = msg;
    } finally {
      runtimeLogBtn.disabled = false;
    }
  });
  clearBtn.addEventListener('click', () => { out.textContent = ""; });

  open();
})();
</script>
</body>
</html>
)HTML";

WebInterfaceModule::WebInterfaceModule(const BoardSpec& board)
{
    const UartSpec* uart = webBridgeUartSpec_(board);
    if (uart) {
        bridgeUartConfigured_ = true;
        uartBaud_ = uart->baud;
        uartRxPin_ = uart->rxPin;
        uartTxPin_ = uart->txPin;
    } else {
        bridgeUartConfigured_ = false;
    }
    provisioningDisableAfterConfigured_ = board.provisioning.disableAfterConfigured;
    provisioningRequireMqttForConfigured_ = board.provisioning.requireMqttForConfigured;
}

WebInterfaceModule::~WebInterfaceModule()
{
    freeLocalLogQueue_();
    freeRuntimeLogHistory_();
    if (ioResponseSnapshot_) heap_caps_free(ioResponseSnapshot_);
}

void WebInterfaceModule::refreshIoResponseCaches_()
{
    constexpr uint32_t kRuntimeRefreshMs = 1000U;
    constexpr uint32_t kTopologySafetyRefreshMs = 60000U;
    constexpr uint32_t kRetryDelayMs = 250U;
    constexpr size_t kTopologyCapacity = 48U * 1024U;
    constexpr size_t kRuntimeCapacity = 36U * 1024U;

    const uint32_t nowMs = millis();
    if ((uint32_t)(nowMs - ioLastResponseBuildAttemptMs_) < kRetryDelayMs) return;

    bool hasTopology = false;
    bool hasRuntime = false;
    uint32_t topologyChangeGeneration = 0U;
    uint32_t topologyBuiltGeneration = 0U;
    portENTER_CRITICAL(&ioResponseMux_);
    hasTopology = (bool)ioTopologyResponse_;
    hasRuntime = (bool)ioRuntimeResponse_;
    topologyChangeGeneration = ioTopologyChangeGeneration_;
    topologyBuiltGeneration = ioTopologyBuiltGeneration_;
    portEXIT_CRITICAL(&ioResponseMux_);

    const bool topologyDue = topologyChangeGeneration != topologyBuiltGeneration || !hasTopology ||
        (uint32_t)(nowMs - ioLastTopologyBuildMs_) >= kTopologySafetyRefreshMs;
    const bool runtimeDue = !hasRuntime ||
        (uint32_t)(nowMs - ioLastRuntimeBuildMs_) >= kRuntimeRefreshMs;
    if (!topologyDue && !runtimeDue) return;
    ioLastResponseBuildAttemptMs_ = nowMs;

    if (!ioSvc_ && services_) {
        ioSvc_ = services_->get<IOServiceV2>(ServiceId::Io);
    }
    const DomainStatusService* domainStatusSvc = services_
        ? services_->get<DomainStatusService>(ServiceId::DomainStatus)
        : nullptr;
    if (!ioSvc_ || !domainStatusSvc) return;

    if (!ioResponseSnapshot_) {
        ioResponseSnapshot_ = heap_caps_malloc(sizeof(WaveshareIoResponseSnapshot),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    }
    auto* snapshot = static_cast<WaveshareIoResponseSnapshot*>(ioResponseSnapshot_);
    if (!snapshot) {
        LOGW("IO web snapshot allocation failed bytes=%u", (unsigned)sizeof(WaveshareIoResponseSnapshot));
        return;
    }
    memset(snapshot, 0, sizeof(*snapshot));
    waveshareCollectIoResponseSnapshot_(ioSvc_, domainStatusSvc, *snapshot);

    uint32_t publishedRevision = ioTopologyRevision_;
    if (topologyDue) {
        const uint32_t nextRevision = ioTopologyRevision_ + 1U;
        auto next = std::make_shared<WebJsonBuffer>(kTopologyCapacity);
        if (next && next->valid()) {
            buildWaveshareIoTopologyResponse_(*next, *snapshot, nextRevision, ioSvc_);
        }
        if (next && next->finish()) {
            std::shared_ptr<WebJsonBuffer> previous;
            portENTER_CRITICAL(&ioResponseMux_);
            previous.swap(ioTopologyResponse_);
            ioTopologyResponse_.swap(next);
            ioTopologyRevision_ = nextRevision;
            ioTopologyBuiltGeneration_ = topologyChangeGeneration;
            publishedRevision = nextRevision;
            portEXIT_CRITICAL(&ioResponseMux_);
            ioLastTopologyBuildMs_ = nowMs;
            LOGI("IO topology cache ready revision=%lu bytes=%u capacity=%u memory=psram",
                 (unsigned long)nextRevision,
                 (unsigned)ioTopologyResponse_->length(),
                 (unsigned)kTopologyCapacity);
        } else {
            LOGE("IO topology cache overflow/allocation failure capacity=%u overflow=%u",
                 (unsigned)kTopologyCapacity,
                 (unsigned)(next && next->overflowed()));
        }
    }

    if (runtimeDue) {
        std::shared_ptr<WebJsonBuffer> next;
        portENTER_CRITICAL(&ioResponseMux_);
        if (ioRuntimeSpareResponse_ && ioRuntimeSpareResponse_.use_count() == 1) {
            next.swap(ioRuntimeSpareResponse_);
        }
        portEXIT_CRITICAL(&ioResponseMux_);
        if (next) next->reset();
        else next = std::make_shared<WebJsonBuffer>(kRuntimeCapacity);
        if (next && next->valid()) {
            buildWaveshareIoRuntimeResponse_(*next, *snapshot, publishedRevision, ioSvc_);
        }
        if (next && next->finish()) {
            std::shared_ptr<WebJsonBuffer> previous;
            portENTER_CRITICAL(&ioResponseMux_);
            previous.swap(ioRuntimeResponse_);
            ioRuntimeResponse_.swap(next);
            if (!ioRuntimeSpareResponse_) {
                ioRuntimeSpareResponse_.swap(previous);
            }
            portEXIT_CRITICAL(&ioResponseMux_);
            ioLastRuntimeBuildMs_ = nowMs;
        } else {
            LOGE("IO runtime cache overflow/allocation failure capacity=%u overflow=%u",
                 (unsigned)kRuntimeCapacity,
                 (unsigned)(next && next->overflowed()));
        }
    }

}

void WebInterfaceModule::sendIoResponseCache_(AsyncWebServerRequest* request, bool topology)
{
    if (!request) return;
    std::shared_ptr<WebJsonBuffer> state;
    portENTER_CRITICAL(&ioResponseMux_);
    state = topology ? ioTopologyResponse_ : ioRuntimeResponse_;
    portEXIT_CRITICAL(&ioResponseMux_);

    if (!state || !state->valid() || state->length() == 0U) {
        request->send(503,
                      "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"io.cache\"}}");
        return;
    }

    AsyncWebServerResponse* response = request->beginResponse(
        "application/json",
        state->length(),
        [state](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
            return state->fillAt(buffer, maxLen, index);
        }
    );
    addNoCacheHeaders_(response);
    request->send(response);
}


bool WebInterfaceModule::initLocalLogQueue_()
{
    if (localLogQueue_) return true;

    const size_t storageBytes = (size_t)kLocalLogQueueLen * kLocalLogLineMax;
    if (psramFound()) {
        localLogQueueStorage_ = static_cast<uint8_t*>(
            heap_caps_malloc(storageBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
        );
        if (localLogQueueStorage_) {
            localLogQueueStorageInPsram_ = true;
        } else {
            LOGW("wslog queue PSRAM allocation failed, fallback to internal RAM lines=%u bytes=%u",
                 (unsigned)kLocalLogQueueLen,
                 (unsigned)storageBytes);
        }
    } else {
        LOGW("wslog queue PSRAM unavailable, fallback to internal RAM lines=%u bytes=%u",
             (unsigned)kLocalLogQueueLen,
             (unsigned)storageBytes);
    }
    if (!localLogQueueStorage_) {
        localLogQueueStorage_ = static_cast<uint8_t*>(
            heap_caps_malloc(storageBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
        );
    }
    if (localLogQueueStorage_) {
        localLogQueueControl_ = static_cast<StaticQueue_t*>(
            heap_caps_malloc(sizeof(StaticQueue_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
        );
    }
    if (localLogQueueStorage_ && localLogQueueControl_) {
        localLogQueue_ = xQueueCreateStatic(kLocalLogQueueLen,
                                            kLocalLogLineMax,
                                            localLogQueueStorage_,
                                            localLogQueueControl_);
        localLogQueueStatic_ = (localLogQueue_ != nullptr);
    }

    (void)initRuntimeLogHistory_();
    if (localLogQueue_) {
        LOGI(localLogQueueStorageInPsram_
                 ? "wslog queue allocated in PSRAM lines=%u bytes=%u"
                 : "wslog queue allocated in internal RAM lines=%u bytes=%u",
             (unsigned)kLocalLogQueueLen,
             (unsigned)storageBytes);
        return true;
    }

    if (localLogQueueStorage_) {
        heap_caps_free(localLogQueueStorage_);
        localLogQueueStorage_ = nullptr;
    }
    if (localLogQueueControl_) {
        heap_caps_free(localLogQueueControl_);
        localLogQueueControl_ = nullptr;
    }
    localLogQueueStorageInPsram_ = false;
    localLogQueueStatic_ = false;

    localLogQueue_ = xQueueCreate(kLocalLogQueueLen, kLocalLogLineMax);
    if (localLogQueue_) {
        LOGW("wslog queue static allocation failed, fallback to FreeRTOS dynamic lines=%u bytes=%u",
             (unsigned)kLocalLogQueueLen,
             (unsigned)storageBytes);
        return true;
    }

    LOGW("WebInterface local log queue alloc failed lines=%u bytes=%u",
         (unsigned)kLocalLogQueueLen,
         (unsigned)storageBytes);
    return false;
}

bool WebInterfaceModule::initRuntimeLogHistory_()
{
    if (runtimeLogHistory_) return true;
    if (!psramFound()) return false;
    const size_t bytes = (size_t)kRuntimeLogHistoryCapacity * sizeof(RuntimeLogRecord);
    constexpr size_t kRuntimeLogPsramReserve = 1024U * 1024U;
    const size_t freePsram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (freePsram < bytes || freePsram - bytes < kRuntimeLogPsramReserve) {
        LOGW("runtime log history skipped to preserve PSRAM reserve bytes=%u free=%u reserve=%u",
             (unsigned)bytes, (unsigned)freePsram, (unsigned)kRuntimeLogPsramReserve);
        return false;
    }
    runtimeLogHistory_ = static_cast<RuntimeLogRecord*>(
        heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!runtimeLogHistory_) {
        LOGW("runtime log history PSRAM allocation failed entries=%u bytes=%u",
             (unsigned)kRuntimeLogHistoryCapacity, (unsigned)bytes);
        return false;
    }
    memset(runtimeLogHistory_, 0, bytes);
    LOGI("runtime log history ready entries=%u bytes=%u memory=psram",
         (unsigned)kRuntimeLogHistoryCapacity, (unsigned)bytes);
    return true;
}

void WebInterfaceModule::freeRuntimeLogHistory_()
{
    if (runtimeLogHistory_) heap_caps_free(runtimeLogHistory_);
    runtimeLogHistory_ = nullptr;
    runtimeLogHistoryHead_ = 0U;
    runtimeLogHistoryCount_ = 0U;
    runtimeLogHistoryNextSequence_ = 1U;
    runtimeLogHistoryDropped_ = 0U;
}

void WebInterfaceModule::appendRuntimeLogHistory_(const LogEntry& entry)
{
    if (!runtimeLogHistory_) return;
    portENTER_CRITICAL(&runtimeLogHistoryMux_);
    uint16_t index = 0U;
    if (runtimeLogHistoryCount_ < kRuntimeLogHistoryCapacity) {
        index = (uint16_t)((runtimeLogHistoryHead_ + runtimeLogHistoryCount_) % kRuntimeLogHistoryCapacity);
        ++runtimeLogHistoryCount_;
    } else {
        index = runtimeLogHistoryHead_;
        runtimeLogHistoryHead_ = (uint16_t)((runtimeLogHistoryHead_ + 1U) % kRuntimeLogHistoryCapacity);
        ++runtimeLogHistoryDropped_;
    }
    runtimeLogHistory_[index].sequence = runtimeLogHistoryNextSequence_++;
    runtimeLogHistory_[index].entry = entry;
    portEXIT_CRITICAL(&runtimeLogHistoryMux_);
}

void WebInterfaceModule::freeLocalLogQueue_()
{
    if (localLogQueue_) {
        vQueueDelete(localLogQueue_);
        localLogQueue_ = nullptr;
    }
    if (localLogQueueStorage_) {
        heap_caps_free(localLogQueueStorage_);
        localLogQueueStorage_ = nullptr;
    }
    if (localLogQueueControl_) {
        heap_caps_free(localLogQueueControl_);
        localLogQueueControl_ = nullptr;
    }
    localLogQueueStatic_ = false;
    localLogQueueStorageInPsram_ = false;
}

bool WebInterfaceModule::writeBootLogJsonLine_(void* writerCtx,
                                               const LogEntry& e,
                                               uint16_t,
                                               uint16_t)
{
    BootLogJsonPageCtx* ctx = static_cast<BootLogJsonPageCtx*>(writerCtx);
    if (!ctx || !ctx->self || !ctx->response) return false;

    char line[kLocalLogLineMax] = {0};
    formatLogEntryLine_(ctx->self, e, line, sizeof(line), true, true);
    if (line[0] == '\0') return true;

    if (!ctx->first) {
        ctx->response->print(',');
    }
    ctx->first = false;
    printJsonEscaped_(*ctx->response, line);
    ++ctx->count;
    return true;
}

bool WebInterfaceModule::writeRuntimeLogJsonLine_(void* writerCtx,
                                                  const LogEntry& e,
                                                  uint64_t sequence)
{
    RuntimeLogJsonPageCtx* ctx = static_cast<RuntimeLogJsonPageCtx*>(writerCtx);
    if (!ctx || !ctx->self || !ctx->response) return false;
    char line[kLocalLogLineMax] = {0};
    formatLogEntryLine_(ctx->self, e, line, sizeof(line), true);
    if (line[0] == '\0') return true;
    if (!ctx->first) ctx->response->print(',');
    ctx->first = false;
    ctx->response->printf("{\"seq\":%llu,\"line\":", (unsigned long long)sequence);
    printJsonEscaped_(*ctx->response, line);
    ctx->response->print('}');
    ++ctx->count;
    ctx->lastSequence = sequence;
    return true;
}

void WebInterfaceModule::sendRuntimeLogHttpResponse_(AsyncWebServerRequest* request)
{
    if (!request) return;
    noteHttpActivity_();
    if (!runtimeLogHistory_) {
        request->send(503, "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"Unavailable\",\"where\":\"runtime.logs\"}}");
        return;
    }

    char cursorText[24] = {0};
    copyRequestParamValue_(request, "after", false, cursorText, sizeof(cursorText), "0");
    char* cursorEnd = nullptr;
    const unsigned long long parsedCursor = strtoull(cursorText, &cursorEnd, 10);
    const uint64_t after = (cursorEnd && cursorEnd != cursorText)
        ? (uint64_t)parsedCursor
        : 0U;
    char throughText[24] = {0};
    const bool hasThrough = copyRequestParamValue_(request, "through", false,
                                                    throughText, sizeof(throughText), nullptr);
    char* throughEnd = nullptr;
    const uint64_t through = hasThrough
        ? (uint64_t)strtoull(throughText, &throughEnd, 10)
        : 0U;
    int32_t requestedLimit = requestIntParam_(request, "limit", 64);
    if (requestedLimit <= 0) requestedLimit = 64;
    if (requestedLimit > 64) requestedLimit = 64;
    const uint16_t limit = (uint16_t)requestedLimit;

    uint16_t count = 0U;
    uint16_t head = 0U;
    uint64_t oldest = 1U;
    uint64_t newest = 0U;
    uint32_t dropped = 0U;
    portENTER_CRITICAL(&runtimeLogHistoryMux_);
    count = runtimeLogHistoryCount_;
    head = runtimeLogHistoryHead_;
    dropped = runtimeLogHistoryDropped_;
    newest = runtimeLogHistoryNextSequence_ - 1U;
    oldest = count ? (uint64_t)(runtimeLogHistoryNextSequence_ - count) : runtimeLogHistoryNextSequence_;
    portEXIT_CRITICAL(&runtimeLogHistoryMux_);
    if (hasThrough && throughEnd && throughEnd != throughText && through < newest) {
        newest = through;
    }

    uint64_t lost = 0U;
    uint64_t firstSequence = after + 1U;
    if (count && firstSequence < oldest) {
        lost = oldest - firstSequence;
        firstSequence = oldest;
    }
    if (firstSequence == 0U && count) {
        lost = 1U;
        firstSequence = oldest;
    }
    uint64_t available = 0U;
    if (count && firstSequence <= newest) available = newest - firstSequence + 1U;
    const uint16_t pageCount = (available < limit) ? (uint16_t)available : limit;
    const size_t responseCapacity = 512U + (size_t)pageCount * (6U * (kLocalLogLineMax - 1U) + 48U);
    auto response = std::make_shared<WebJsonBuffer>(responseCapacity);
    if (!response || !response->valid()) {
        sendTinyBusyJson_(request, "runtime_log_memory");
        return;
    }
    response->printf("{\"capacity\":%u,\"entries\":%u,\"dropped\":%lu,\"oldest\":%llu,\"newest\":%llu,"
                     "\"after\":%llu,\"lines\":[",
                     (unsigned)kRuntimeLogHistoryCapacity, (unsigned)count,
                     (unsigned long)dropped, (unsigned long long)oldest, (unsigned long long)newest,
                     (unsigned long long)after);

    RuntimeLogJsonPageCtx ctx{this, response.get(), true, 0U, after};
    for (uint16_t i = 0U; i < pageCount; ++i) {
        const uint64_t sequence = firstSequence + i;
        ctx.lastSequence = sequence;
        const uint64_t oldestAtRead = oldest;
        if (sequence < oldestAtRead || sequence > newest) break;
        const uint16_t index = (uint16_t)((head + (sequence - oldestAtRead)) % kRuntimeLogHistoryCapacity);
        RuntimeLogRecord record{};
        bool copied = false;
        portENTER_CRITICAL(&runtimeLogHistoryMux_);
        if (runtimeLogHistory_[index].sequence == sequence) {
            record = runtimeLogHistory_[index];
            copied = true;
        }
        portEXIT_CRITICAL(&runtimeLogHistoryMux_);
        if (!copied) {
            ++lost;
            continue;
        }
        if (!writeRuntimeLogJsonLine_(&ctx, record.entry, record.sequence)) break;
    }
    const uint64_t next = ctx.lastSequence;
    const bool complete = next >= newest;
    response->printf("],\"count\":%u,\"next\":%llu,\"lost\":%llu,\"complete\":%s}",
                     (unsigned)ctx.count, (unsigned long long)next,
                     (unsigned long long)lost,
                     complete ? "true" : "false");
    if (!response->finish()) {
        sendTinyBusyJson_(request, "runtime_log_capacity");
        return;
    }
    AsyncWebServerResponse* httpResponse = request->beginResponse(
        "application/json", response->length(),
        [response](uint8_t* buffer, size_t maxLen, size_t index) {
            return response->fillAt(buffer, maxLen, index);
        });
    if (!httpResponse) {
        sendTinyBusyJson_(request, "runtime_log_response");
        return;
    }
    addNoCacheHeaders_(httpResponse);
    request->send(httpResponse);
}

void WebInterfaceModule::sendBootLogHttpResponse_(AsyncWebServerRequest* request, bool statusOnly)
{
    if (!request) return;
    noteHttpActivity_();

    if (!bootLogCapture_) {
        bootLogCapture_ = bootLogCaptureService();
    }
    BootLogCaptureStats stats{};
    bool available = false;
    if (bootLogCapture_ && bootLogCapture_->getStats) {
        bootLogCapture_->getStats(bootLogCapture_->ctx, &stats);
        available = (stats.capacity > 0U);
    }
    const char* state = available
        ? (stats.capturing ? "capture" : (stats.complete ? "complete" : "idle"))
        : "unavailable";

    int32_t requestedOffset = statusOnly ? 0 : requestIntParam_(request, "offset", 0);
    int32_t requestedLimit = statusOnly ? 0 : requestIntParam_(request, "limit", 64);
    if (requestedOffset < 0) requestedOffset = 0;
    if (requestedLimit <= 0) requestedLimit = statusOnly ? 0 : 64;
    if (requestedLimit > 128) requestedLimit = 128;

    const uint16_t offset = (requestedOffset > UINT16_MAX) ? UINT16_MAX : (uint16_t)requestedOffset;
    const uint16_t limit = (requestedLimit > UINT16_MAX) ? UINT16_MAX : (uint16_t)requestedLimit;

    LOGI("bootlog status entries=%u capacity=%u dropped=%lu state=%s",
         (unsigned)stats.count,
         (unsigned)stats.capacity,
         (unsigned long)stats.droppedCount,
         state);

    // A JSON character may expand to six bytes (\u00XX). Allocate the bounded
    // page in PSRAM, retaining it until the async response is released.
    const size_t capacity = 512U + size_t(limit) * (6U * (kLocalLogLineMax - 1U) + 3U);
    auto response = std::make_shared<WebJsonBuffer>(capacity);
    if (!response->valid()) {
        sendTinyBusyJson_(request, "bootlog_memory");
        return;
    }
    auto sendPage = [&]() {
        if (!response->finish()) {
            sendTinyBusyJson_(request, "bootlog_capacity");
            return;
        }
        auto* httpResponse = request->beginResponse(
            "application/json", response->length(),
            [response](uint8_t* buffer, size_t maxLen, size_t index) {
                return response->fillAt(buffer, maxLen, index);
            });
        addNoCacheHeaders_(httpResponse);
        request->send(httpResponse);
    };
    response->printf("{\"capacity\":%u,\"entries\":%u,\"dropped\":%lu,\"state\":\"%s\"",
                     (unsigned)stats.capacity,
                     (unsigned)stats.count,
                     (unsigned long)stats.droppedCount,
                     state);

    if (statusOnly) {
        response->print('}');
        sendPage();
        return;
    }

    BootLogJsonPageCtx pageCtx{};
    pageCtx.self = this;
    pageCtx.response = response.get();

    const uint16_t writableLimit = available ? limit : 0U;
    uint16_t expectedCount = 0U;
    if (available && bootLogCapture_ && bootLogCapture_->readPage && offset < stats.count && writableLimit > 0U) {
        const uint16_t remaining = (uint16_t)(stats.count - offset);
        expectedCount = (writableLimit < remaining) ? writableLimit : remaining;
    }
    const bool expectedComplete = ((uint32_t)offset + (uint32_t)expectedCount >= stats.count) ||
                                  expectedCount == 0U;
    const int32_t expectedNext = expectedComplete ? -1 : (int32_t)offset + (int32_t)expectedCount;

    response->printf(",\"offset\":%u,\"limit\":%u,\"count\":%u,\"next\":",
                     (unsigned)offset,
                     (unsigned)limit,
                     (unsigned)expectedCount);
    if (expectedNext < 0) {
        response->print("null");
    } else {
        response->print((unsigned)expectedNext);
    }
    response->printf(",\"complete\":%s,\"lines\":[", expectedComplete ? "true" : "false");

    uint16_t count = 0;
    if (available && bootLogCapture_->readPage && offset < stats.count && writableLimit > 0U) {
        count = bootLogCapture_->readPage(bootLogCapture_->ctx,
                                          offset,
                                          writableLimit,
                                          &WebInterfaceModule::writeBootLogJsonLine_,
                                          &pageCtx);
    }
    response->print("]}");

    if (available && bootLogCapture_->readPage && offset < stats.count && writableLimit > 0U) {
        const bool complete = ((uint32_t)offset + (uint32_t)count >= stats.count) || count == 0U;
        const int32_t next = complete ? -1 : (int32_t)offset + (int32_t)count;
        LOGI("bootlog page offset=%u limit=%u count=%u entries=%u complete=%s next=%ld",
             (unsigned)offset,
             (unsigned)limit,
             (unsigned)count,
             (unsigned)stats.count,
             complete ? "true" : "false",
             (long)next);
    } else {
        LOGI("bootlog page offset=%u limit=%u count=0 entries=%u complete=true",
             (unsigned)offset,
             (unsigned)limit,
             (unsigned)stats.count);
    }

    sendPage();
}

void WebInterfaceModule::sendActivityLogHttpResponse_(AsyncWebServerRequest* request, bool statusOnly)
{
    if (!request) return;
    noteHttpActivity_();

    if (!activityLog_ && services_) {
        activityLog_ = services_->get<ActivityLogService>(ServiceId::ActivityLog);
    }

    ActivityLogStats stats{};
    bool available = false;
    if (activityLog_ && activityLog_->getStats) {
        activityLog_->getStats(activityLog_->ctx, &stats);
        available = (stats.capacity > 0U);
    }

    int32_t requestedOffset = statusOnly ? 0 : requestIntParam_(request, "offset", 0);
    int32_t requestedLimit = statusOnly ? 0 : requestIntParam_(request, "limit", 32);
    if (requestedOffset < 0) requestedOffset = 0;
    if (requestedLimit <= 0) requestedLimit = statusOnly ? 0 : 32;
    if (requestedLimit > 64) requestedLimit = 64;

    const uint16_t offset = (requestedOffset > UINT16_MAX) ? UINT16_MAX : (uint16_t)requestedOffset;
    const uint16_t limit = (requestedLimit > UINT16_MAX) ? UINT16_MAX : (uint16_t)requestedLimit;

    if (statusOnly) {
        char out[320] = {0};
        snprintf(out,
                 sizeof(out),
                 "{\"available\":%s,\"capacity\":%u,\"entries\":%u,\"dropped\":%lu,"
                 "\"persisted\":%lu,\"persist_dropped\":%lu,\"psram\":%s,\"spiffs\":%s}",
                 available ? "true" : "false",
                 (unsigned)stats.capacity,
                 (unsigned)stats.count,
                 (unsigned long)stats.droppedCount,
                 (unsigned long)stats.persistedCount,
                 (unsigned long)stats.persistDropCount,
                 stats.psram ? "true" : "false",
                 stats.spiffs ? "true" : "false");
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json", out);
        addNoCacheHeaders_(response);
        request->send(response);
        return;
    }

    char order[8] = {0};
    copyRequestParamValue_(request, "order", false, order, sizeof(order), "asc");
    const bool descending = strcasecmp(order, "desc") == 0;

    auto state = std::make_shared<ActivityLogChunkState>();
    if (!state || !state->begin(available ? activityLog_ : nullptr,
                                stats,
                                offset,
                                available ? limit : 0U,
                                descending)) {
        request->send(503,
                      "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"LowMemory\",\"where\":\"activity.snapshot\"}}");
        return;
    }

    AsyncWebServerResponse* response =
        request->beginChunkedResponse("application/json",
                                      [state](uint8_t* buffer, size_t maxLen, size_t) -> size_t {
                                          return state->fill(buffer, maxLen);
                                      });
    addNoCacheHeaders_(response);
    request->send(response);
}

void WebInterfaceModule::emitConfigActivity_(const char* contextLabel,
                                             const char* modulesLabel,
                                             uint16_t fieldCount,
                                             const Actor& actor)
{
    if (fieldCount == 0U) return;
    if (!activityLog_ && services_) {
        activityLog_ = services_->get<ActivityLogService>(ServiceId::ActivityLog);
    }
    if (!activityLog_ || !activityLog_->emit) return;

    ActivityEvent event{};
    event.code = (uint16_t)ActivityCode::SystemConfigChanged;
    event.domain = (uint8_t)ActivityDomain::System;
    event.source = (uint8_t)ActivitySource::Manual;
    event.severity = (uint8_t)ActivitySeverity::Info;
    event.role = (uint8_t)ActivityRole::None;
    event.state = (uint8_t)ActivityState::None;
    event.reason = (uint8_t)ActivityReason::Manual;
    event.targetSlot = ACTIVITY_TARGET_NONE;
    event.actor = actor;
    snprintf(event.title, sizeof(event.title), "Configuration modifiée");
    if (modulesLabel && modulesLabel[0] != '\0') {
        snprintf(event.detail,
                 sizeof(event.detail),
                 "%s: %u champ(s) appliqué(s) dans %s.",
                 (contextLabel && contextLabel[0] != '\0') ? contextLabel : "Configuration",
                 (unsigned)fieldCount,
                 modulesLabel);
    } else {
        snprintf(event.detail,
                 sizeof(event.detail),
                 "%s: %u champ(s) appliqué(s).",
                 (contextLabel && contextLabel[0] != '\0') ? contextLabel : "Configuration",
                 (unsigned)fieldCount);
    }
    snprintf(event.icon, sizeof(event.icon), "settings");
    (void)activityLog_->emit(activityLog_->ctx, &event);
}

void WebInterfaceModule::emitConfigPatchActivity_(const char* contextLabel,
                                                  const char* patchJson,
                                                  const Actor& actor)
{
    char modules[72] = {0};
    const uint16_t fieldCount = summarizeConfigPatch_(patchJson, modules, sizeof(modules));
    emitConfigActivity_(contextLabel, modules, fieldCount, actor);
}

bool WebInterfaceModule::resolveRequestActor_(AsyncWebServerRequest* request, Actor& out)
{
    out = systemActor();
    if (!request) return false;
    if (!userSvc_ && services_) {
        userSvc_ = services_->get<UserService>(ServiceId::User);
    }
    if (!userSvc_ || !userSvc_->sessionInfo) return false;

    char token[kSessionTokenMax] = {0};
    if (!extractSessionCookie_(request, token, sizeof(token))) return false;

    UserRole role = UserRole::None;
    char username[ACTOR_NAME_MAX] = {0};
    if (!userSvc_->sessionInfo(userSvc_->ctx, token, &role, username, sizeof(username))) {
        return false;
    }
    if (username[0] == '\0') return false;
    out = userActor(username);
    return true;
}

void WebInterfaceModule::init(ConfigStore& cfg, ServiceRegistry& services)
{
    WebMemoryDiagnostics::sample("init_enter");
    cfgStore_ = &cfg;
    webSensorSelectionVar_.nvsKey = kWebSensorSelectionNvsKey;
    webSensorSelectionVar_.jsonName = "runtime_ui_ids";
    webSensorSelectionVar_.moduleName = "hmi/web/sondes";
    webSensorSelectionVar_.type = ConfigType::CharArray;
    webSensorSelectionVar_.value = webSensorSelection_;
    webSensorSelectionVar_.persistence = ConfigPersistence::Persistent;
    webSensorSelectionVar_.size = sizeof(webSensorSelection_);
    cfg.registerVar(webSensorSelectionVar_);
    webSensorPresentationVar_.nvsKey = kWebSensorPresentationBlobNvsKey;
    webSensorPresentationVar_.jsonName = "presentation";
    webSensorPresentationVar_.moduleName = "hmi/web/sondes";
    webSensorPresentationVar_.type = ConfigType::CharArray;
    webSensorPresentationVar_.value = webSensorPresentation_;
    webSensorPresentationVar_.persistence = ConfigPersistence::Persistent;
    webSensorPresentationVar_.blobString = true;
    webSensorPresentationVar_.size = sizeof(webSensorPresentation_);
    webSensorPresentationVar_.validateText = webValidatePresentationConfigText_;
    cfg.registerVar(webSensorPresentationVar_);

    services_ = &services;
    logHub_ = services.get<LogHubService>(ServiceId::LogHub);
    logSinkReg_ = services.get<LogSinkRegistryService>(ServiceId::LogSinks);
    bootLogCapture_ = bootLogCaptureService();
    activityLog_ = services.get<ActivityLogService>(ServiceId::ActivityLog);
    wifiSvc_ = services.get<WifiService>(ServiceId::Wifi);
    cmdSvc_ = services.get<CommandService>(ServiceId::Command);
    hmiSvc_ = services.get<HmiService>(ServiceId::Hmi);
    netAccessSvc_ = services.get<NetworkAccessService>(ServiceId::NetworkAccess);
    ioSvc_ = services.get<IOServiceV2>(ServiceId::Io);
    const DataStoreService* dsSvc = services.get<DataStoreService>(ServiceId::DataStore);
    dataStore_ = dsSvc ? dsSvc->store : nullptr;
    auto* ebSvc = services.get<EventBusService>(ServiceId::EventBus);
    eventBus_ = ebSvc ? ebSvc->bus : nullptr;
    fwUpdateSvc_ = services.get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
    userSvc_ = services.get<UserService>(ServiceId::User);
    if (eventBus_) {
        runtimeEventsAvailable_ = dataStore_ != nullptr;
        for (const EventId id : {EventId::DataChanged, EventId::ConfigChanged, EventId::AlarmRaised,
                                 EventId::AlarmCleared, EventId::AlarmReset, EventId::AlarmConditionChanged}) {
            const bool subscribed = eventBus_->subscribe(id, &WebInterfaceModule::onEventStatic_, this);
            runtimeEventsAvailable_ = subscribed && runtimeEventsAvailable_;
        }
        if (!runtimeEventsAvailable_) LOGE("Runtime SSE unavailable: event subscriptions or DataStore missing");
    }

    if (!services.add(ServiceId::WebInterface, &webInterfaceSvc_)) {
        LOGE("service registration failed: %s", toString(ServiceId::WebInterface));
    }

    netReady_ = dataStore_ ? networkReady(*dataStore_) : false;

    const uint32_t nowMs = millis();
    portENTER_CRITICAL(&healthMux_);
    health_.snapshotMs = nowMs;
    health_.lastLoopMs = nowMs;
    health_.lastHttpActivityMs = 0U;
    health_.lastWsActivityMs = 0U;
    health_.wsSerialClients = 0U;
    health_.wsLogClients = 0U;
    health_.started = started_;
    health_.paused = uartPaused_;
    portEXIT_CRITICAL(&healthMux_);

    WebMemoryDiagnostics::sample("init_ready");
    LOGI("WebInterface local runtime deferred (server deferred)");
}

bool WebInterfaceModule::ensureWebSensorSelection_()
{
    if (webSensorSelectionReady_.load(std::memory_order_acquire)) return true;
    if (!cfgStore_) return false;
    bool stored = false;
    if (!cfgStore_->persistentKeyExists(kWebSensorSelectionNvsKey, stored)) return false;
    if (stored && webSensorSelection_[0] != '\0') {
        webSensorSelectionReady_.store(true, std::memory_order_release);
        return true;
    }

    // First use only (or legacy blank value): copy the enabled TFT slots
    // in their configured order. '-' remains an intentional empty selection.
    // The Web selection is persisted independently and never synchronises back to TFT.
    RuntimeUiId selected[kWaveshareDashboardSensorSlotCount] = {};
    size_t count = 0U;
    char csv[sizeof(webSensorSelection_)] = {};
    size_t used = 0U;
    for (uint8_t i = 0U; i < kWaveshareDashboardSensorSlotCount; ++i) {
        WaveshareDashboardSlotConfig slot{};
        waveshareLoadDashboardSlotConfig_(cfgStore_, i, slot);
        if (!slot.enabled || slot.runtimeUiId == 0U) continue;
        bool duplicate = false;
        for (size_t j = 0U; j < count; ++j) {
            if (selected[j] == slot.runtimeUiId) { duplicate = true; break; }
        }
        if (duplicate) continue;
        const int written = snprintf(csv + used, sizeof(csv) - used,
                                     "%s%u", count ? "," : "", (unsigned)slot.runtimeUiId);
        if (written <= 0 || (size_t)written >= sizeof(csv) - used) return false;
        used += (size_t)written;
        selected[count++] = slot.runtimeUiId;
    }
    if (!count) snprintf(csv, sizeof(csv), "-");
    if (!cfgStore_->set(webSensorSelectionVar_, csv)) return false;
    webSensorSelectionReady_.store(true, std::memory_order_release);
    LOGI("Web sensor selection initialized from TFT entries=%u", (unsigned)count);
    return true;
}

void WebInterfaceModule::onStart(ConfigStore&, ServiceRegistry&)
{
    // At this lifecycle stage every ConfigStore module has been loaded.
    // On first boot after upgrading from 32 to 64 cards, migrate the old
    // presentation NVS string to a larger blob without changing JSON or ids.
    // Keep the legacy key untouched so an interrupted migration is retryable.
    if (cfgStore_) {
        bool blobStored = false;
        if (cfgStore_->persistentKeyExists(kWebSensorPresentationBlobNvsKey, blobStored) &&
            !blobStored &&
            cfgStore_->readRuntimeString(kWebSensorPresentationNvsKey,
                                         webSensorPresentation_,
                                         sizeof(webSensorPresentation_))) {
            if (webValidateSensorPresentation_(webSensorPresentation_, nullptr, 0U)) {
                if (!cfgStore_->writeRuntimeBlob(kWebSensorPresentationBlobNvsKey,
                                                webSensorPresentation_,
                                                strlen(webSensorPresentation_) + 1U)) {
                    LOGW("Unable to migrate Web sensor presentation to NVS blob");
                }
            } else {
                webSensorPresentation_[0] = '\0';
                LOGW("Invalid legacy Web sensor presentation; migration skipped");
            }
        }
    }
    // Initialise the Web-only list before the user opens ConfigStore, so
    // hmi/web/sondes already shows the copied TFT selection on first boot.
    if (!ensureWebSensorSelection_()) {
        LOGW("Unable to initialise persistent Web dashboard sensor selection");
    }
    WebMemoryDiagnostics::sample("local_enter");
    startLocalRuntime_();
    WebMemoryDiagnostics::sample("local_ready");
}

void WebInterfaceModule::startLocalRuntime_()
{
    // flow.io exposes its own LogHub on /wslog; there is no secondary UART
    // bridge to read, especially now that USB CDC on boot is disabled.
    bridgeUartEnabled_ = false;

    (void)initLocalLogQueue_();
    if (!localLogQueue_ && !runtimeLogHistory_) return;
    if (!localLogSinkRegistered_ && logSinkReg_ && logSinkReg_->add) {
        const LogSinkService sink{&WebInterfaceModule::onLocalLogSinkWrite_, this};
        if (logSinkReg_->add(logSinkReg_->ctx, sink)) {
            localLogSinkRegistered_ = true;
        } else {
            LOGW("WebInterface local log sink registration failed");
        }
    }

    if (provisioningOnly_) {
        bridgeUartEnabled_ = false;
        LOGI("WebInterface local runtime disabled in provisioning-only mode (wslog only)");
        return;
    }

    LOGI("WebInterface local log runtime enabled on flow.io (serial bridge disabled)");
    return;

#if !FLOW_ENABLE_READONLY_SERIAL_LOG
    bridgeUartEnabled_ = false;
    LOGI("WebInterface serial log bridge disabled");
    return;
#endif

    if (!bridgeUartConfigured_) {
        bridgeUartEnabled_ = false;
        LOGI("WebInterface bridge UART disabled: no 'bridge' UART in BoardSpec (wslog only)");
        return;
    }

    uart_.setRxBufferSize(kUartRxBufferSize);
    uart_.begin(uartBaud_, SERIAL_8N1, uartRxPin_, uartTxPin_);
    bridgeUartEnabled_ = true;

    LOGI("WebInterface local runtime uart=Serial2 baud=%lu rx=%d tx=%d line_buf=%u rx_buf=%u",
         (unsigned long)uartBaud_,
         uartRxPin_,
         uartTxPin_,
         (unsigned)kLineBufferSize,
         (unsigned)kUartRxBufferSize);
}

void WebInterfaceModule::startServer_()
{
    if (started_) return;
    WebMemoryDiagnostics::sample("server_enter");
    gHttpActivityHook = &WebInterfaceModule::onHttpActivityHook_;
    gHttpActivityHookCtx = this;

    spiffsReady_ = ReleaseStorage::releaseReady();
    if (!spiffsReady_) {
        LOGW("SPIFFS mount failed; web assets unavailable");
    } else {
        LOGI("SPIFFS mounted for web assets");
    }

    auto spiffsAssetExists = [this](const char* assetPath, const char* gzipOverridePath = nullptr) -> bool {
        if (!spiffsReady_ || !assetPath || assetPath[0] == '\0') return false;
        if (gzipOverridePath && gzipOverridePath[0] != '\0') {
            return SPIFFS.exists(gzipOverridePath);
        }
        char gzipPath[128] = {0};
        const int gzipPathLen = snprintf(gzipPath, sizeof(gzipPath), "%s.gz", assetPath);
        if ((gzipPathLen > 0) && ((size_t)gzipPathLen < sizeof(gzipPath)) && SPIFFS.exists(gzipPath)) {
            return true;
        }
        return SPIFFS.exists(assetPath);
    };

    auto beginSpiffsAssetResponse =
        [this](AsyncWebServerRequest* request,
               const char* assetPath,
               const char* contentType,
               bool cacheAware,
               const char* gzipOverridePath = nullptr,
               SpiffsAssetForensicMeta* forensicMeta = nullptr,
               bool* heapRejected = nullptr,
               bool* buildBusy = nullptr) -> AsyncWebServerResponse* {
        if (!request || !assetPath || !contentType || !spiffsReady_) return nullptr;
        if (heapRejected) *heapRejected = false;
        if (buildBusy) *buildBusy = false;

        const size_t assetPathLen = strlen(assetPath);
        if (assetPathLen == 0U || assetPathLen >= 112U) return nullptr;

        if (!tryAcquireAssetBuildSlot_()) {
            if (buildBusy) *buildBusy = true;
            LOGW("Web asset busy path=%s reason=asset_build_busy in_flight=%u rejects=%lu",
                 assetPath,
                 (unsigned)gAssetBuildInFlight,
                 (unsigned long)gAssetBuildRejectCount);
            return nullptr;
        }
        struct AssetBuildSlotGuard {
            ~AssetBuildSlotGuard() { releaseAssetBuildSlot_(); }
        } slotGuard{};

        uint32_t freeBytes = 0U;
        uint32_t largestBytes = 0U;
        if (shouldRejectAssetByFreeHeap_(assetPath, &freeBytes, &largestBytes)) {
            if (heapRejected) *heapRejected = true;
            LOGW("Web asset busy path=%s reason=low_heap free=%lu largest=%lu",
                 assetPath,
                 (unsigned long)freeBytes,
                 (unsigned long)largestBytes);
            return nullptr;
        }

#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        const uint32_t forensicStartUs = micros();
        const HeapForensicSnapshot forensicStartHeap = captureHeapForensicSnapshot_();
        SpiffsAssetForensicMeta localMeta{};
#endif

        char gzipPath[128] = {0};
        const char* servedPath = assetPath;
        bool hasGzip = false;
        bool servedExists = false;
        if (gzipOverridePath && gzipOverridePath[0] != '\0') {
            if (SPIFFS.exists(gzipOverridePath)) {
                servedPath = gzipOverridePath;
                hasGzip = true;
                servedExists = true;
            }
        } else {
            const int gzipPathLen = snprintf(gzipPath, sizeof(gzipPath), "%s.gz", assetPath);
            if ((gzipPathLen > 0) && ((size_t)gzipPathLen < sizeof(gzipPath)) && SPIFFS.exists(gzipPath)) {
                servedPath = gzipPath;
                hasGzip = true;
                servedExists = true;
            } else if (SPIFFS.exists(assetPath)) {
                servedPath = assetPath;
                servedExists = true;
            }
        }
        if (!servedExists) return nullptr;

#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        uint32_t servedSize = 0U;
        File servedFile = SPIFFS.open(servedPath, FILE_READ);
        if (servedFile) {
            servedSize = (uint32_t)servedFile.size();
            servedFile.close();
        }
        fillSpiffsAssetForensicMeta_(&localMeta, servedPath, servedSize, hasGzip);
        if (forensicMeta) {
            *forensicMeta = localMeta;
        }
#endif

        AsyncWebServerResponse* response = request->beginResponse(SPIFFS, servedPath, contentType);
        if (!response) {
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
            logSpiffsAssetHeapForensic_("null", localMeta, forensicStartUs, forensicStartHeap);
#endif
            return nullptr;
        }
        response->addHeader("Vary", "Accept-Encoding");
        if (hasGzip) {
            response->addHeader("Content-Encoding", "gzip");
        }
        if (cacheAware) {
            addCacheAwareAssetHeaders_(request, response);
        } else {
            addNoCacheHeaders_(response);
        }
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        logSpiffsAssetHeapForensic_("prep", localMeta, forensicStartUs, forensicStartHeap);
#endif
        return response;
    };

    auto sendPreparedAssetResponse =
        [](AsyncWebServerRequest* request,
           AsyncWebServerResponse* response,
           const SpiffsAssetForensicMeta* forensicMeta = nullptr) {
        if (!request || !response) return;
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        const uint32_t forensicStartUs = micros();
        const HeapForensicSnapshot forensicStartHeap = captureHeapForensicSnapshot_();
#endif
        request->send(response);
#if FLOW_PERFORMANCE_DIAGNOSTICS && FLOW_WEB_HEAP_FORENSICS
        if (forensicMeta) {
            logSpiffsAssetHeapForensic_("send", *forensicMeta, forensicStartUs, forensicStartHeap);
        }
#endif
    };

    auto webInterfaceLandingUrl = []() -> const char* {
        return "/webinterface";
    };

    auto sendRescuePage = [](AsyncWebServerRequest* request) {
        if (!request) return;
        AsyncWebServerResponse* response =
            request->beginResponse(200,
                                   "text/html",
                                   reinterpret_cast<const uint8_t*>(kWebInterfaceFallbackPage),
                                   sizeof(kWebInterfaceFallbackPage) - 1U);
        addNoCacheHeaders_(response);
        request->send(response);
    };

    const bool lightUiAssetsReady =
        spiffsAssetExists("/webinterface/light.html") &&
        spiffsAssetExists("/webinterface/light.css") &&
        spiffsAssetExists("/webinterface/light.js");

    const bool fullUiAssetsReady =
        spiffsAssetExists("/webinterface/index.html") &&
        spiffsAssetExists("/webinterface/app-core.js") &&
        spiffsAssetExists("/webinterface/app.js") &&
        spiffsAssetExists("/webinterface/app-core.css");

    const bool provisioningUiAssetsReady =
        spiffsAssetExists("/webinterface/prov.html") &&
        spiffsAssetExists("/webinterface/prov.js") &&
        spiffsAssetExists("/webinterface/app-core.css");

    auto lightUiAssetsAvailable = [lightUiAssetsReady]() -> bool {
        return lightUiAssetsReady;
    };

    auto fullUiAssetsAvailable = [fullUiAssetsReady]() -> bool {
        return fullUiAssetsReady;
    };

    auto provisioningUiAssetsAvailable = [provisioningUiAssetsReady]() -> bool {
        return provisioningUiAssetsReady;
    };

    server_.on("/", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });

    server_.on("/rescue", HTTP_GET, [sendRescuePage](AsyncWebServerRequest* request) {
        sendRescuePage(request);
    });

    server_.on("/webinterface/rescue", HTTP_GET, [sendRescuePage](AsyncWebServerRequest* request) {
        sendRescuePage(request);
    });

    server_.on("/webinterface/app.css", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/app-core.css", "text/css", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/app-core.css", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/app-core.css", "text/css", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/sh.html", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/sh.html", "text/html", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/modbus.js", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/modbus.js", "application/javascript", true, nullptr,
                                    &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/app.js", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/app.js", "application/javascript", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/app-core.js", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/app-core.js", "application/javascript", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/i18n/fr.json", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/i18n/fr.json", "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"web.i18n.fr\"}}");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/i18n/en.json", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/i18n/en.json", "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"web.i18n.en\"}}");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/light.css", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/light.css", "text/css", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/light.js", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/light.js", "application/javascript", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/prov.html", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, "/webinterface/prov.html", "text/html", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/prov.js", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/prov.js", "application/javascript", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/favicon.svg", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/favicon.svg", "image/svg+xml", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/favicon.png", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/favicon.png", "image/png", false, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/logo-flowio.png", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/logo-flowio.png", "image/png", false, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/webinterface/runtimeui.json", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/webinterface/runtimeui.json", "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response) {
            if (heapRejected || buildBusy) {
                sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                return;
            }
            request->send(404, "text/plain", "Not found");
            return;
        }
        sendPreparedAssetResponse(request, response, &forensicMeta);
    });
    server_.on("/api/logs/boot/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/logs/boot/status");
        sendBootLogHttpResponse_(request, true);
    });
    server_.on("/api/logs/boot", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/logs/boot");
        sendBootLogHttpResponse_(request, false);
    });
    server_.on("/api/logs/runtime", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/logs/runtime");
        sendRuntimeLogHttpResponse_(request);
    });
    server_.on("/api/activity/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/activity/status");
        sendActivityLogHttpResponse_(request, true);
    });
    server_.on("/api/activity/logs", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/activity/logs");
        sendActivityLogHttpResponse_(request, false);
    });
    server_.on("/api/activity/purge", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/activity/purge");
        noteHttpActivity_();
        if (!activityLog_ && services_) {
            activityLog_ = services_->get<ActivityLogService>(ServiceId::ActivityLog);
        }
        if (!activityLog_ || !activityLog_->clear) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"activity.clear\"}}");
            return;
        }
        const bool ok = activityLog_->clear(activityLog_->ctx);
        request->send(ok ? 200 : 500,
                      "application/json",
                      ok ? "{\"ok\":true}" : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"activity.clear\"}}");
    });
    server_.on("/api/ai/pool-insight", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/ai/pool-insight");
        noteHttpActivity_();

        const AiInsightService* aiInsight = services_
            ? services_->get<AiInsightService>(ServiceId::AiInsight)
            : nullptr;
        if (!aiInsight || !aiInsight->requestPoolInsight) {
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"ai.pool-insight\"}}");
            return;
        }

        bool reused = false;
        char error[128]{};
        if (!aiInsight->requestPoolInsight(aiInsight->ctx,
                                           &reused,
                                           error,
                                           sizeof(error))) {
            auto response = request->beginResponseStream("application/json");
            response->setCode(409);
            response->print("{\"ok\":false,\"err\":{\"code\":\"Rejected\",\"where\":\"ai.pool-insight\",\"msg\":");
            printJsonEscaped_(*response, error[0] ? error : "pool insight request rejected");
            response->print("}}");
            addNoCacheHeaders_(response);
            request->send(response);
            return;
        }

        AsyncWebServerResponse* response = request->beginResponse(
            reused ? 200 : 202,
            "application/json",
            reused
                ? "{\"ok\":true,\"state\":\"ready\",\"reused\":true}"
                : "{\"ok\":true,\"state\":\"queued\",\"reused\":false}");
        addNoCacheHeaders_(response);
        request->send(response);
    });
    server_.on("/api/ai/pool-preview", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/ai/pool-preview");
        noteHttpActivity_();

        const AiInsightService* aiInsight = services_
            ? services_->get<AiInsightService>(ServiceId::AiInsight)
            : nullptr;
        if (!aiInsight || !aiInsight->buildPoolPreview) {
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"ai.pool-preview\"}}");
            return;
        }

        bool refreshAccepted = false;
        char refreshMessage[96]{};
        const bool refreshRequested = request->hasParam("refresh") &&
            parseBoolParam_(request->getParam("refresh")->value().c_str(), false);
        if (refreshRequested && aiInsight->requestWeatherRefresh) {
            refreshAccepted = aiInsight->requestWeatherRefresh(aiInsight->ctx,
                                                               false,
                                                               refreshMessage,
                                                               sizeof(refreshMessage));
        }

        void* previewMemory = heap_caps_calloc(1U,
                                               sizeof(AiPoolInsightPreview),
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!previewMemory) {
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"LowMemory\",\"where\":\"ai.pool-preview.psram\"}}");
            return;
        }
        auto* preview = static_cast<AiPoolInsightPreview*>(previewMemory);
        char previewError[96]{};
        const bool previewReady = aiInsight->buildPoolPreview(aiInsight->ctx,
                                                              preview,
                                                              previewError,
                                                              sizeof(previewError));
        if (!previewReady) {
            LOGW("Pool insight preview unavailable: %s",
                 previewError[0] != '\0' ? previewError : "unknown");
            heap_caps_free(previewMemory);
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Unavailable\",\"where\":\"ai.pool-preview\"}}");
            return;
        }

        constexpr size_t kPreviewJsonCapacity = 48U * 1024U;
        auto responseState = std::make_shared<WebJsonBuffer>(kPreviewJsonCapacity);
        if (!responseState || !responseState->valid()) {
            heap_caps_free(previewMemory);
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"LowMemory\",\"where\":\"ai.pool-preview.response\"}}");
            return;
        }

        responseState->print("{\"ok\":true,\"enabled\":");
        responseState->print(preview->enabled ? "true" : "false");
        responseState->print(",\"api_key_configured\":");
        responseState->print(preview->apiKeyConfigured ? "true" : "false");
        responseState->print(",\"history_available\":");
        responseState->print(preview->historyAvailable ? "true" : "false");
        responseState->print(",\"weather_state\":");
        printJsonEscaped_(*responseState, aiWeatherStateCode(preview->weatherState));
        responseState->print(",\"weather_message\":");
        printJsonEscaped_(*responseState, preview->weatherMessage);
        responseState->print(",\"insight_state\":");
        printJsonEscaped_(*responseState, aiPoolInsightStateCode(preview->insightState));
        responseState->print(",\"insight_message\":");
        printJsonEscaped_(*responseState, preview->insightMessage);
        responseState->print(",\"insight_generated_at_utc\":");
        char generatedAtUtc[24]{};
        snprintf(generatedAtUtc,
                 sizeof(generatedAtUtc),
                 "%llu",
                 (unsigned long long)preview->insightGeneratedAtUtc);
        responseState->print(generatedAtUtc);
        responseState->print(",\"insight_text\":");
        printJsonEscaped_(*responseState, preview->insightText);
        responseState->print(",\"refresh_requested\":");
        responseState->print(refreshRequested ? "true" : "false");
        responseState->print(",\"refresh_accepted\":");
        responseState->print(refreshAccepted ? "true" : "false");
        responseState->print(",\"refresh_message\":");
        printJsonEscaped_(*responseState, refreshMessage);
        responseState->print(",\"model\":");
        printJsonEscaped_(*responseState, preview->model);
        responseState->print(",\"weather_text\":");
        printJsonEscaped_(*responseState, preview->weatherText);
        responseState->print(",\"instructions\":");
        printJsonEscaped_(*responseState, preview->instructions);
        responseState->print(",\"prompt\":");
        printJsonEscaped_(*responseState, preview->prompt);
        responseState->print('}');
        heap_caps_free(previewMemory);

        if (!responseState->finish()) {
            request->send(500,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Overflow\",\"where\":\"ai.pool-preview.response\"}}");
            return;
        }
        AsyncWebServerResponse* response = request->beginResponse(
            "application/json",
            responseState->length(),
            [responseState](uint8_t* buffer, size_t maxLen, size_t index) -> size_t {
                return responseState->fillAt(buffer, maxLen, index);
            }
        );
        addNoCacheHeaders_(response);
        request->send(response);
    });
    server_.on("/api/cfgdoc/index", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/cfgdoc/index");
        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(
                request, "/wc/i.j", "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (response) {
            sendPreparedAssetResponse(request, response, &forensicMeta);
            return;
        }
        if (heapRejected || buildBusy) {
            sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
            return;
        }
        AsyncWebServerResponse* fallbackResponse =
            request->beginResponse(200, "application/json", "{\"ok\":true,\"modules\":{},\"docs\":{},\"meta\":{}}");
        addNoCacheHeaders_(fallbackResponse);
        request->send(fallbackResponse);
    });
    server_.on("/api/cfgdoc/i18n", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/cfgdoc/i18n");
        char localeRaw[24] = {0};
        copyRequestParamValue_(request, "locale", false, localeRaw, sizeof(localeRaw), "fr");

        char locale[24] = {0};
        size_t wi = 0U;
        for (size_t i = 0; localeRaw[i] != '\0' && wi + 1U < sizeof(locale); ++i) {
            char c = localeRaw[i];
            if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
            const bool allowed = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
            if (!allowed) continue;
            locale[wi++] = c;
        }
        locale[wi] = '\0';
        if (locale[0] == '\0') {
            strncpy(locale, "fr", sizeof(locale) - 1);
            locale[sizeof(locale) - 1] = '\0';
        }

        char assetPath[64] = {0};
        int n = snprintf(assetPath, sizeof(assetPath), "/wc/i18n.%s.j", locale);
        if (n <= 0 || (size_t)n >= sizeof(assetPath)) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"cfgdoc.i18n\"}}");
            return;
        }

        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, assetPath, "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (!response && strncmp(locale, "fr", sizeof(locale)) != 0) {
            response = beginSpiffsAssetResponse(
                request, "/wc/i18n.fr.j", "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        }
        if (response) {
            sendPreparedAssetResponse(request, response, &forensicMeta);
            return;
        }
        if (heapRejected || buildBusy) {
            sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
            return;
        }
        request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"cfgdoc.i18n\"}}");
    });
    server_.on("/api/cfgdoc/module", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/cfgdoc/module");
        char moduleName[96] = {0};
        copyRequestParamValue_(request, "name", false, moduleName, sizeof(moduleName), "");
        for (size_t i = 0; moduleName[i] != '\0'; ++i) {
            const char c = moduleName[i];
            if (c >= 'A' && c <= 'Z') {
                moduleName[i] = (char)(c - 'A' + 'a');
            }
        }
        if (moduleName[0] == '\0') {
            strncpy(moduleName, "__root", sizeof(moduleName) - 1);
            moduleName[sizeof(moduleName) - 1] = '\0';
        }

        char normalized[96] = {0};
        size_t wi = 0U;
        for (size_t i = 0; moduleName[i] != '\0' && wi + 1U < sizeof(normalized); ++i) {
            const char c = moduleName[i];
            const bool allowed = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '/';
            if (!allowed) continue;
            normalized[wi++] = c;
        }
        normalized[wi] = '\0';
        if (normalized[0] == '\0') {
            strncpy(normalized, "__root", sizeof(normalized) - 1);
            normalized[sizeof(normalized) - 1] = '\0';
        }

        // Must match the ten-value chunks in generate_cfgdoc_chunks.py.
        constexpr size_t prefixLen = sizeof("data/value/d") - 1;
        if (wi > prefixLen && !strncmp(normalized, "data/value/d", prefixLen) &&
            strspn(normalized + prefixLen, "0123456789") == wi - prefixLen)
            normalized[wi - 1] = 'x';
        const uint32_t digest = fnv1a32_(normalized);
        char assetPath[48] = {0};
        const int n = snprintf(assetPath, sizeof(assetPath), "/wc/m%08lx.j", (unsigned long)digest);
        if (n <= 0 || (size_t)n >= sizeof(assetPath)) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"cfgdoc.module\"}}");
            return;
        }

        SpiffsAssetForensicMeta forensicMeta{};
        bool heapRejected = false;
        bool buildBusy = false;
        AsyncWebServerResponse* response =
            beginSpiffsAssetResponse(request, assetPath, "application/json", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
        if (response) {
            sendPreparedAssetResponse(request, response, &forensicMeta);
            return;
        }
        if (heapRejected || buildBusy) {
            sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
            return;
        }
        request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"cfgdoc.module\"}}");
    });
    server_.on("/api/web/meta", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/web/meta");
        StaticJsonDocument<1664> doc;
        NetworkAccessMode mode = NetworkAccessMode::None;
        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        if (netAccessSvc_ && netAccessSvc_->mode) {
            mode = netAccessSvc_->mode(netAccessSvc_->ctx);
        } else if (wifiSvc_ && wifiSvc_->isConnected && wifiSvc_->isConnected(wifiSvc_->ctx)) {
            mode = NetworkAccessMode::Station;
        }
        const char* modeTxt = "none";
        if (mode == NetworkAccessMode::Station) modeTxt = "station";
        else if (mode == NetworkAccessMode::AccessPoint) modeTxt = "ap";
        const char* transportTxt = networkTransport_(mode);

        doc["ok"] = true;
        doc["web_asset_version"] = webAssetVersion_();
        doc["firmware_version"] = FirmwareVersion::Full;
        doc["profile"] = FLOW_BUILD_PROFILE_NAME;
        doc["profile_name"] = FLOW_BUILD_PROFILE_NAME;
        char deviceName[48] = {0};
        loadConfiguredDeviceName_(cfgStore_, deviceName, sizeof(deviceName));
        doc["devicename"] = deviceName;
        doc["network_mode"] = modeTxt;
        doc["network_transport"] = transportTxt;
        doc["is_ap_portal"] = (mode == NetworkAccessMode::AccessPoint);
        doc["provisioning_only"] = provisioningOnly_;
        doc["full_ui_enabled"] = !provisioningOnly_;
        doc["reboot_after_wifi_save"] = provisioningOnly_ || (mode == NetworkAccessMode::AccessPoint);
        char nextionDisplayVersion[HMI_DISPLAY_VERSION_TEXT_MAX]{};
        HmiDisplayIdentity nextionIdentity{};
        if (!hmiSvc_ && services_) {
            hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
        }
        const bool nextionVersionDetected =
            hmiSvc_ && hmiSvc_->getDisplayVersion &&
            hmiSvc_->getDisplayVersion(hmiSvc_->ctx, nextionDisplayVersion, sizeof(nextionDisplayVersion));
        const bool nextionVersionCompatible =
            nextionVersionDetected && strcmp(nextionDisplayVersion, TFT_FIRMW) == 0;
        const bool nextionDisplayDetected =
            hmiSvc_ && hmiSvc_->getActiveDisplayIdentity &&
            hmiSvc_->getActiveDisplayIdentity(hmiSvc_->ctx, &nextionIdentity);
        bool remoteNextionConnected = false;
        bool remoteNextionEnabled = false;
        uint8_t remoteNextionProtocol = 0U;
        const bool remoteNextionStatusAvailable = hmiSvc_ && hmiSvc_->getRemoteDisplayStatus &&
            hmiSvc_->getRemoteDisplayStatus(hmiSvc_->ctx, &remoteNextionEnabled, &remoteNextionConnected, &remoteNextionProtocol);
        // A live UDP link is not proof of a physical Nextion model.
        doc["nextion_display_detected"] = nextionDisplayDetected;
        doc["nextion_display_remote"] = remoteNextionEnabled;
        char nextionTransport[8] = {};
        if (hmiSvc_ && hmiSvc_->getDisplayTransport &&
            hmiSvc_->getDisplayTransport(hmiSvc_->ctx, nextionTransport, sizeof(nextionTransport))) {
            doc["nextion_transport"] = nextionTransport;
        }
        if (nextionDisplayDetected) {
            doc["nextion_display_model"] = nextionIdentity.model;
            doc["nextion_display_compatibility"] = nextionIdentity.compatibility;
            doc["nextion_display_device_firmware"] = nextionIdentity.deviceFirmwareVersion;
            doc["nextion_display_touch"] =
                nextionIdentity.touchType == HmiDisplayTouchType::Capacitive ? "capacitive" :
                nextionIdentity.touchType == HmiDisplayTouchType::Resistive ? "resistive" :
                nextionIdentity.touchType == HmiDisplayTouchType::None ? "none" : "unknown";
        }
        doc["nextion_display_version_detected"] = nextionVersionDetected;
        doc["nextion_display_version_compatible"] = nextionVersionCompatible;
        doc["nextion_display_expected_version"] = TFT_FIRMW;
        doc["remote_nextion_status_available"] = remoteNextionStatusAvailable;
        doc["remote_nextion_enabled"] = remoteNextionStatusAvailable && remoteNextionEnabled;
        doc["remote_nextion_connected"] = remoteNextionStatusAvailable && remoteNextionConnected;
        // Publish the IP learned from the authenticated UDP Hello, only while
        // the RemoteDisplay is enabled and connected. This is NOT WiFi.localIP().
        char remoteDisplayIp[16]{};
        if (remoteNextionStatusAvailable && remoteNextionEnabled && remoteNextionConnected &&
            hmiSvc_ && hmiSvc_->getRemoteDisplayIp &&
            hmiSvc_->getRemoteDisplayIp(hmiSvc_->ctx, remoteDisplayIp, sizeof(remoteDisplayIp))) {
            doc["remote_nextion_ip"] = remoteDisplayIp;
        }
        // Metadata comes from the authenticated UDP session; no additional
        // HTTP traffic to the remote ESP32 while OTA operations run.
        char remoteDisplayFirmware[40]{};
        if (remoteNextionStatusAvailable && remoteNextionEnabled && remoteNextionConnected &&
            hmiSvc_ && hmiSvc_->getRemoteDisplayFirmwareVersion &&
            hmiSvc_->getRemoteDisplayFirmwareVersion(hmiSvc_->ctx, remoteDisplayFirmware,
                                                      sizeof(remoteDisplayFirmware))) {
            doc["remote_nextion_firmware_version"] = remoteDisplayFirmware;
        }
        if (remoteNextionStatusAvailable) {
            char remoteNextionProtocolText[24] = {0};
            snprintf(remoteNextionProtocolText, sizeof(remoteNextionProtocolText), "UDP v%u", (unsigned)remoteNextionProtocol);
            doc["remote_nextion_protocol"] = remoteNextionProtocolText;
        }
        if (nextionVersionDetected) {
            doc["nextion_display_version"] = nextionDisplayVersion;
        }
        doc["runtime_events"] = runtimeEventsAvailable_ && !provisioningOnly_;
        doc["unify_status_card_icons"] = (FLOW_WEB_UNIFY_STATUS_CARD_ICONS != 0);
        SystemStatsSnapshot snap{};
        SystemStats::collect(snap);

        doc["upms"] = snap.uptimeMs;
        JsonObject heap = doc.createNestedObject("heap");
        heap["free"] = snap.heap.freeBytes;
        heap["min_free"] = snap.heap.minFreeBytes;
        heap["largest"] = snap.heap.largestFreeBlock;
        heap["frag"] = snap.heap.fragPercent;
        heap["internal_free"] = snap.heap.internalFreeBytes;
        heap["internal_min_free"] = snap.heap.internalMinFreeBytes;
        heap["internal_largest"] = snap.heap.internalLargestFreeBlock;
        heap["internal_frag"] = snap.heap.internalFragPercent;

        if (doc.overflowed()) {
            sendTinyBusyJson_(request, "web_meta_capacity");
            return;
        }
        const size_t responseSize = measureJson(doc);
        AsyncResponseStream* response = request->beginResponseStream("application/json", responseSize);
        if (!response) {
            sendTinyBusyJson_(request, "web_meta_memory");
            return;
        }
        if (serializeJson(doc, *response) != responseSize) {
            delete response;
            sendTinyBusyJson_(request, "web_meta_response");
            return;
        }
        addNoCacheHeaders_(response);
        request->send(response);
    });
    server_.on("/webinterface", HTTP_GET, [this,
                                           spiffsAssetExists,
                                           beginSpiffsAssetResponse,
                                           sendPreparedAssetResponse,
                                           sendRescuePage,
                                           lightUiAssetsAvailable,
                                           fullUiAssetsAvailable,
                                           provisioningUiAssetsAvailable](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/webinterface");
        NetworkAccessMode mode = NetworkAccessMode::None;
        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        if (netAccessSvc_ && netAccessSvc_->mode) {
            mode = netAccessSvc_->mode(netAccessSvc_->ctx);
        } else if (wifiSvc_ && wifiSvc_->isConnected && wifiSvc_->isConnected(wifiSvc_->ctx)) {
            mode = NetworkAccessMode::Station;
        }
        const bool useLightUi =
            !request->hasParam("full") &&
            (mode == NetworkAccessMode::AccessPoint
            );
        if (mode == NetworkAccessMode::AccessPoint && !request->hasParam("full")) {
            if (provisioningUiAssetsAvailable()) {
                SpiffsAssetForensicMeta forensicMeta{};
                bool heapRejected = false;
                bool buildBusy = false;
                AsyncWebServerResponse* response =
                    beginSpiffsAssetResponse(
                        request, "/webinterface/prov.html", "text/html", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
                if (!response) {
                    if (heapRejected || buildBusy) {
                        sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                        return;
                    }
                    request->send(500, "text/plain", "Failed to load provisioning web interface");
                    return;
                }
                sendPreparedAssetResponse(request, response, &forensicMeta);
                return;
            }
            LOGW("Provisioning web assets missing; serving PROGMEM rescue UI");
            sendRescuePage(request);
            return;
        }
        if (useLightUi) {
            if (lightUiAssetsAvailable()) {
                SpiffsAssetForensicMeta forensicMeta{};
                bool heapRejected = false;
                bool buildBusy = false;
                AsyncWebServerResponse* response =
                    beginSpiffsAssetResponse(
                        request, "/webinterface/light.html", "text/html", true, nullptr, &forensicMeta, &heapRejected, &buildBusy);
                if (!response) {
                    if (heapRejected || buildBusy) {
                        sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                        return;
                    }
                    request->send(500, "text/plain", "Failed to load light web interface");
                    return;
                }
                sendPreparedAssetResponse(request, response, &forensicMeta);
                return;
            }
            LOGW("Light web assets missing; serving PROGMEM rescue UI");
            sendRescuePage(request);
            return;
        }
        if (!request->hasParam("page")) {
            if (mode == NetworkAccessMode::AccessPoint) {
                if (request->hasParam("full")) {
                    request->redirect("/webinterface?full=1&page=page-wifi");
                    return;
                }
                request->redirect("/webinterface?page=page-wifi");
                return;
            }
        }
        if (fullUiAssetsAvailable()) {
            SpiffsAssetForensicMeta forensicMeta{};
            bool heapRejected = false;
            bool buildBusy = false;
            AsyncWebServerResponse* response =
                beginSpiffsAssetResponse(
                    request, "/webinterface/index.html", "text/html", false, nullptr, &forensicMeta, &heapRejected, &buildBusy);
            if (!response) {
                if (heapRejected || buildBusy) {
                    sendTinyBusyJson_(request, heapRejected ? "low_memory" : "asset_build_busy");
                    return;
                }
                request->send(500, "text/plain", "Failed to load web interface");
                return;
            }
            sendPreparedAssetResponse(request, response, &forensicMeta);
            return;
        }
        LOGW("Full web assets missing; serving PROGMEM rescue UI");
        sendRescuePage(request);
    });
    server_.on("/webinterface/", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });
    server_.on("/favicon.ico", HTTP_GET, [](AsyncWebServerRequest* request) { request->redirect("/webinterface/favicon.png"); });
    server_.on("/webserial", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity_();
        AsyncWebServerResponse* response = request->beginResponse(200, "text/html", kWebSerialLogPage);
        addNoCacheHeaders_(response);
        request->send(response);
    });

    server_.on("/webinterface/health", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity_();
        request->send(200, "text/plain", "ok");
    });
    server_.on("/webserial/health", HTTP_GET, [this](AsyncWebServerRequest* request) {
        noteHttpActivity_();
        request->redirect("/webinterface/health");
    });
    server_.on("/api/network/mode", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/network/mode");
        NetworkAccessMode mode = NetworkAccessMode::None;
        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        if (netAccessSvc_ && netAccessSvc_->mode) {
            mode = netAccessSvc_->mode(netAccessSvc_->ctx);
        } else if (wifiSvc_ && wifiSvc_->isConnected && wifiSvc_->isConnected(wifiSvc_->ctx)) {
            mode = NetworkAccessMode::Station;
        }

        const char* modeTxt = "none";
        if (mode == NetworkAccessMode::Station) modeTxt = "station";
        else if (mode == NetworkAccessMode::AccessPoint) modeTxt = "ap";
        const char* transportTxt = networkTransport_(mode);

        char ip[16] = {0};
        (void)getNetworkIp_(ip, sizeof(ip), nullptr);

        char out[128] = {0};
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":true,\"mode\":\"%s\",\"transport\":\"%s\",\"ip\":\"%s\"}",
                               modeTxt,
                               transportTxt,
                               ip);
        if (n <= 0 || (size_t)n >= sizeof(out)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"network.mode\"}}");
            return;
        }
        request->send(200, "application/json", out);
    });
    server_.on("/generate_204", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });
    server_.on("/gen_204", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });
    server_.on("/hotspot-detect.html", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });
    server_.on("/connecttest.txt", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });
    server_.on("/ncsi.txt", HTTP_GET, [webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        request->redirect(webInterfaceLandingUrl());
    });

    // Legacy RemoteDisplay 0.7.1 (dual-slot build) and 0.7.2 support
    // raw HTTP firmware POST but not iframe/postMessage or pull.
    // The release host is taken from Flow.io's existing OTA configuration,
    // never from a browser-supplied arbitrary URL. No CORS/server changes.
    server_.on("/api/upgrade/remote-legacy/start", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/upgrade/remote-legacy/start");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!hmiSvc_ && services_) hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
        bool enabled = false, connected = false;
        char peerIp[16]{};
        if (!hmiSvc_ || !hmiSvc_->getRemoteDisplayStatus ||
            !hmiSvc_->getRemoteDisplayStatus(hmiSvc_->ctx, &enabled, &connected, nullptr) ||
            !enabled || !connected || !hmiSvc_->getRemoteDisplayIp ||
            !hmiSvc_->getRemoteDisplayIp(hmiSvc_->ctx, peerIp, sizeof(peerIp))) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"remote_udp_peer_unavailable\"}");
            return;
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->configJson ||
            remoteNextionOtaBusy() ||
            (fwUpdateSvc_->isBusy && fwUpdateSvc_->isBusy(fwUpdateSvc_->ctx))) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"error\":\"flowio_ota_busy_or_unavailable\"}");
            return;
        }
        char filename[96]{}, sha[65]{}, sizeText[16]{};
        if (!copyRequestParamValue_(request, "filename", true, filename, sizeof(filename)) ||
            !copyRequestParamValue_(request, "sha256", true, sha, sizeof(sha)) ||
            !copyRequestParamValue_(request, "size", true, sizeText, sizeof(sizeText))) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"migration_metadata_invalid\"}");
            return;
        }
        char* sizeEnd = nullptr;
        const unsigned long size = strtoul(sizeText, &sizeEnd, 10);
        if (!sizeText[0] || !sizeEnd || *sizeEnd != '\0' ||
            size < 4096UL || size > 0x180000UL) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"migration_image_size_invalid\"}");
            return;
        }

        char config[256]{};
        if (!fwUpdateSvc_->configJson(fwUpdateSvc_->ctx, config, sizeof(config))) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_host_unavailable\"}");
            return;
        }
        StaticJsonDocument<256> cfg;
        if (deserializeJson(cfg, config)) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_config_invalid\"}");
            return;
        }
        String host = String(cfg["update_host"] | "");
        if (!cfg["update_path"].is<const char*>()) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_config_invalid\"}");
            return;
        }
        String path = String(cfg["update_path"].as<const char*>());
        host.trim();
        path.trim();
        if (!host.startsWith("http://")) host = "http://" + host;
        while (host.endsWith("/")) host.remove(host.length() - 1);
        while (path.endsWith("/") && path.length() > 1U) path.remove(path.length() - 1);
        if (!path.startsWith("/")) path = "/" + path;
        // Only the configured private IPv4 release host and canonical configured
        // directory are eligible. No DNS/redirects/credentials/arbitrary URLs.
        String authority = host.startsWith("http://") ? host.substring(7) : "";
        const int colon = authority.indexOf(':');
        String ipText = colon < 0 ? authority : authority.substring(0, colon);
        IPAddress releaseIp;
        const bool privateLan =
            releaseIp.fromString(ipText) &&
            (releaseIp[0] == 10U ||
             (releaseIp[0] == 172U && releaseIp[1] >= 16U && releaseIp[1] <= 31U) ||
             (releaseIp[0] == 192U && releaseIp[1] == 168U));
        bool portValid = true;
        if (colon >= 0) {
            const String portText = authority.substring(colon + 1);
            const long port = portText.toInt();
            portValid = !portText.isEmpty() && port >= 1 && port <= 65535;
            for (size_t i = 0U; i < portText.length(); ++i)
                if (portText[i] < '0' || portText[i] > '9') portValid = false;
        }
        bool pathValid = true;
        if (path != "/") {
            size_t start = 1U;
            for (size_t i = 1U; i <= path.length(); ++i) {
                if (i == path.length() || path[i] == '/') {
                    const String segment = path.substring(start, i);
                    if (segment.isEmpty() || segment == "." || segment == "..") pathValid = false;
                    start = i + 1U;
                } else {
                    const char c = path[i];
                    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) pathValid = false;
                }
            }
        }
        if (!privateLan || !portValid || !pathValid) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"release_host_not_private_lan\"}");
            return;
        }
        const String source = host + (path == "/" ? String("") : path) + "/" + filename;
        if (source.length() >= 256U) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"release_url_too_long\"}");
            return;
        }
        char error[96]{};
        if (!legacyRemoteOtaStart(source.c_str(), filename, peerIp, (size_t)size,
                                  sha, hmiSvc_, error, sizeof(error))) {
            // Fixed internal error identifiers: safe as a JSON string.
            char response[160]{};
            snprintf(response, sizeof(response), "{\"ok\":false,\"error\":\"%s\"}", error);
            request->send(409, "application/json", response);
            return;
        }
        request->send(202, "application/json",
                      "{\"ok\":true,\"state\":\"queued\"}");
    });

    server_.on("/api/upgrade/remote-legacy/status", HTTP_GET, [](AsyncWebServerRequest* request) {
        char status[224]{};
        if (!legacyRemoteOtaStatus(status, sizeof(status))) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"error\":\"migration_status_unavailable\"}");
            return;
        }
        request->send(200, "application/json", status);
    });

    // Nextion is physically attached to RemoteDisplay, not the Waveshare.
    // Avoid the browser-origin/UDP-origin mismatch entirely: Flow.io's
    // worker connects from the actual UDP-paired S3 IP to the RemoteDisplay
    // and watches ONE streaming HTTP response. The RemoteDisplay performs
    // preverified TFT pull + acknowledged UART writes; no CORS, local .tft
    // file selection, or modifications to the HTTP release server.
    server_.on("/api/upgrade/remote-nextion/start", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/upgrade/remote-nextion/start");
        if (!hmiSvc_ && services_) hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        bool enabled = false, connected = false;
        char peerIp[16]{};
        HmiDisplayIdentity physical{};
        if (!hmiSvc_ || !hmiSvc_->getRemoteDisplayStatus ||
            !hmiSvc_->getRemoteDisplayStatus(hmiSvc_->ctx, &enabled, &connected, nullptr) ||
            !enabled || !connected || !hmiSvc_->getRemoteDisplayIp ||
            !hmiSvc_->getRemoteDisplayIp(hmiSvc_->ctx, peerIp, sizeof(peerIp))) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"remote_nextion_udp_identity_unavailable\"}");
            return;
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->configJson || legacyRemoteOtaBusy() ||
            (fwUpdateSvc_->isBusy && fwUpdateSvc_->isBusy(fwUpdateSvc_->ctx))) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"error\":\"remote_or_flowio_ota_busy\"}");
            return;
        }
        char filename[96]{}, sha[65]{}, sizeText[16]{};
        char recoveryModel[HMI_DISPLAY_MODEL_TEXT_MAX]{};
        const bool recoveryRequested = request->hasParam("recovery_model", true);
        if (recoveryRequested &&
            (!copyRequestParamValue_(request, "recovery_model", true,
                                     recoveryModel, sizeof(recoveryModel)) ||
             !NextionTftRecovery::supportedModel(recoveryModel))) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"invalid_nextion_recovery_model\"}");
            return;
        }
        // Never allow an explicit selection to override a real UART model.
        const bool detected = hmiSvc_->getActiveDisplayIdentity &&
            hmiSvc_->getActiveDisplayIdentity(hmiSvc_->ctx, &physical) &&
            physical.compatibility[0];
        if (!detected && !recoveryRequested) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"remote_nextion_udp_identity_unavailable\"}");
            return;
        }
        if (detected && recoveryRequested &&
            !isNextionDisplayCompatible(physical, recoveryModel)) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"error\":\"tft_recovery_model_mismatch\"}");
            return;
        }
        const char* selectedModel = recoveryRequested ? recoveryModel : physical.compatibility;
        if (!NextionTftRecovery::supportedModel(selectedModel)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"unsupported_nextion_recovery_model\"}");
            return;
        }
        if (!copyRequestParamValue_(request, "filename", true, filename, sizeof(filename)) ||
            !copyRequestParamValue_(request, "sha256", true, sha, sizeof(sha)) ||
            !copyRequestParamValue_(request, "size", true, sizeText, sizeof(sizeText))) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"invalid_remote_nextion_tft_metadata\"}");
            return;
        }
        char* sizeEnd = nullptr;
        const unsigned long size = strtoul(sizeText, &sizeEnd, 10);
        if (!sizeText[0] || !sizeEnd || *sizeEnd != '\0' ||
            size < 256UL || size > 8UL * 1024UL * 1024UL) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"invalid_remote_nextion_tft_size\"}");
            return;
        }
        char config[256]{};
        if (!fwUpdateSvc_->configJson(fwUpdateSvc_->ctx, config, sizeof(config))) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_host_unavailable\"}");
            return;
        }
        StaticJsonDocument<256> cfg;
        if (deserializeJson(cfg, config)) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_config_invalid\"}");
            return;
        }
        String host = String(cfg["update_host"] | "");
        if (!cfg["update_path"].is<const char*>()) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"error\":\"release_config_invalid\"}");
            return;
        }
        String path = String(cfg["update_path"].as<const char*>());
        host.trim();
        path.trim();
        if (!host.startsWith("http://")) host = "http://" + host;
        while (host.endsWith("/")) host.remove(host.length() - 1);
        while (path.endsWith("/") && path.length() > 1U) path.remove(path.length() - 1);
        if (!path.startsWith("/")) path = "/" + path;

        const String authority = host.startsWith("http://") ? host.substring(7) : "";
        const int colon = authority.indexOf(':');
        const String hostIpText = colon < 0 ? authority : authority.substring(0, colon);
        IPAddress releaseIp;
        const bool privateLan =
            releaseIp.fromString(hostIpText) &&
            (releaseIp[0] == 10U ||
             (releaseIp[0] == 172U && releaseIp[1] >= 16U && releaseIp[1] <= 31U) ||
             (releaseIp[0] == 192U && releaseIp[1] == 168U));
        bool portValid = true;
        if (colon >= 0) {
            const String portText = authority.substring(colon + 1);
            const long port = portText.toInt();
            portValid = !portText.isEmpty() && port >= 1 && port <= 65535;
            for (size_t i = 0U; i < portText.length(); ++i)
                if (portText[i] < '0' || portText[i] > '9') portValid = false;
        }
        bool pathValid = true;
        if (path != "/") {
            size_t start = 1U;
            for (size_t i = 1U; i <= path.length(); ++i) {
                if (i == path.length() || path[i] == '/') {
                    const String segment = path.substring(start, i);
                    if (segment.isEmpty() || segment == "." || segment == "..") pathValid = false;
                    start = i + 1U;
                } else {
                    const char c = path[i];
                    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                          (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) pathValid = false;
                }
            }
        }
        if (!privateLan || !portValid || !pathValid) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"release_host_not_private_lan\"}");
            return;
        }
        const String source = host + (path == "/" ? String("") : path) + "/" + filename;
        if (source.length() >= 256U) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"error\":\"release_url_too_long\"}");
            return;
        }
        char error[96]{};
        if (!remoteNextionOtaStart(source.c_str(), filename, peerIp, (size_t)size,
                                   sha, recoveryRequested ? selectedModel : nullptr,
                                   hmiSvc_, error, sizeof(error))) {
            char response[160]{};
            snprintf(response, sizeof(response), "{\"ok\":false,\"error\":\"%s\"}", error);
            request->send(409, "application/json", response);
            return;
        }
        request->send(202, "application/json", "{\"ok\":true,\"state\":\"queued\"}");
    });

    server_.on("/api/upgrade/remote-nextion/status", HTTP_GET, [](AsyncWebServerRequest* request) {
        char status[224]{};
        if (!remoteNextionOtaStatus(status, sizeof(status))) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"error\":\"remote_nextion_status_unavailable\"}");
            return;
        }
        request->send(200, "application/json", status);
    });

    auto fwStatusHandler = [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/fwupdate/status");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->statusJson) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.status\"}}");
            return;
        }

        // Paired OTA now reports stage + stage-local percentage alongside
        // the existing diagnostics. Reserve enough space even when the
        // status also carries a long error and a last-operation receipt.
        char out[640] = {0};
        if (!fwUpdateSvc_->statusJson(fwUpdateSvc_->ctx, out, sizeof(out))) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.status\"}}");
            return;
        }
        request->send(200, "application/json", out);
    };
    server_.on("/fwupdate/status", HTTP_GET, fwStatusHandler);
    server_.on("/api/fwupdate/status", HTTP_GET, fwStatusHandler);

    server_.on("/api/fwupdate/config", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/fwupdate/config");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->configJson) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.config\"}}");
            return;
        }

        char out[512] = {0};
        if (!fwUpdateSvc_->configJson(fwUpdateSvc_->ctx, out, sizeof(out))) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.config\"}}");
            return;
        }
        request->send(200, "application/json", out);
    });

    server_.on("/api/fwupdate/check", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/fwupdate/check");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->startManifestCheck) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        char err[128] = {0};
        uint32_t requestId = 0U;
        if (!fwUpdateSvc_->startManifestCheck(fwUpdateSvc_->ctx,
                                              &requestId,
                                              err,
                                              sizeof(err))) {
            sanitizeJsonString_(err);
            char msg[320] = {0};
            const int n = snprintf(msg,
                                   sizeof(msg),
                                   "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\",\"msg\":\"%s\"}}",
                                   err[0] ? err : "failed");
            const int status =
                strstr(err, "storage unavailable") ? 503 : 409;
            request->send(status,
                          "application/json",
                          (n > 0 && (size_t)n < sizeof(msg))
                              ? msg
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        char out[128] = {0};
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":true,\"request_id\":%lu,\"state\":\"queued\"}",
                               (unsigned long)requestId);
        request->send((n > 0 && (size_t)n < sizeof(out)) ? 202 : 500,
                      "application/json",
                      (n > 0 && (size_t)n < sizeof(out))
                          ? out
                          : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\"}}");
    });

    server_.on("/api/fwupdate/check", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/fwupdate/check");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->manifestCheckStatus ||
            !fwUpdateSvc_->copyManifestResult) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        const int32_t requestIdRaw = requestIntParam_(request, "request_id", 0);
        if (requestIdRaw <= 0) {
            request->send(400,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"fwupdate.check.request_id\"}}");
            return;
        }

        FirmwareManifestCheckSnapshot snapshot{};
        const uint32_t requestId = (uint32_t)requestIdRaw;
        if (!fwUpdateSvc_->manifestCheckStatus(fwUpdateSvc_->ctx,
                                               requestId,
                                               &snapshot)) {
            request->send(404,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"fwupdate.check.request_id\"}}");
            return;
        }

        if (snapshot.state == FirmwareManifestCheckState::Queued ||
            snapshot.state == FirmwareManifestCheckState::Downloading) {
            char out[160] = {0};
            const int n = snprintf(out,
                                   sizeof(out),
                                   "{\"ok\":true,\"request_id\":%lu,\"state\":\"%s\",\"ts_ms\":%lu}",
                                   (unsigned long)snapshot.requestId,
                                   firmwareManifestCheckStateName_(snapshot.state),
                                   (unsigned long)snapshot.updatedAtMs);
            request->send((n > 0 && (size_t)n < sizeof(out)) ? 202 : 500,
                          "application/json",
                          (n > 0 && (size_t)n < sizeof(out))
                              ? out
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        if (snapshot.state == FirmwareManifestCheckState::Error) {
            sanitizeJsonString_(snapshot.message);
            char out[320] = {0};
            const int n = snprintf(out,
                                   sizeof(out),
                                   "{\"ok\":false,\"request_id\":%lu,\"state\":\"error\","
                                   "\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\",\"msg\":\"%s\"}}",
                                   (unsigned long)snapshot.requestId,
                                   snapshot.message[0] ? snapshot.message : "failed");
            request->send((n > 0 && (size_t)n < sizeof(out)) ? 502 : 500,
                          "application/json",
                          (n > 0 && (size_t)n < sizeof(out))
                              ? out
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        if (snapshot.state != FirmwareManifestCheckState::Ready) {
            request->send(409,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidState\",\"where\":\"fwupdate.check\"}}");
            return;
        }

        auto state = std::make_shared<FirmwareManifestResponseChunkState>();
        if (!state || !state->begin(fwUpdateSvc_, snapshot)) {
            request->send(503,
                          "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"LowMemory\",\"where\":\"fwupdate.check.response\"}}");
            return;
        }
        AsyncWebServerResponse* response =
            request->beginChunkedResponse("application/json",
                                          [state](uint8_t* buffer, size_t maxLen, size_t) -> size_t {
                                              return state->fill(buffer, maxLen);
                                          });
        addNoCacheHeaders_(response);
        request->send(response);
    });

    server_.on("/api/fwupdate/config", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/fwupdate/config");
        if (!fwUpdateSvc_ && services_) {
            fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
        }
        if (!fwUpdateSvc_ || !fwUpdateSvc_->setConfig) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.set_config\"}}");
            return;
        }

        char hostStr[192] = {0};
        char updatePathStr[192] = {0};
        const bool hasHost = copyRequestParamValue_(request, "update_host", true, hostStr, sizeof(hostStr), "");
        const bool hasUpdatePath =
            copyRequestParamValue_(request, "update_path", true, updatePathStr, sizeof(updatePathStr), "");

        char err[96] = {0};
        if (!fwUpdateSvc_->setConfig(fwUpdateSvc_->ctx,
                                     hasHost ? hostStr : nullptr,
                                     hasUpdatePath ? updatePathStr : nullptr,
                                     err,
                                     sizeof(err))) {
            sanitizeJsonString_(err);
            char out[288] = {0};
            const int n = snprintf(out,
                                   sizeof(out),
                                   "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.set_config\",\"msg\":\"%s\"}}",
                                   err[0] ? err : "failed");
            request->send(409,
                          "application/json",
                          (n > 0 && (size_t)n < sizeof(out))
                              ? out
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.set_config\"}}");
            return;
        }

        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigActivity_("Mise à jour",
                            "fwupdate",
                            (uint16_t)((hasHost ? 1U : 0U) + (hasUpdatePath ? 1U : 0U)),
                            actor);
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/wifi/config", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/wifi/config");
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.config.get\"}}");
            return;
        }

        char wifiJson[320] = {0};
        if (!cfgStore_->toJsonModule("wifi", wifiJson, sizeof(wifiJson), nullptr, false)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.config.get\"}}");
            return;
        }

        StaticJsonDocument<320> doc;
        const DeserializationError err = deserializeJson(doc, wifiJson);
        if (err || !doc.is<JsonObjectConst>()) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidData\",\"where\":\"wifi.config.get\"}}");
            return;
        }

        JsonObjectConst root = doc.as<JsonObjectConst>();
        bool enabled = root["enabled"] | true;
        const char* ssid = root["ssid"] | "";
        const char* pass = root["pass"] | "";

        char ssidSafe[96] = {0};
        char passSafe[96] = {0};
        snprintf(ssidSafe, sizeof(ssidSafe), "%s", ssid ? ssid : "");
        snprintf(passSafe, sizeof(passSafe), "%s", pass ? pass : "");
        sanitizeJsonString_(ssidSafe);
        sanitizeJsonString_(passSafe);

        char out[360] = {0};
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":true,\"enabled\":%s,\"ssid\":\"%s\",\"pass\":\"%s\"}",
                               enabled ? "true" : "false",
                               ssidSafe,
                               passSafe);
        if (n <= 0 || (size_t)n >= sizeof(out)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.config.get\"}}");
            return;
        }
        request->send(200, "application/json", out);
    });

    server_.on("/api/wifi/ap", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/wifi/ap");

        NetworkAccessMode mode = NetworkAccessMode::None;
        char ip[24] = {0};
        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        if (netAccessSvc_ && netAccessSvc_->mode) {
            mode = netAccessSvc_->mode(netAccessSvc_->ctx);
        }
        if (netAccessSvc_ && netAccessSvc_->getIP) {
            (void)netAccessSvc_->getIP(netAccessSvc_->ctx, ip, sizeof(ip));
        }
        if (ip[0] == '\0' && mode == NetworkAccessMode::AccessPoint) {
            const IPAddress apIp = WiFi.softAPIP();
            snprintf(ip, sizeof(ip), "%u.%u.%u.%u", apIp[0], apIp[1], apIp[2], apIp[3]);
        }

        char ssid[48] = {0};
        buildProvisioningApSsid_(ssid, sizeof(ssid));
        sanitizeJsonString_(ssid);
        sanitizeJsonString_(ip);

        char out[256] = {0};
        const char* modeTxt = "none";
        if (mode == NetworkAccessMode::Station) modeTxt = "sta";
        else if (mode == NetworkAccessMode::AccessPoint) modeTxt = "ap";
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":true,\"active\":%s,\"mode\":\"%s\",\"ssid\":\"%s\",\"pass\":\"flowio1234\",\"ip\":\"%s\",\"clients\":%u}",
                               mode == NetworkAccessMode::AccessPoint ? "true" : "false",
                               modeTxt,
                               ssid,
                               ip,
                               (unsigned)WiFi.softAPgetStationNum());
        request->send(200,
                      "application/json",
                      (n > 0 && (size_t)n < sizeof(out))
                          ? out
                          : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.ap\"}}");
    });

    server_.on("/api/mqtt/config", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/mqtt/config");
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"mqtt.config.get\"}}");
            return;
        }

        bool enabled = false;
        int32_t port = Limits::Mqtt::Defaults::Port;
        char host[96] = {0};
        char user[64] = {0};
        char pass[64] = {0};
        char baseTopic[48] = "flowio";
        char topicDeviceId[48] = {0};
        char deviceName[48] = {0};

        char mqttJson[640] = {0};
        if (cfgStore_->toJsonModule("mqtt", mqttJson, sizeof(mqttJson), nullptr, false)) {
            StaticJsonDocument<640> doc;
            const DeserializationError err = deserializeJson(doc, mqttJson);
            if (err || !doc.is<JsonObjectConst>()) {
                request->send(500, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"InvalidData\",\"where\":\"mqtt.config.get\"}}");
                return;
            }

            JsonObjectConst root = doc.as<JsonObjectConst>();
            enabled = root["enabled"] | false;
            port = root["port"] | Limits::Mqtt::Defaults::Port;
            snprintf(host, sizeof(host), "%s", root["host"] | "");
            snprintf(user, sizeof(user), "%s", root["user"] | "");
            snprintf(pass, sizeof(pass), "%s", root["pass"] | "");
            snprintf(baseTopic, sizeof(baseTopic), "%s", root["baseTopic"] | "flowio");
            snprintf(topicDeviceId, sizeof(topicDeviceId), "%s", root["topicDeviceId"] | "");
            snprintf(deviceName, sizeof(deviceName), "%s", root["deviceName"] | "");
        } else {
            LOGW("mqtt.config.get: module unavailable, returning defaults");
        }

        sanitizeJsonString_(host);
        sanitizeJsonString_(user);
        sanitizeJsonString_(pass);
        sanitizeJsonString_(baseTopic);
        sanitizeJsonString_(topicDeviceId);
        sanitizeJsonString_(deviceName);

        char out[640] = {0};
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":true,\"enabled\":%s,\"host\":\"%s\",\"port\":%ld,"
                               "\"user\":\"%s\",\"pass\":\"%s\",\"baseTopic\":\"%s\","
                               "\"topicDeviceId\":\"%s\",\"deviceName\":\"%s\"}",
                               enabled ? "true" : "false",
                               host,
                               (long)port,
                               user,
                               pass,
                               baseTopic,
                               topicDeviceId,
                               deviceName);
        request->send(200,
                      "application/json",
                      (n > 0 && (size_t)n < sizeof(out))
                          ? out
                          : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"mqtt.config.get\"}}");
    });

    server_.on("/api/wifi/config", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/wifi/config");
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.config.set\"}}");
            return;
        }

        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        const bool wasApProvisioning = netAccessSvc_ &&
                                       netAccessSvc_->mode &&
                                       (netAccessSvc_->mode(netAccessSvc_->ctx) == NetworkAccessMode::AccessPoint);

        char enabledStr[8] = {0};
        char ssid[96] = {0};
        char pass[96] = {0};
        copyRequestParamValue_(request, "enabled", true, enabledStr, sizeof(enabledStr), "1");
        const bool enabled = parseBoolParam_(enabledStr, true);
        copyRequestParamValue_(request, "ssid", true, ssid, sizeof(ssid), "");
        copyRequestParamValue_(request, "pass", true, pass, sizeof(pass), "");

        StaticJsonDocument<320> patch;
        JsonObject root = patch.to<JsonObject>();
        JsonObject wifi = root.createNestedObject("wifi");
        wifi["enabled"] = enabled;
        wifi["ssid"] = ssid;
        wifi["pass"] = pass;

        char patchJson[320] = {0};
        if (serializeJson(patch, patchJson, sizeof(patchJson)) == 0) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.config.set\"}}");
            return;
        }

        if (!cfgStore_->applyJson(patchJson)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.config.set\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigPatchActivity_("WiFi", patchJson, actor);

        if (!netAccessSvc_ && services_) {
            netAccessSvc_ = services_->get<NetworkAccessService>(ServiceId::NetworkAccess);
        }
        if (netAccessSvc_ && netAccessSvc_->notifyWifiConfigChanged) {
            netAccessSvc_->notifyWifiConfigChanged(netAccessSvc_->ctx);
        }

        if (wasApProvisioning) {
            scheduleReboot_(request, 1200U, "prov.done.wifi");
            return;
        }

        const bool provisioningConfigured =
            provisioningOnly_ &&
            provisioningDisableAfterConfigured_ &&
            isProvisioningConfigured_(cfgStore_, provisioningRequireMqttForConfigured_);
        if (provisioningConfigured) {
            scheduleReboot_(request, 1200U, "prov.done.wifi");
            return;
        }

        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/mqtt/config", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/mqtt/config");
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"mqtt.config.set\"}}");
            return;
        }

        char enabledStr[8] = {0};
        char host[96] = {0};
        char portStr[12] = {0};
        char user[64] = {0};
        char pass[64] = {0};
        char baseTopic[48] = {0};
        char topicDeviceId[48] = {0};
        char deviceName[48] = {0};
        copyRequestParamValue_(request, "enabled", true, enabledStr, sizeof(enabledStr), "0");
        copyRequestParamValue_(request, "host", true, host, sizeof(host), "");
        copyRequestParamValue_(request, "port", true, portStr, sizeof(portStr), "1883");
        copyRequestParamValue_(request, "user", true, user, sizeof(user), "");
        copyRequestParamValue_(request, "pass", true, pass, sizeof(pass), "");
        copyRequestParamValue_(request, "baseTopic", true, baseTopic, sizeof(baseTopic), "flowio");
        copyRequestParamValue_(request, "topicDeviceId", true, topicDeviceId, sizeof(topicDeviceId), "");
        copyRequestParamValue_(request, "deviceName", true, deviceName, sizeof(deviceName), "");

        const bool enabled = parseBoolParam_(enabledStr, false);
        int32_t port = (int32_t)atoi(portStr);
        if (port <= 0 || port > 65535) port = Limits::Mqtt::Defaults::Port;
        sanitizeJsonString_(host);
        sanitizeJsonString_(user);
        sanitizeJsonString_(pass);
        sanitizeJsonString_(baseTopic);
        sanitizeJsonString_(topicDeviceId);
        sanitizeJsonString_(deviceName);

        char patchJson[640] = {0};
        const int n = snprintf(patchJson,
                               sizeof(patchJson),
                               "{\"mqtt\":{\"enabled\":%s,\"host\":\"%s\",\"port\":%ld,"
                               "\"user\":\"%s\",\"pass\":\"%s\",\"baseTopic\":\"%s\","
                               "\"topicDeviceId\":\"%s\",\"deviceName\":\"%s\"}}",
                               enabled ? "true" : "false",
                               host,
                               (long)port,
                               user,
                               pass,
                               baseTopic,
                               topicDeviceId,
                               deviceName);
        if (n <= 0 || (size_t)n >= sizeof(patchJson)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"ArgsTooLarge\",\"where\":\"mqtt.config.set\"}}");
            return;
        }

        if (!cfgStore_->applyJson(patchJson)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"mqtt.config.set\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigPatchActivity_("MQTT", patchJson, actor);
        const bool provisioningConfigured =
            provisioningOnly_ &&
            provisioningDisableAfterConfigured_ &&
            isProvisioningConfigured_(cfgStore_, provisioningRequireMqttForConfigured_);
        if (provisioningConfigured) {
            scheduleReboot_(request, 1200U, "prov.done.mqtt");
            return;
        }

        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/wifi/scan", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/wifi/scan");
        if (!wifiSvc_ && services_) {
            wifiSvc_ = services_->get<WifiService>(ServiceId::Wifi);
        }
        if (!wifiSvc_ || !wifiSvc_->scanStatusJson) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.scan.get\"}}");
            return;
        }

        auto out = makeSpiRamObject<std::array<char, Limits::Wifi::Buffers::ScanStatusJson>>();
        if (!out) {
            sendTinyBusyJson_(request, "wifi_scan_memory");
            return;
        }
        if (!wifiSvc_->scanStatusJson(wifiSvc_->ctx, out->data(), out->size())) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.scan.get\"}}");
            return;
        }
        request->send(200, "application/json", out->data());
    });

    server_.on("/api/wifi/scan", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/wifi/scan");
        if (!wifiSvc_ && services_) {
            wifiSvc_ = services_->get<WifiService>(ServiceId::Wifi);
        }
        if (!wifiSvc_ || !wifiSvc_->requestScan) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"wifi.scan.start\"}}");
            return;
        }

        char forceStr[8] = {0};
        copyRequestParamValue_(request, "force", true, forceStr, sizeof(forceStr), "1");
        const bool force = parseBoolParam_(forceStr, true);
        if (!wifiSvc_->requestScan(wifiSvc_->ctx, force)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"wifi.scan.start\"}}");
            return;
        }

        request->send(202, "application/json", "{\"ok\":true,\"accepted\":true}");
    });

    server_.on("/api/flow/status", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flow/status",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        char srcStr[24] = {0};
        copyRequestParamValue_(request, "src", false, srcStr, sizeof(srcStr), "");
        LOGD("runtime.call route=/api/flow/status src=%s", srcStr[0] ? srcStr : "-");
        const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
        if (!sendWaveshareStatusCompactResponse_(request, dataStore_, cfgStore_, alarmSvc, services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"flow.status.local\"}}");
        }
        return;
    });

    server_.on("/api/flow/status/domain", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flow/status/domain",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        char srcStr[24] = {0};
        copyRequestParamValue_(request, "src", false, srcStr, sizeof(srcStr), "");
        LOGD("runtime.call route=/api/flow/status/domain src=%s", srcStr[0] ? srcStr : "-");
        if (!request->hasParam("d")) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"flow.status.domain\"}}");
            return;
        }
        FlowStatusDomain domain = FlowStatusDomain::System;
        char domainStr[16] = {0};
        copyRequestParamValue_(request, "d", false, domainStr, sizeof(domainStr), "");
        LOGD("runtime.call route=/api/flow/status/domain src=%s domain=%s",
             srcStr[0] ? srcStr : "-",
             domainStr);
        if (!parseFlowStatusDomainParam_(domainStr, domain)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadDomain\",\"where\":\"flow.status.domain\"}}");
            return;
        }

        char domainBuf[768] = {0};
        const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
        if (!waveshareBuildStatusDomainJson_(domain, dataStore_, cfgStore_, alarmSvc, services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr, domainBuf, sizeof(domainBuf))) {
            request->send(200, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"flow.status.domain.local\"}}");
            return;
        }
        LOGD("runtime.call route=/api/flow/status/domain src=%s domain=%s result=ok",
             srcStr[0] ? srcStr : "-",
             domainStr);
        request->send(200, "application/json", domainBuf);
        return;
    });

    server_.on("/api/runtime/manifest", HTTP_GET, [this, beginSpiffsAssetResponse, sendPreparedAssetResponse](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/manifest");
        LOGD("runtime.call route=/api/runtime/manifest");
        // Stored gzip-compressed in flash (about 40 KB instead of 650 KB) and
        // fixed for a firmware build: the browser keeps the versioned URL.
        AsyncWebServerResponse* response =
            request->beginResponse(200, "application/json", kRuntimeUiManifestJsonGz, kRuntimeUiManifestJsonGzSize);
        response->addHeader("Content-Encoding", "gzip");
        response->addHeader("Vary", "Accept-Encoding");
        addCacheAwareAssetHeaders_(request, response);
        request->send(response);
    });

    server_.on("/api/runtime/action", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/runtime/action",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);

        char runtimeIdText[12] = {0};
        char actionId[40] = {0};
        uint32_t runtimeIdRaw = 0U;
        if (!copyRequestParamValue_(request, "runtime_id", true, runtimeIdText, sizeof(runtimeIdText), "") ||
            !parseStrictUInt32Param_(runtimeIdText, runtimeIdRaw) ||
            runtimeIdRaw == 0U || runtimeIdRaw > UINT16_MAX ||
            !copyRequestParamValue_(request, "action_id", true, actionId, sizeof(actionId), "")) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"runtime.action.identity\"}}");
            return;
        }

        const RuntimeUiActionManifestItem* action =
            findRuntimeUiActionManifestItem((RuntimeUiId)runtimeIdRaw, actionId);
        if (!action) {
            request->send(404, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"runtime.action.manifest\"}}");
            return;
        }

        char args[96] = {0};
        if (action->inputType == RuntimeUiActionInputType::None) {
            snprintf(args, sizeof(args), "{}");
        } else {
            char inputText[32] = {0};
            if (!copyRequestParamValue_(request, "input", true, inputText, sizeof(inputText), "")) {
                request->send(400, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"MissingValue\",\"where\":\"runtime.action.input\"}}");
                return;
            }

            if (action->inputType == RuntimeUiActionInputType::Bool) {
                bool value = false;
                if (!parseStrictBoolParam_(inputText, value)) {
                    request->send(400, "application/json",
                                  "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"runtime.action.input.bool\"}}");
                    return;
                }
                snprintf(args,
                         sizeof(args),
                         "{\"%s\":%s}",
                         action->inputName,
                         value ? "true" : "false");
            } else if (action->inputType == RuntimeUiActionInputType::UInt32) {
                uint32_t value = 0U;
                if (!parseStrictUInt32Param_(inputText, value)) {
                    request->send(400, "application/json",
                                  "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"runtime.action.input.uint32\"}}");
                    return;
                }
                snprintf(args,
                         sizeof(args),
                         "{\"%s\":%lu}",
                         action->inputName,
                         (unsigned long)value);
            } else if (action->inputType == RuntimeUiActionInputType::Float) {
                char* end = nullptr;
                const float value = strtof(inputText, &end);
                if (end == inputText || *end || !isfinite(value)) {
                    request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\"}}");
                    return;
                }
                snprintf(args, sizeof(args), "{\"%s\":%.9g}", action->inputName, double(value));
            } else {
                request->send(500, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"InvalidMode\",\"where\":\"runtime.action.input.type\"}}");
                return;
            }
        }

        if (action->targetName && action->targetName[0]) {
            char targetText[12] = {0};
            uint32_t target = 0U;
            if (!copyRequestParamValue_(request, "target", true, targetText, sizeof(targetText), "") ||
                !parseStrictUInt32Param_(targetText, target)) {
                request->send(400, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"runtime.action.target\"}}");
                return;
            }
            // The field names and types are declared by the generated manifest.
            if (!appendRuntimeActionTarget(args, sizeof(args), action->targetName, target)) {
                request->send(500, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"runtime.action.arguments\"}}");
                return;
            }
        }

        if (!cmdSvc_ && services_) {
            cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        }
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.action.command\"}}");
            return;
        }

        char reply[448] = {0};
        LOGI("runtime action id=%u action=%s cmd=%s",
             (unsigned)runtimeIdRaw,
             action->actionId,
             action->command);
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx,
                                         action->command,
                                         args,
                                         nullptr,
                                         actor,
                                         reply,
                                         sizeof(reply));
        if (!ok) {
            request->send(409,
                          "application/json",
                          reply[0] != '\0'
                              ? reply
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"runtime.action.command\"}}");
            return;
        }
        request->send(200,
                      "application/json",
                      reply[0] != '\0' ? reply : "{\"ok\":true}");
    });

    server_.on("/api/runtime/alarms", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/runtime/alarms",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        LOGD("runtime.call route=/api/runtime/alarms");
        request->send(503, "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"Disabled\",\"where\":\"runtime.alarms.disabled\"}}");
    });

    server_.on("/api/io/topology", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/io/topology");
        LOGD("runtime.call route=/api/io/topology");
        sendIoResponseCache_(request, true);
    });

    server_.on("/api/io/runtime", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/io/runtime");
        LOGD("runtime.call route=/api/io/runtime");
        sendIoResponseCache_(request, false);
    });

    server_.on("/api/io/summary", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(410,
                      "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"Replaced\",\"where\":\"io.summary\","
                      "\"detail\":\"Use /api/io/topology and /api/io/runtime\"}}");
    });

    // Bounded JSON responses. Large temporary objects stay in PSRAM.
    auto sendBufferedJson = [](AsyncWebServerRequest* request, const std::shared_ptr<WebJsonBuffer>& body) {
        if (!body->finish()) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"ResponseCapacity\"}}");
            return;
        }
        auto* response = request->beginResponse("application/json", body->length(),
            [body](uint8_t* buffer, size_t length, size_t index) { return body->fillAt(buffer, length, index); });
        if (!response) { sendTinyBusyJson_(request, "json_response"); return; }
        addNoCacheHeaders_(response);
        request->send(response);
    };
    server_.on("/api/system/health", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/system/health");
        const auto* service = services_ ? services_->get<SystemHealthService>(ServiceId::SystemHealth) : nullptr;
        const auto snapshot = service && service->snapshot ? service->snapshot(service->ctx) : SystemHealthSnapshot{};
        constexpr size_t capacity = JSON_OBJECT_SIZE(4) + JSON_OBJECT_SIZE(6) +
                                    JSON_OBJECT_SIZE(4) + JSON_OBJECT_SIZE(2) + JSON_OBJECT_SIZE(8);
        StaticJsonDocument<capacity> doc;
        doc["ok"] = true;
        if (snapshot.sampledAtUs != 0U) {
            doc["sample_age_ms"] = (uint64_t(esp_timer_get_time()) - snapshot.sampledAtUs) / 1000U;
            auto tasks = doc.createNestedObject("tasks");
            tasks["running"] = snapshot.tasks.running;
            tasks["below_stack"] = snapshot.tasks.belowStackThreshold;
            tasks["late_starts"] = snapshot.tasks.lateStarts;
            tasks["work_overruns"] = snapshot.tasks.workOverruns;
            if (const auto& margin = snapshot.tasks.lowestMargin; margin.task) {
                auto lowest = tasks.createNestedObject("lowest_stack");
                lowest["task"] = margin.task;
                lowest["free_b"] = margin.freeBytes;
                lowest["threshold_b"] = margin.thresholdBytes;
                if (margin.sampledAtUs) {
                    lowest["sample_age_ms"] = (uint64_t(esp_timer_get_time()) - margin.sampledAtUs) / 1000U;
                }
            }
            if (const auto& duration = snapshot.tasks.longestWork; duration.task) {
                auto longest = tasks.createNestedObject("longest_work");
                longest["task"] = duration.task;
                longest["duration_us"] = duration.durationUs;
            }
            if (snapshot.eventBusAvailable) {
                const auto& queue = snapshot.eventBus;
                auto eventBus = doc.createNestedObject("event_bus");
                eventBus["capacity"] = queue.capacity;
                eventBus["queued"] = queue.queued;
                eventBus["peak"] = queue.peak;
                if (queue.queued) eventBus["oldest_age_us"] = queue.oldestAgeUs;
                if (queue.dequeued) eventBus["max_delay_us"] = queue.maxQueueDelayUs;
                eventBus["drops"] = uint64_t(queue.fullDrops) + queue.oversizeDrops + queue.missingPayloadDrops;
                eventBus["control_drops"] = queue.controlDrops;
                eventBus["retries"] = queue.fullRetries;
            }
        }
        if (doc.overflowed()) { sendTinyBusyJson_(request, "system_health_capacity"); return; }
        auto body = std::make_shared<WebJsonBuffer>(measureJson(doc) + 1U);
        if (!body->valid()) { sendTinyBusyJson_(request, "system_health_memory"); return; }
        serializeJson(doc, *body);
        sendBufferedJson(request, body);
    });
    server_.on("/api/history/pool", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        const auto* history = services_ ? services_->get<PoolHistoryService>(ServiceId::PoolHistory) : nullptr;
        const auto* store = services_ ? services_->get<DataStoreService>(ServiceId::DataStore) : nullptr;
        if (!history || !history->getSnapshot) { sendTinyBusyJson_(request, "history_unavailable"); return; }
        auto* memory = heap_caps_malloc(sizeof(PoolHistorySnapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!memory) { sendTinyBusyJson_(request, "history_memory"); return; }
        auto* snapshot = new (memory) PoolHistorySnapshot{};
        const bool ready = history->getSnapshot(history->ctx, snapshot);
        // Bounded PSRAM transport: fixed day summaries plus one entry per catalog value,
        // each carrying its eight daily records.
        constexpr size_t kDayBytes = 24U * 1024U, kValueBytes = 1536U;
        auto body = std::make_shared<WebJsonBuffer>(kDayBytes + (store && store->store ? store->store->values.historizedCount() : 0) * kValueBytes);
        SpiRamJsonDocument doc(4096);
        if (!body->valid() || doc.capacity() < 4096) {
            snapshot->~PoolHistorySnapshot(); heap_caps_free(memory);
            sendTinyBusyJson_(request, "history_memory"); return;
        }
        body->print("{\"ok\":true,\"ready\":"); body->print(ready ? "true" : "false");
        body->print(",\"days\":[");
        bool overflow = false;
        for (uint8_t age = 0; age <= POOL_HISTORY_COMPLETE_DAY_COUNT; ++age) {
            if (age) body->print(',');
            doc.clear();
            HistoryJson::day(doc.to<JsonObject>(), age ? snapshot->completeDays[age - 1] : snapshot->today);
            overflow |= doc.overflowed();
            serializeJson(doc, *body);
        }
        snapshot->~PoolHistorySnapshot(); heap_caps_free(memory);
        body->print("],\"values\":[");
        bool first = true;
        if (store && store->store) for (const auto& descriptor : kDataValues) {
            if (!dataValueHistorized(store->store->values, descriptor.id)) continue;
            ValueSnapshot value{}; ValueMetadata meta{};
            const bool defined = store->store->values.read(descriptor.id, value, &meta) &&
                dataValueCompatible(descriptor, meta);
            if (!defined || value.quality != ValueQuality::Valid) continue;
            if (!first) body->print(',');
            first = false;
            doc.clear(); doc["id"] = descriptor.id; doc["name"] = dataValueLabel(descriptor.id, meta);
            doc["group"] = descriptor.group; doc["mode"] = (uint8_t)meta.aggregation;
            doc["unit"] = (uint8_t)meta.unit; doc["type"] = (uint8_t)meta.type;
            doc["pending_restart"] =
                store->store->configuredHistory(descriptor.id) != store->store->values.history(descriptor.id);
            JsonArray days = doc.createNestedArray("days");
            for (uint8_t age = 0; age <= ValueHistory::PsramDays; ++age) {
                ValueHistoryRecord record{};
                if (history->readValue &&
                    history->readValue(history->ctx, descriptor.id, true, age, &record) && record.valid) {
                    JsonObject entry = days.createNestedObject();
                    HistoryJson::dailySummary(entry, record);
                    entry["current"] = age == 0;
                } else {
                    days.add(nullptr);
                }
            }
            if (doc.overflowed()) { sendTinyBusyJson_(request, "history_item_capacity"); return; }
            serializeJson(doc, *body);
        }
        body->print("]}");
        if (overflow) { sendTinyBusyJson_(request, "history_capacity"); return; }
        sendBufferedJson(request, body);
    });
    server_.on("/api/data/values", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        // Reserve once: AsyncResponseStream grows and copies on individual JSON writes.
        // Budget includes JSON escaping of each descriptor and runtime label.
        const bool sensorsOnly = request->hasParam("sondes");
        if (!ioSvc_ && services_) ioSvc_ = services_->get<IOServiceV2>(ServiceId::Io);
        size_t count = 0;
        for (const auto& descriptor : kDataValues) {
            ValueSnapshot sample{};
            if (!dataValueIsEquipment(descriptor) || (dataStore_ && dataStore_->values.read(descriptor.id, sample))) ++count;
        }
        auto body = std::make_shared<WebJsonBuffer>(32U + count * (sensorsOnly ? 512U : 950U));
        if (!body->valid()) { sendTinyBusyJson_(request, "data_values_memory"); return; }
        body->print("{\"ok\":true,\"values\":[");
        bool first = true;
        for (const auto& descriptor : kDataValues) {
            ValueSnapshot value{}; ValueMetadata meta{};
            const bool defined = dataStore_ && dataStore_->values.read(descriptor.id, value, &meta) && dataValueCompatible(descriptor, meta);
            if (dataValueIsEquipment(descriptor) && !defined) continue;
            // A value without a measurement yet (equipment switched off) is still
            // offered for the dashboard: its sonde shows "Indisponible" until then.
            if (sensorsOnly && (!defined || !dataStore_->values.usable(descriptor.id))) continue;
            if (!first) body->print(',');
            first = false;
            StaticJsonDocument<2048> item;
            item["id"] = descriptor.id;
            item["runtimeId"] = kDataRuntimeUiBase + descriptor.id;
            auto runtimeIds = item.createNestedArray("runtime_ids");
            if (!gDataValueRuntimeIds.forEach(descriptor.id, [&](RuntimeUiId id) { runtimeIds.add(id); })) {
                for (const auto& ui : kRuntimeUiManifestItems)
                    if (ui.dataValueId == descriptor.id) runtimeIds.add(ui.id);
            }
            item["reference"] = descriptor.reference;
            item["name"] = dataValueLabel(descriptor.id, meta);
            if (sensorsOnly) {
                item["available"] = value.quality == ValueQuality::Valid;
                if (item.overflowed()) { sendTinyBusyJson_(request, "sensor_catalog_capacity"); return; }
                serializeJson(item, *body);
                continue;
            }
            item["group"] = descriptor.group;
            item["kind"] = uint8_t(descriptor.kind);
            if (dataValueIsEquipment(descriptor) || descriptor.kind == DataValueKind::Tank || descriptor.kind == DataValueKind::Uptime)
                item["equipment_slot"] = descriptor.slot;
            // Hardware behind an IO input (IO_BACKEND_*): the page groups the
            // optional I2C sensors, the MCP23017 and the GPIO inputs by it.
            if (descriptor.kind == DataValueKind::Analog || descriptor.kind == DataValueKind::Digital ||
                descriptor.kind == DataValueKind::Counter) {
                const IoId ioId = descriptor.kind == DataValueKind::Analog
                    ? IoId(IO_ID_AI_BASE + descriptor.slot) : IoId(IO_ID_DI_BASE + descriptor.slot);
                const uint8_t backend = gIoInputBackends.get(ioSvc_, ioId);
                if (backend != IoInputBackendCache::kUnknown) item["io_backend"] = backend;
            }
            item["unit"] = defined ? meta.displayUnit : descriptor.unit;
            item["defined"] = defined;
            item["available"] = defined && value.quality == ValueQuality::Valid;
            item["publish_ha"] = dataStore_ && dataStore_->publishHa(descriptor.id);
            item["history"] = meta.history;
            item["usable"] = dataStore_ && dataStore_->values.usable(descriptor.id);
            item["configured_usable"] = dataStore_ && dataStore_->configuredUsable(descriptor.id);
            item["configured_publish_ha"] = dataStore_ && dataStore_->configuredPublishHa(descriptor.id);
            item["configured_history"] = dataStore_ && dataStore_->configuredHistory(descriptor.id);
            item["pending_restart"] = dataStore_ && (dataStore_->publishHa(descriptor.id) != dataStore_->configuredPublishHa(descriptor.id) ||
                (defined && meta.history != dataStore_->configuredHistory(descriptor.id)) ||
                dataStore_->values.usable(descriptor.id) != dataStore_->configuredUsable(descriptor.id));
            item["estimated"] = descriptor.kind == DataValueKind::Tank;
            item["precision"] = defined ? meta.precision : VALUE_PRECISION_NONE;
            // Display-only bounds stay in the local Web API. They are not part
            // of the Home Assistant publisher or MQTT runtime payload.
            item["has_display_range"] = defined && meta.hasDisplayRange;
            if (defined && meta.hasDisplayRange) {
                item["display_min"] = meta.displayMin;
                item["display_max"] = meta.displayMax;
            } else {
                item["display_min"] = nullptr;
                item["display_max"] = nullptr;
            }
            const auto defaultRange = defaultValueDisplayRange(descriptor.id);
            item["default_has_display_range"] = defaultRange.hasRange;
            if (defaultRange.hasRange) {
                item["default_display_min"] = defaultRange.min;
                item["default_display_max"] = defaultRange.max;
            } else {
                item["default_display_min"] = nullptr;
                item["default_display_max"] = nullptr;
            }
            char configPath[20];
            snprintf(configPath, sizeof(configPath), "data/value/d%03u", descriptor.id);
            item["config_path"] = configPath;
            if (defined && value.quality == ValueQuality::Valid) {
                if (meta.type == ValueType::UInt64) {
                    char exact[24]; snprintf(exact, sizeof(exact), "%llu", (unsigned long long)value.value.u64);
                    item["value"] = exact;
                } else item["value"] = valueAsDouble(meta.type, value.value);
            } else item["value"] = nullptr;
            if (item.overflowed()) { sendTinyBusyJson_(request, "data_values_item_capacity"); return; }
            serializeJson(item, *body);
        }
        body->print("]}");
        sendBufferedJson(request, body);
    });
    server_.on("/api/data/display", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!dataStore_ || !request->hasParam("id", true) || !request->hasParam("mode", true)) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_request\"}");
            return;
        }
        const String& rawId = request->getParam("id", true)->value();
        char* idEnd = nullptr;
        const long parsedId = strtol(rawId.c_str(), &idEnd, 10);
        if (!idEnd || *idEnd != '\0' || parsedId < 0 || parsedId >= ValueIds::Capacity ||
            !dataValueDescriptor(static_cast<ValueId>(parsedId))) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_value_id\"}");
            return;
        }
        ValueSnapshot sample{};
        ValueMetadata metadata{};
        const ValueId id = static_cast<ValueId>(parsedId);
        if (!dataStore_->values.read(id, sample, &metadata) || metadata.type == ValueType::Bool) {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"range_not_supported\"}");
            return;
        }
        const String& mode = request->getParam("mode", true)->value();
        ValueDisplayRange range{};
        if (mode == "default") {
            range = defaultValueDisplayRange(id);
        } else if (mode == "none") {
            range = {};
        } else if (mode == "custom" && request->hasParam("min", true) && request->hasParam("max", true)) {
            const String& rawMin = request->getParam("min", true)->value();
            const String& rawMax = request->getParam("max", true)->value();
            char* minEnd = nullptr;
            char* maxEnd = nullptr;
            range.min = strtod(rawMin.c_str(), &minEnd);
            range.max = strtod(rawMax.c_str(), &maxEnd);
            range.hasRange = true;
            if (rawMin.isEmpty() || rawMax.isEmpty() || !minEnd || minEnd == rawMin.c_str() ||
                *minEnd != '\0' || !maxEnd || maxEnd == rawMax.c_str() || *maxEnd != '\0' ||
                !validDisplayRange(range.min, range.max)) {
                request->send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_range\"}");
                return;
            }
        } else {
            request->send(400, "application/json", "{\"ok\":false,\"error\":\"invalid_mode\"}");
            return;
        }
        if (!dataStore_->setDisplayRange(id, range)) {
            request->send(500, "application/json", "{\"ok\":false,\"error\":\"persistence_failed\"}");
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
    });
    server_.on("/api/history/value", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        auto readIndex = [request](const char* name, uint16_t limit, uint16_t& value) {
            if (!request->hasParam(name)) return false;
            const String& raw = request->getParam(name)->value();
            if (!raw.length() || raw.length() > 5) return false;
            uint32_t parsed = 0;
            for (size_t i = 0; i < raw.length(); ++i) {
                if (raw[i] < '0' || raw[i] > '9') return false;
                parsed = parsed * 10U + (raw[i] - '0');
            }
            if (parsed >= limit) return false;
            value = (uint16_t)parsed; return true;
        };
        uint16_t id = 0, daily = 0;
        if (!readIndex("id", ValueIds::Capacity, id) || !readIndex("daily", 2, daily)) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidIndex\"}}"); return;
        }
        const auto* history = services_ ? services_->get<PoolHistoryService>(ServiceId::PoolHistory) : nullptr;
        const auto* store = services_ ? services_->get<DataStoreService>(ServiceId::DataStore) : nullptr;
        ValueSnapshot value{}; ValueMetadata meta{};
        if (!history || !history->readValue || !store || !store->store) {
            sendTinyBusyJson_(request, "history_unavailable"); return;
        }
        if (!store->store->values.read(id, value, &meta)) {
            request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"UnknownValue\"}}"); return;
        }
        if (!dataValueHistorized(store->store->values, id)) {
            request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"UnavailableValue\"}}"); return;
        }
        auto body = std::make_shared<WebJsonBuffer>(12U * 1024U);
        SpiRamJsonDocument doc(768);
        if (!body->valid() || doc.capacity() < 768) { sendTinyBusyJson_(request, "history_memory"); return; }
        body->printf("{\"ok\":true,\"id\":%u,\"mode\":%u,\"type\":%u,\"unit\":%u,\"records\":[", id,
                     (unsigned)meta.aggregation, (unsigned)meta.type, (unsigned)meta.unit);
        bool first = true, overflow = false;
        const uint8_t count = daily ? ValueHistory::PsramDays : ValueHistory::PsramHours;
        for (uint8_t age = 0; age <= count; ++age) {
            ValueHistoryRecord record{};
            if (!history->readValue(history->ctx, id, daily != 0, age, &record) || !record.valid) continue;
            if (!first) body->print(',');
            first = false; doc.clear();
            HistoryJson::record(doc.to<JsonObject>(), record, daily != 0);
            doc["current"] = age == 0;
            overflow |= doc.overflowed(); serializeJson(doc, *body);
        }
        body->print("]}");
        if (overflow) { sendTinyBusyJson_(request, "history_capacity"); return; }
        sendBufferedJson(request, body);
    });

    server_.on("/api/runtime/alarm_options", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/alarm_options");
        const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
        if (!alarmSvc || !alarmSvc->listIds || !alarmSvc->readState) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.alarm_options\"}}");
            return;
        }
        AlarmId ids[Limits::Alarm::MaxAlarms]{};
        AlarmState alarms[Limits::Alarm::MaxAlarms]{};
        const uint8_t count = alarmSvc->listIds(alarmSvc->ctx, ids, (uint8_t)Limits::Alarm::MaxAlarms);
        for (uint8_t idx = 0; idx < count; ++idx) {
            if (!alarmSvc->readState(alarmSvc->ctx, ids[idx], &alarms[idx])) {
                request->send(503, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.alarm_options.state\"}}");
                return;
            }
        }
        SpiRamJsonDocument doc(768);
        if (doc.capacity() < 768U) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NoMemory\",\"where\":\"runtime.alarm_options\"}}");
            return;
        }
        AsyncResponseStream* response = request->beginResponseStream("application/json");
        addNoCacheHeaders_(response);
        response->print("{\"ok\":true,\"options\":[");
        for (uint8_t idx = 0; idx < count; ++idx) {
            if (idx) response->print(',');
            doc.clear();
            const AlarmState& alarm = alarms[idx];
            doc["value"] = (uint16_t)alarm.id;
            doc["label"] = alarm.title[0] ? alarm.title : alarm.code;
            doc["condition"] = (uint8_t)alarm.condition;
            doc["latchState"] = !alarm.latchEnabled ? 2U : (alarm.active ? 1U : 0U);
            doc["resettable"] = alarm.resettable;
            doc["automatic"] = !alarm.latchEnabled;
            if (alarm.lastRaisedUnixSec) doc["triggeredAt"] = alarm.lastRaisedUnixSec;
            else doc["triggeredAt"] = nullptr;
            serializeJson(doc, *response);
        }
        response->print("]}");
        request->send(response);
    });

    server_.on("/api/runtime/pooldevice_options", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/pooldevice_options");
        const PoolDeviceService* poolSvc = services_ ? services_->get<PoolDeviceService>(ServiceId::PoolDevice) : nullptr;
        if (!poolSvc || !poolSvc->meta) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.pooldevice_options\"}}");
            return;
        }

        // Dashboard management requests enabled devices only; configuration callers retain all slots.
        const bool enabledOnly = request->hasParam("enabled_only") && !request->hasParam("config");
        auto deviceStorage = makeSpiRamObject<std::array<PoolDeviceSvcMeta, POOL_DEVICE_MAX>>();
        if (!deviceStorage) {
            sendTinyBusyJson_(request, "pooldevice_memory");
            return;
        }
        auto& devices = *deviceStorage;
        uint8_t count = 0;
        for (uint8_t slot = 0; slot < POOL_DEVICE_MAX; ++slot) {
            PoolDeviceSvcMeta meta{};
            const PoolDeviceSvcStatus status = poolSvc->meta(poolSvc->ctx, slot, &meta);
            if (status == POOLDEV_SVC_ERR_UNKNOWN_SLOT) continue;
            if (status != POOLDEV_SVC_OK) {
                request->send(503, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"runtime.pooldevice_options.meta\"}}");
                return;
            }
            if (meta.used && (!enabledOnly || meta.enabled)) devices[count++] = meta;
        }

        // The configuration editor needs bindings and capabilities, not
        // dashboard telemetry, overrides, timers or cumulative metrics.
        const bool configOnly = request->hasParam("config");
        SpiRamJsonDocument deviceDoc(4096);
        if (deviceDoc.capacity() < 4096U) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NoMemory\",\"where\":\"runtime.pooldevice_options\"}}");
            return;
        }
        // Reserve once in PSRAM instead of growing the response on each JSON write.
        auto response = std::make_shared<WebJsonBuffer>((configOnly ? 32768U : 131072U));
        if (!response->valid()) { sendTinyBusyJson_(request, "pooldevice_options_memory"); return; }
        response->print("{\"ok\":true,\"options\":[");
        for (uint8_t idx = 0; idx < count; ++idx) {
            if (idx) response->print(',');
            deviceDoc.clear();
            deviceDoc["value"] = devices[idx].slot;
            deviceDoc["name"] = devices[idx].label[0] ? devices[idx].label : devices[idx].runtimeId;
            auto outputs = deviceDoc.createNestedArray("outputs");
            for (uint8_t n = 0; n < devices[idx].outputCount; ++n) outputs.add(devices[idx].outputs[n]);
            deviceDoc["readback"] = devices[idx].serialHasReadback || devices[idx].capabilities.kind == PoolControlKind::Mqtt;
            deviceDoc["kind"] = uint8_t(devices[idx].capabilities.kind);
            deviceDoc["unit"] = uint8_t(devices[idx].capabilities.unit);
            if (configOnly) {
                // Include disconnected outputs for tree labels, but keep the
                // list of assignable speed outputs restricted to writable ones.
                IoEndpointMeta output{};
                if (ioSvc_ && ioSvc_->meta &&
                    ioSvc_->meta(ioSvc_->ctx, IO_ID_DO_BASE + devices[idx].slot, &output) == IO_OK)
                    deviceDoc["outputName"] = output.name;
                serializeJson(deviceDoc, *response);
                continue;
            }
            writeActuatorControlJson(deviceDoc, devices[idx].control);
            PoolRefusalDetail refusal;
            if (devices[idx].control.supported && !devices[idx].control.available && poolSvc->overrideRefusal &&
                poolSvc->overrideRefusal(poolSvc->ctx, devices[idx].slot, !devices[idx].guidedOn, &refusal) == POOLDEV_SVC_OK &&
                refusal.reason != PoolRefusal::None)
                writePoolRefusalFields(deviceDoc.createNestedObject("override_refusal"), refusal);
            deviceDoc["deviceId"] = devices[idx].runtimeId;
            deviceDoc["domainSlot"] = devices[idx].commandSlot;
            PoolDeviceRuntimeStateEntry state{};
            const bool stateAvailable = dataStore_ && poolDeviceRuntimeState(*dataStore_, devices[idx].slot, state);
            deviceDoc["controllable"] = stateAvailable && devices[idx].enabled && devices[idx].driverReady &&
                poolSvc->writesEnabled && poolSvc->writesEnabled(poolSvc->ctx);
            deviceDoc["minimum"] = devices[idx].capabilities.minimum;
            deviceDoc["maximum"] = devices[idx].capabilities.maximum;
            auto steps = deviceDoc.createNestedArray("steps");
            for (uint8_t n = 0; n < devices[idx].capabilities.stepCount; ++n) steps.add(devices[idx].capabilities.steps[n]);
            deviceDoc["setpoint"] = state.desiredSetpoint;
            // Acceptance is distinct from physical convergence (phase Applied).
            // In Pending/Failed the previous acknowledgement is not this command.
            if (state.feedback.appliedValid &&
                (state.feedback.phase == PoolCommandPhase::Confirming || state.feedback.phase == PoolCommandPhase::Applied)) {
                deviceDoc["acceptedSetpoint"] = state.feedback.applied.setpoint;
            }
            deviceDoc["mode"] = devices[idx].guidedTarget.mode;
            auto modes = deviceDoc.createNestedArray("modes");
            for (uint8_t n = 0; n < devices[idx].runModes.count; ++n) modes.add(devices[idx].runModes.options[n].label);
            writePoolTelemetryJson(deviceDoc.as<JsonObject>(), devices[idx].telemetryProfile, state.feedback.telemetry, true);
            deviceDoc["desiredOn"] = state.desiredOn;
            deviceDoc["quality"] = uint8_t(state.feedback.quality);
            deviceDoc["phase"] = uint8_t(state.feedback.phase);
            deviceDoc["error"] = state.feedback.error;
            deviceDoc["communicationDegraded"] = state.feedback.communicationDegraded ||
                state.feedback.quality == PoolFeedbackQuality::Stale;
            if (state.feedback.hasObservation)
                deviceDoc["observationAgeMs"] = uint32_t(millis() - state.feedback.observedAtMs);
            if (stateAvailable && state.feedback.observedValid) {
                deviceDoc["observedSetpoint"] = state.feedback.observed.setpoint;
                deviceDoc["actualOn"] = state.actualOn;
            } else {
                deviceDoc["actualOn"] = nullptr;
            }
            char label[48] = {0};
            snprintf(label, sizeof(label), "%s (pd%u)",
                     devices[idx].label[0] ? devices[idx].label : devices[idx].runtimeId,
                     (unsigned)devices[idx].slot);
            deviceDoc["label"] = label;
            PoolDeviceRuntimeMetricsEntry metrics{};
            if (dataStore_ && poolDeviceRuntimeMetrics(*dataStore_, devices[idx].slot, metrics)) {
                JsonObject running = deviceDoc.createNestedObject("running");
                running["day_s"] = metrics.runningSecDay;
                running["week_s"] = metrics.runningSecWeek;
                running["month_s"] = metrics.runningSecMonth;
                running["total_s"] = metrics.runningSecTotal;
                JsonObject injected = deviceDoc.createNestedObject("injected");
                injected["day_ml"] = metrics.injectedMlDay;
                injected["week_ml"] = metrics.injectedMlWeek;
                injected["month_ml"] = metrics.injectedMlMonth;
                injected["total_ml"] = metrics.injectedMlTotal;
            } else {
                deviceDoc["running"] = nullptr;
                deviceDoc["injected"] = nullptr;
            }
            serializeJson(deviceDoc, *response);
        }
        response->print("],\"outputs\":[");
        if (ioSvc_ && ioSvc_->count && ioSvc_->idAt && ioSvc_->meta) {
            const auto total = ioSvc_->count(ioSvc_->ctx);
            bool first = true;
            for (uint8_t index = 0; index < total; ++index) {
                IoId id{};
                IoEndpointMeta output{};
                if (ioSvc_->idAt(ioSvc_->ctx, index, &id) != IO_OK ||
                    ioSvc_->meta(ioSvc_->ctx, id, &output) != IO_OK || !(output.capabilities & IO_CAP_W) ||
                    (output.kind != IO_KIND_DIGITAL_OUT && output.kind != IO_KIND_ANALOG_OUT)) continue;
                if (!first) response->print(',');
                first = false;
                deviceDoc.clear();
                deviceDoc["id"] = id;
                deviceDoc["name"] = output.name;
                deviceDoc["analog"] = output.kind == IO_KIND_ANALOG_OUT;
                deviceDoc["min"] = output.minValid;
                deviceDoc["max"] = output.maxValid;
                serializeJson(deviceDoc, *response);
            }
        }
        response->print("]}");
        sendBufferedJson(request, response);
    });

    server_.on("/api/runtime/web_sondes", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/web_sondes");
        if (!ensureWebSensorSelection_()) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"WebSensorConfigUnavailable\"}}");
            return;
        }
        RuntimeUiId selected[kWebDashboardMaxSensorSelections] = {};
        size_t count = 0U;
        if (!webParseSensorSelection_(webSensorSelection_, selected, kWebDashboardMaxSensorSelections, count)) {
            request->send(500, "application/json", "{\"ok\":false,\"err\":{\"code\":\"WebSensorConfigInvalid\"}}");
            return;
        }
        // Reserve once in PSRAM instead of growing the response on each JSON write.
        auto response = std::make_shared<WebJsonBuffer>(sizeof(webSensorPresentation_) + 1024U);
        if (!response->valid()) { sendTinyBusyJson_(request, "web_sondes_memory"); return; }
        response->print("{\"ok\":true,\"max\":");
        response->print((unsigned)kWebDashboardMaxSensorSelections);
        response->print(",\"ids\":[");
        for (size_t i = 0U; i < count; ++i) {
            if (i) response->print(',');
            response->print((unsigned)selected[i]);
        }
        response->print("],\"presentation\":");
        if (webValidateSensorPresentation_(webSensorPresentation_, nullptr, 0U) &&
            webSensorPresentation_[0] != '\0') {
            response->print(webSensorPresentation_);
        } else {
            response->print("[]");
        }
        response->print("}");
        sendBufferedJson(request, response);
    });

    server_.on("/api/runtime/web_sondes", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/web_sondes");
        if (!cfgStore_) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        char requested[sizeof(webSensorSelection_)] = {};
        if (!copyRequestParamValue_(request, "ids", true, requested, sizeof(requested), "")) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"MissingIds\"}}");
            return;
        }
        const AsyncWebParameter* rawSelectionParam = request->getParam("ids", true);
        if (!rawSelectionParam || rawSelectionParam->value().length() >= sizeof(requested)) {
            request->send(413, "application/json", "{\"ok\":false,\"err\":{\"code\":\"SelectionTooLong\"}}");
            return;
        }
        RuntimeUiId selected[kWebDashboardMaxSensorSelections] = {};
        size_t count = 0U;
        if (!webParseSensorSelection_(requested, selected, kWebDashboardMaxSensorSelections, count)) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidSensorSelection\"}}");
            return;
        }
        // Only known runtime measurement IDs can be saved through this endpoint.
        for (size_t i = 0U; i < count; ++i) {
            if (!findRuntimeUiManifestItem(selected[i])) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"UnknownSensorId\"}}");
                return;
            }
        }
        const bool hasPresentation = request->hasParam("presentation", true);
        const AsyncWebParameter* rawPresentation = hasPresentation
            ? request->getParam("presentation", true) : nullptr;
        // Never allocate an NVS presentation buffer on the AsyncTCP task's small stack.
        const char* presentation = rawPresentation
            ? rawPresentation->value().c_str() : nullptr;
        if (hasPresentation) {
            if (!rawPresentation ||
                rawPresentation->value().length() >= sizeof(webSensorPresentation_)) {
                request->send(413, "application/json", "{\"ok\":false,\"err\":{\"code\":\"PresentationTooLong\"}}");
                return;
            }
            if (!webValidateSensorPresentation_(presentation, selected, count)) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidPresentation\"}}");
                return;
            }
        }
        char normalized[sizeof(webSensorSelection_)] = {};
        size_t used = 0U;
        if (!count) snprintf(normalized, sizeof(normalized), "-");
        for (size_t i = 0U; i < count; ++i) {
            const int written = snprintf(normalized + used, sizeof(normalized) - used,
                                         "%s%u", i ? "," : "", (unsigned)selected[i]);
            if (written <= 0 || (size_t)written >= sizeof(normalized) - used) {
                request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"SelectionTooLong\"}}");
                return;
            }
            used += (size_t)written;
        }
        if (hasPresentation && !cfgStore_->set(webSensorPresentationVar_,
                                               presentation[0] ? presentation : "[]")) {
            request->send(500, "application/json", "{\"ok\":false,\"err\":{\"code\":\"PresentationSaveFailed\"}}");
            return;
        }
        if (!cfgStore_->set(webSensorSelectionVar_, normalized)) {
            request->send(500, "application/json", "{\"ok\":false,\"err\":{\"code\":\"SaveFailed\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigActivity_("Sondes Web", "hmi/web/sondes", (uint16_t)count, actor);
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/runtime/dashboard_slots", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/runtime/dashboard_slots");
        LOGD("runtime.call route=/api/runtime/dashboard_slots");
        if (!ensureWebSensorSelection_()) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"WebSensorConfigUnavailable\"}}");
            return;
        }
        // Reserve once in PSRAM instead of growing the response on each JSON write.
        auto response = std::make_shared<WebJsonBuffer>(128U * 1024U);
        if (!response->valid()) { sendTinyBusyJson_(request, "dashboard_slots_memory"); return; }
        response->print("{\"ok\":true,\"slots\":[");
        bool first = true;
        if (!ioSvc_ && services_) {
            ioSvc_ = services_->get<IOServiceV2>(ServiceId::Io);
        }
        {
            const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
            sendWaveshareDashboardSlotsResponse_(*response, first, dataStore_, cfgStore_, alarmSvc, ioSvc_, services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr, webSensorSelection_, webSensorPresentation_);
        }
        response->print("],\"alarm_slots\":[");
        bool firstAlarmSlot = true;
        {
            const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
            sendWaveshareAlarmDashboardSlotsResponse_(*response, firstAlarmSlot, cfgStore_, alarmSvc);
        }
        response->print("]}");
        sendBufferedJson(request, response);
    });

    server_.on("/api/runtime/values", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/runtime/values",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        LOGD("runtime.call route=/api/runtime/values method=GET");
        if (!request->hasParam("ids")) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"runtime.values.ids\"}}");
            return;
        }

        RuntimeUiId ids[kMaxRuntimeHttpIds] = {};
        size_t idCount = 0U;
        char idsCsv[768] = {0};
        const bool hasIds = copyRequestParamValue_(request, "ids", false, idsCsv, sizeof(idsCsv), "");
        if (!hasIds || !parseRuntimeUiIdsCsv_(idsCsv, ids, kMaxRuntimeHttpIds, idCount)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"runtime.values.ids\"}}");
            return;
        }
        LOGD("runtime.call route=/api/runtime/values method=GET ids=%u", (unsigned)idCount);

        {
            const AlarmService* alarmSvc = services_ ? services_->get<AlarmService>(ServiceId::Alarm) : nullptr;
            const PoolConfigurationService* poolCfgSvc = services_ ? services_->get<PoolConfigurationService>(ServiceId::PoolConfiguration) : nullptr;
            sendWaveshareLocalRuntimeValuesResponse_(request, dataStore_, cfgStore_, alarmSvc, poolCfgSvc, ids, idCount);
        }
    });

    server_.on("/api/flowcfg/modules", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flowcfg/modules",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"flowcfg.modules\"}}");
            return;
        }

        constexpr size_t kMaxModules = Limits::Config::Capacity::ModuleListMax;
        WebHeapCharBuffer moduleStorage(kMaxModules * sizeof(const char*));
        if (!moduleStorage.data) { sendTinyBusyJson_(request, "config_modules_memory"); return; }
        auto** modules = reinterpret_cast<const char**>(moduleStorage.data);
        const size_t moduleCount = cfgStore_->listModules(modules, kMaxModules);

        size_t responseCapacity = 64;
        for (size_t i = 0; i < moduleCount; ++i) responseCapacity += 6 * strlen(modules[i]) + 3;
        auto response = std::make_shared<WebJsonBuffer>(responseCapacity);
        if (!response->valid()) { sendTinyBusyJson_(request, "config_list_memory"); return; }
        response->print("{\"ok\":true,\"modules\":[");
        bool first = true;
        for (size_t i = 0; i < moduleCount; ++i) {
            if (!modules[i] || modules[i][0] == '\0') continue;
            if (!first) response->print(',');
            printJsonEscaped_(*response, modules[i]);
            first = false;
        }
        response->print("]}");
        sendBufferedJson(request, response);
        return;
    });

    server_.on("/api/flowcfg/children", HTTP_GET, [this, sendBufferedJson](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flowcfg/children",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"flowcfg.children\"}}");
            return;
        }

        char prefix[128] = {0};
        copyRequestParamValue_(request, "prefix", false, prefix, sizeof(prefix), "");
        size_t prefixLen = strnlen(prefix, sizeof(prefix));
        while (prefixLen > 0 && prefix[0] == '/') {
            memmove(prefix, prefix + 1, prefixLen);
            --prefixLen;
        }
        while (prefixLen > 0 && prefix[prefixLen - 1] == '/') {
            prefix[prefixLen - 1] = '\0';
            --prefixLen;
        }

        constexpr size_t kMaxModules = Limits::Config::Capacity::ModuleListMax;
        // Deduplicate only direct children, not the entire DataStore catalogue
        // on every click. The number of children cannot exceed registered keys.
        WebHeapCharBuffer childStorage(kMaxModules * (sizeof(const char*) + sizeof(size_t)));
        if (!childStorage.data) { sendTinyBusyJson_(request, "config_children_memory"); return; }
        auto** childStarts = reinterpret_cast<const char**>(childStorage.data);
        auto* childLens = reinterpret_cast<size_t*>(childStarts + kMaxModules);
        size_t childCount = 0;
        bool hasExact = false;

        size_t responseCapacity = 64;
        cfgStore_->visitModulePaths([&](const char* path) {
            const char* childStart = nullptr;
            size_t childLen = 0;
            bool exact = false;
            if (!childTokenForPrefix_(path, prefix, prefixLen, childStart, childLen, exact)) {
                if (exact) hasExact = true;
                return;
            }
            for (size_t j = 0; j < childCount; ++j) {
                if (tokensEqual_(childStart, childLen, childStarts[j], childLens[j])) return;
            }
            childStarts[childCount] = childStart;
            childLens[childCount++] = childLen;
            responseCapacity += childLen + 3; // quoted path token and comma
        });

        auto response = std::make_shared<WebJsonBuffer>(responseCapacity);
        if (!response->valid()) { sendTinyBusyJson_(request, "config_list_memory"); return; }
        response->print("{\"ok\":true,\"has_exact\":");
        response->print(hasExact ? "true" : "false");
        response->print(",\"children\":[");
        for (size_t i = 0; i < childCount; ++i) {
            if (i > 0) response->print(',');
            response->print('\"');
            for (size_t j = 0; j < childLens[i]; ++j) {
                response->print(childStarts[i][j]);
            }
            response->print('\"');
        }
        response->print("]}");
        sendBufferedJson(request, response);
        return;
    });

    server_.on("/api/flowcfg/module", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flowcfg/module",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"flowcfg.module\"}}");
            return;
        }
        if (!request->hasParam("name")) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"flowcfg.module.name\"}}");
            return;
        }

        char moduleStr[64] = {0};
        copyRequestParamValue_(request, "name", false, moduleStr, sizeof(moduleStr), "");
        if (moduleStr[0] == '\0') {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"flowcfg.module.name\"}}");
            return;
        }

        char moduleName[64] = {0};
        snprintf(moduleName, sizeof(moduleName), "%s", moduleStr);
        sanitizeJsonString_(moduleName);

        AsyncResponseStream* response = nullptr;
        const ModuleJsonStatus status = withModuleJson_(*cfgStore_, moduleStr, [&](const char* json) {
            response = request->beginResponseStream("application/json");
            addNoCacheHeaders_(response);
            response->print("{\"ok\":true,\"module\":");
            printJsonEscaped_(*response, moduleName);
            response->print(",\"truncated\":false,\"data\":");
            response->print(json);
            response->print('}');
        });
        if (status == ModuleJsonStatus::Ok) {
            request->send(response);
        } else if (status == ModuleJsonStatus::NotFound) {
            request->send(404, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"flowcfg.module.get\"}}");
        } else if (status == ModuleJsonStatus::NoMemory) {
            sendTinyBusyJson_(request, "web_scratch_alloc");
        } else {
            LOGW("flowcfg.module.get: module '%s' exceeds the JSON limit", moduleStr);
            request->send(507, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"PayloadTooLarge\",\"where\":\"flowcfg.module.get\"}}");
        }
    });

    // Several modules in one answer: the dashboard reads about ten PoolLogic
    // modules at start-up, one request each would cost a round trip apiece.
    // An unknown module is left out of "modules"; a module that cannot be
    // serialized fails the whole request and the page falls back to
    // /api/flowcfg/module.
    server_.on("/api/flowcfg/bundle", HTTP_GET, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flowcfg/bundle",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"flowcfg.bundle\"}}");
            return;
        }
        constexpr size_t kMaxModules = 16U;
        constexpr size_t kMaxResponseBytes = 48U * 1024U;
        char names[kMaxModules * 32U] = {0};
        copyRequestParamValue_(request, "names", false, names, sizeof(names), "");
        if (names[0] == '\0') {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"flowcfg.bundle.names\"}}");
            return;
        }

        AsyncResponseStream* response = request->beginResponseStream("application/json");
        addNoCacheHeaders_(response);
        response->print("{\"ok\":true,\"modules\":{");
        size_t count = 0U;
        size_t bytes = 0U;
        bool firstModule = true;
        ModuleJsonStatus failure = ModuleJsonStatus::Ok;
        char* cursor = names;
        while (cursor && *cursor && failure == ModuleJsonStatus::Ok) {
            char* comma = strchr(cursor, ',');
            if (comma) *comma = '\0';
            char module[64] = {0};
            snprintf(module, sizeof(module), "%s", cursor);
            cursor = comma ? comma + 1 : nullptr;
            if (module[0] == '\0') continue;
            if (++count > kMaxModules) {
                failure = ModuleJsonStatus::TooLarge;
                break;
            }
            char moduleName[64] = {0};
            snprintf(moduleName, sizeof(moduleName), "%s", module);
            sanitizeJsonString_(moduleName);
            const ModuleJsonStatus status = withModuleJson_(*cfgStore_, module, [&](const char* json) {
                bytes += strlen(json) + strlen(moduleName) + 4U;
                if (bytes > kMaxResponseBytes) return;
                if (!firstModule) response->print(',');
                firstModule = false;
                printJsonEscaped_(*response, moduleName);
                response->print(':');
                response->print(json);
            });
            if (status == ModuleJsonStatus::NoMemory || status == ModuleJsonStatus::TooLarge) {
                failure = status;
            } else if (bytes > kMaxResponseBytes) {
                failure = ModuleJsonStatus::TooLarge;
            }
        }
        if (failure != ModuleJsonStatus::Ok) {
            delete response;
            if (failure == ModuleJsonStatus::NoMemory) {
                sendTinyBusyJson_(request, "web_scratch_alloc");
            } else {
                request->send(507, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"PayloadTooLarge\",\"where\":\"flowcfg.bundle\"}}");
            }
            return;
        }
        response->print("}}");
        request->send(response);
    });

    server_.on("/api/flowcfg/apply", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request,
                                 "/api/flowcfg/apply",
                                 kHttpLatencyFlowCfgInfoMs,
                                 kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"flowcfg.apply\"}}");
            return;
        }
        if (!request->hasParam("patch", true)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\",\"where\":\"flowcfg.apply.patch\"}}");
            return;
        }

        const AsyncWebParameter* patchParam = request->getParam("patch", true);
        if (!patchParam || patchParam->value().length() > Limits::WebConfigPatchMaxBytes) {
            request->send(413, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"PayloadTooLarge\",\"where\":\"flowcfg.apply.patch\"}}");
            return;
        }
        const char* patchStr = patchParam->value().c_str();
        if (!cfgStore_->applyJson(patchStr)) {
            request->send(500, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"flowcfg.apply.exec\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigPatchActivity_("Config flow.io", patchStr, actor);
        request->send(200, "application/json", "{\"ok\":true}");
        return;
    });

    // Restore only the selected Waveshare analog input to compiled factory defaults.
    // No other input (notably i00..i07 or a00..a05) is modified.
    server_.on("/api/flowcfg/analog/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/flowcfg/analog/reset",
                                 kHttpLatencyFlowCfgInfoMs, kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        char slotText[8] = {};
        copyRequestParamValue_(request, "slot", true, slotText, sizeof(slotText), "");
        if (slotText[0] == '\0' || strlen(slotText) > 2U ||
            strspn(slotText, "0123456789") != strlen(slotText)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidSlot\"}}");
            return;
        }
        const unsigned slot = (unsigned)strtoul(slotText, nullptr, 10);
        if (slot >= Limits::Io::MaxAnalogEndpoints) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"InvalidSlot\"}}");
            return;
        }
        const auto* defaults = Profiles::Waveshare::IoLayout::analogDefaultForIoSlot(
            analogInputSlot((uint8_t)slot));
        // Unassigned analog inputs (a17..a20) retain the generic initial
        // definition: aNN name, no binding, unity coefficients and blank unit.
        char genericName[8] = {};
        snprintf(genericName, sizeof(genericName), "a%02u", slot);
        const char* factoryName = defaults ? defaults->name : genericName;
        const PhysicalPortId primaryPort = defaults ? defaults->bindingPort : IO_PORT_INVALID;
        const PhysicalPortId secondaryPort = defaults ? defaults->secondaryPort : IO_PORT_INVALID;
        const float primaryC0 = defaults ? defaults->c0 : 1.0f;
        const float primaryC1 = defaults ? defaults->c1 : 0.0f;
        const float secondaryC0 = defaults ? defaults->secondaryC0 : 1.0f;
        const float secondaryC1 = defaults ? defaults->secondaryC1 : 0.0f;
        const int32_t precision = defaults ? defaults->precision : 1;
        const char* factoryUnit = defaults ? defaults->unit : "";
        char module[24] = {};
        char key[24] = {};
        snprintf(module, sizeof(module), "io/input/a%02u", slot);
        StaticJsonDocument<768> patch;
        JsonObject fields = patch.createNestedObject(module);
        snprintf(key, sizeof(key), "a%02u_name", slot);
        fields[key] = factoryName;
        fields["binding_port"] = primaryPort;
        fields["secondary_binding_port"] = secondaryPort;
        snprintf(key, sizeof(key), "a%02u_c0", slot);
        fields[key] = primaryC0;
        snprintf(key, sizeof(key), "a%02u_c1", slot);
        fields[key] = primaryC1;
        fields["secondary_c0"] = secondaryC0;
        fields["secondary_c1"] = secondaryC1;
        snprintf(key, sizeof(key), "a%02u_prec", slot);
        fields[key] = precision;
        snprintf(key, sizeof(key), "a%02u_unit", slot);
        fields[key] = factoryUnit;
        char json[768] = {};
        if (serializeJson(patch, json, sizeof(json)) == 0U || patch.overflowed() ||
            !cfgStore_->applyJson(json)) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"ResetRejected\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigPatchActivity_("Reset entree analogique", json, actor);
        request->send(200, "application/json", "{\"ok\":true}");
    });

    // Factory reset a single digital input. Existing i00..i07 initial values
    // are intentionally preserved: this endpoint changes them only on request.
    server_.on("/api/flowcfg/digital/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/flowcfg/digital/reset",
                                 kHttpLatencyFlowCfgInfoMs, kHttpLatencyFlowCfgWarnMs);
        if (!cfgStore_) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        char slotText[8] = {};
        copyRequestParamValue_(request, "slot", true, slotText, sizeof(slotText), "");
        if (slotText[0] == '\0' || strlen(slotText) > 2U ||
            strspn(slotText, "0123456789") != strlen(slotText)) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidSlot\"}}");
            return;
        }
        const unsigned slot = (unsigned)strtoul(slotText, nullptr, 10);
        if (slot >= Limits::Io::MaxDigitalInputs) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidSlot\"}}");
            return;
        }

        // Mirrors WaveshareIoAssembly.cpp's existing defaults for i00..i07,
        // followed by MCP23017 i08..i14 and the unbound spare i15.
        constexpr const char* names[] = {
            "Factory Reset", "Water Meter", "Pool Level", "Chlorine Level",
            "pH Level", "Flow Meter", "GPIO10", "PIR",
            "MCP23017 GPA0", "MCP23017 GPA1", "MCP23017 GPA2",
            "MCP23017 GPA3", "MCP23017 GPA4", "MCP23017 GPA5",
            "MCP23017 GPA6", "Spare"
        };
        constexpr PhysicalPortId ports[] = {
            IO_PORT_INVALID,
            Profiles::Waveshare::IoLayout::PortGpio5Input,
            Profiles::Waveshare::IoLayout::PortGpio6Input,
            Profiles::Waveshare::IoLayout::PortGpio7Input,
            Profiles::Waveshare::IoLayout::PortGpio8Input,
            Profiles::Waveshare::IoLayout::PortGpio9Input,
            Profiles::Waveshare::IoLayout::PortGpio10Input,
            Profiles::Waveshare::IoLayout::PortGpio11Input,
            Profiles::Waveshare::IoLayout::PortMcpInGpa0,
            Profiles::Waveshare::IoLayout::PortMcpInGpa1,
            Profiles::Waveshare::IoLayout::PortMcpInGpa2,
            Profiles::Waveshare::IoLayout::PortMcpInGpa3,
            Profiles::Waveshare::IoLayout::PortMcpInGpa4,
            Profiles::Waveshare::IoLayout::PortMcpInGpa5,
            Profiles::Waveshare::IoLayout::PortMcpInGpa6,
            IO_PORT_INVALID
        };
        static_assert(sizeof(names) / sizeof(names[0]) == sizeof(ports) / sizeof(ports[0]),
                      "digital input defaults out of sync");
        if (slot >= sizeof(ports) / sizeof(ports[0])) {
            request->send(404, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NoFactoryDefaults\"}}");
            return;
        }
        const bool domainState = slot == PoolInputSlots::PoolLevel ||
                                 slot == PoolInputSlots::ChlorineLevel ||
                                 slot == PoolInputSlots::PhLevel ||
                                 slot == PoolInputSlots::Pir;
        const bool isFlow = slot == PoolInputSlots::FlowMeter;
        const bool isCounter = slot == PoolInputSlots::WaterMeter;
        const bool activeHigh = domainState || isFlow;
        const uint8_t pullMode =
            (slot == PoolInputSlots::FactoryReset || slot == PoolInputSlots::Spare ||
             slot == PoolInputSlots::Pir) ? IO_PULL_UP : IO_PULL_NONE;
        const uint8_t mode = isFlow ? IO_DIGITAL_INPUT_PULSES_PER_MINUTE :
                             (isCounter ? IO_DIGITAL_INPUT_COUNTER : IO_DIGITAL_INPUT_STATE);
        const int32_t debounce = isCounter ? 1000 : (isFlow ? 100 : 0);

        char module[24] = {};
        char key[28] = {};
        snprintf(module, sizeof(module), "io/input/i%02u", slot);
        StaticJsonDocument<1024> patch;
        JsonObject fields = patch.createNestedObject(module);
        snprintf(key, sizeof(key), "i%02u_name", slot);
        fields[key] = names[slot];
        fields["binding_port"] = ports[slot];
        fields["secondary_binding_port"] = IO_PORT_INVALID;
        snprintf(key, sizeof(key), "i%02u_active_high", slot);
        fields[key] = activeHigh;
        snprintf(key, sizeof(key), "i%02u_pull_mode", slot);
        fields[key] = pullMode;
        fields["mode"] = mode;
        fields["edge_mode"] = IO_EDGE_RISING;
        fields["counter_debounce_us"] = debounce;
        snprintf(key, sizeof(key), "i%02u_c0", slot);
        fields[key] = isFlow ? 23.0f : 1.0f;
        snprintf(key, sizeof(key), "i%02u_prec", slot);
        fields[key] = 0;
        fields["flow_unit"] = IO_FLOW_LITERS_PER_MINUTE;
        // Never reset the live counter/reset token from a configuration reset.
        char json[1024] = {};
        if (serializeJson(patch, json, sizeof(json)) == 0U || patch.overflowed() ||
            !cfgStore_->applyJson(json)) {
            request->send(409, "application/json", "{\"ok\":false,\"err\":{\"code\":\"ResetRejected\"}}");
            return;
        }
        Actor actor{};
        resolveRequestActor_(request, actor);
        emitConfigPatchActivity_("Reset entree digitale", json, actor);
        request->send(200, "application/json", "{\"ok\":true}");
    });

    // Refresh all Home Assistant discovery entities. During the one-shot
    // window this is immediate; after catalogue release the UI offers a
    // deliberate reboot to reconstruct every module's registration safely.
    server_.on("/api/ha/discovery/refresh", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/ha/discovery/refresh");
        const HAService* ha = services_ ? services_->get<HAService>(ServiceId::Ha) : nullptr;
        if (!ha || !ha->requestRefresh) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"ha.discovery.refresh\"}}");
            return;
        }
        if (!ha->requestRefresh(ha->ctx)) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"restart_required\":true,\"reason\":\"oneshot_catalogue_released\"}");
            return;
        }
        request->send(202, "application/json", "{\"ok\":true,\"queued\":true}");
    });

    // Single-shot counter snapshot for Config Store. No background refresh.
    server_.on("/api/io/counter/value", HTTP_GET, [this](AsyncWebServerRequest* request) {
        char idText[16]{};
        uint32_t id = 0;
        if (!copyRequestParamValue_(request, "id", false, idText, sizeof(idText)) ||
            !parseStrictUInt32Param_(idText, id) ||
            id < IO_ID_DI_BASE || id >= IO_ID_DI_BASE + 16U) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\"}}");
            return;
        }
        if (!dataStore_) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        ValueSnapshot snapshot{};
        ValueMetadata metadata{};
        const ValueId valueId = ValueIds::Digital + (uint16_t)(id - IO_ID_DI_BASE);
        if (!dataStore_->values.read(valueId, snapshot, &metadata) ||
            metadata.type != ValueType::UInt64 || snapshot.quality != ValueQuality::Valid) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"CounterUnavailable\"}}");
            return;
        }
        char reply[100]{};
        snprintf(reply, sizeof(reply), "{\"ok\":true,\"value\":\"%llu\"}",
                 (unsigned long long)snapshot.value.u64);
        AsyncWebServerResponse* response = request->beginResponse(200, "application/json", reply);
        if (!response) {
            sendTinyBusyJson_(request, "counter_value_response");
            return;
        }
        addNoCacheHeaders_(response);
        request->send(response);
    });

    // The same serialized I/O task and checkpoint path as the reset command.
    server_.on("/api/io/counter/set", HTTP_POST, [this](AsyncWebServerRequest* request) {
        char idText[16]{}, valueText[32]{};
        uint32_t id = 0;
        if (!copyRequestParamValue_(request, "id", true, idText, sizeof(idText)) ||
            !parseStrictUInt32Param_(idText, id) ||
            id < IO_ID_DI_BASE || id >= IO_ID_DI_BASE + 16U ||
            !copyRequestParamValue_(request, "value", true, valueText, sizeof(valueText))) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\"}}");
            return;
        }
        // Validate decimal digits at the HTTP boundary as well as in the I/O command.
        size_t digits = 0U;
        for (const char* p = valueText; *p; ++p, ++digits) {
            if (*p < '0' || *p > '9') break;
        }
        if (digits == 0U || digits > 20U || valueText[digits] != '\0') {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidValue\"}}");
            return;
        }
        if (!cmdSvc_ && services_) cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        char json[96]{}, reply[196]{};
        snprintf(json, sizeof(json), "{\"id\":%lu,\"value\":\"%s\"}",
                 (unsigned long)id, valueText);
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "io.counter.set", json, nullptr, actor,
                                          reply, sizeof(reply));
        request->send(ok ? 200 : 500, "application/json", reply);
    });

    server_.on("/api/io/counter/reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        char idText[16]{};
        uint32_t id = 0;
        if (!copyRequestParamValue_(request, "id", true, idText, sizeof(idText)) ||
            !parseStrictUInt32Param_(idText, id) || id > UINT16_MAX) {
            request->send(400, "application/json", "{\"ok\":false,\"err\":{\"code\":\"InvalidArg\"}}");
            return;
        }
        if (!cmdSvc_ && services_) cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json", "{\"ok\":false,\"err\":{\"code\":\"NotReady\"}}");
            return;
        }
        char json[32]{}, reply[196]{};
        snprintf(json, sizeof(json), "{\"id\":%lu}", (unsigned long)id);
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "io.counter.reset", json, nullptr, actor, reply, sizeof(reply));
        request->send(ok ? 200 : 500, "application/json", reply);
    });

    server_.on("/api/system/reboot", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/system/reboot");
        if (!cmdSvc_ && services_) {
            cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        }
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"system.reboot\"}}");
            return;
        }

        char reply[196] = {0};
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "system.reboot", "{}", nullptr, actor, reply, sizeof(reply));
        if (!ok) {
            request->send(500,
                          "application/json",
                          (reply[0] != '\0')
                              ? reply
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"system.reboot\"}}");
            return;
        }
        request->send(200, "application/json", (reply[0] != '\0') ? reply : "{\"ok\":true}");
    });

    server_.on("/api/system/factory-reset", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/system/factory-reset");
        if (!cmdSvc_ && services_) {
            cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        }
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"system.factory_reset\"}}");
            return;
        }

        char reply[220] = {0};
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "system.factory_reset", "{}", nullptr, actor, reply, sizeof(reply));
        if (!ok) {
            request->send(500,
                          "application/json",
                          (reply[0] != '\0')
                              ? reply
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"system.factory_reset\"}}");
            return;
        }
        request->send(200, "application/json", (reply[0] != '\0') ? reply : "{\"ok\":true}");
    });

    server_.on("/api/system/nextion/reboot", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/api/system/nextion/reboot");
        if (!cmdSvc_ && services_) {
            cmdSvc_ = services_->get<CommandService>(ServiceId::Command);
        }
        if (!cmdSvc_ || !cmdSvc_->execute) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fw.nextion.reboot\"}}");
            return;
        }

        char reply[220] = {0};
        Actor actor{};
        resolveRequestActor_(request, actor);
        const bool ok = cmdSvc_->execute(cmdSvc_->ctx, "fw.nextion.reboot", "{}", nullptr, actor, reply, sizeof(reply));
        if (!ok) {
            request->send(500,
                          "application/json",
                          (reply[0] != '\0')
                              ? reply
                              : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fw.nextion.reboot\"}}");
            return;
        }
        request->send(200, "application/json", (reply[0] != '\0') ? reply : "{\"ok\":true}");
    });

    server_.on("/fwupdate/waveshare", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/fwupdate/waveshare");
        handleUpdateRequest_(request, FirmwareUpdateTarget::Waveshare);
    });

    server_.on("/fwupdate/nextion", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/fwupdate/nextion");
        handleUpdateRequest_(request, FirmwareUpdateTarget::Nextion);
    });
    server_.on("/fwupdate/spiffs", HTTP_POST, [this](AsyncWebServerRequest* request) {
        HttpLatencyScope latency(request, "/fwupdate/spiffs");
        handleUpdateRequest_(request, FirmwareUpdateTarget::Spiffs);
    });

    const auto readLocalTransactionId = [](AsyncWebServerRequest* request, uint32_t& transactionId) -> bool {
        char value[16] = {0};
        return copyRequestParamValue_(request, "transaction_id", false, value, sizeof(value), "") &&
               parseStrictUInt32Param_(value, transactionId) && transactionId != 0U;
    };

    server_.on(
        "/api/upgrade/begin",
        HTTP_POST,
        [this](AsyncWebServerRequest* request) {
            if (request->_tempObject == reinterpret_cast<void*>(kRequestContextAllocationFailed)) {
                request->_tempObject = nullptr;
                request->send(503, "application/json",
                              "{\"ok\":false,\"err\":{\"code\":\"NoMemory\",\"where\":\"upgrade.begin\"}}");
                return;
            }
            auto* context = static_cast<LocalUpgradeBeginContext*>(request->_tempObject);
            if (!context || !context->ok) {
                char escaped[144] = {0};
                snprintf(escaped,
                         sizeof(escaped),
                         "%s",
                         context && context->error[0] ? context->error : "invalid manifest");
                if (context) {
                    delete context;
                    request->_tempObject = nullptr;
                }
                sanitizeJsonString_(escaped);
                char response[240] = {0};
                snprintf(response,
                         sizeof(response),
                         "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"upgrade.begin\",\"msg\":\"%s\"}}",
                         escaped);
                request->send(400, "application/json", response);
                return;
            }
            const uint32_t transactionId = context->transactionId;
            delete context;
            request->_tempObject = nullptr;
            LOGI("[OTA-ZIP-HTTP] manifest_accepted txn=%lu", (unsigned long)transactionId);
            char response[112] = {0};
            snprintf(response,
                     sizeof(response),
                     "{\"ok\":true,\"transaction_id\":%lu}",
                     (unsigned long)transactionId);
            request->send(200, "application/json", response);
        },
        nullptr,
        [this](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
            if (index == 0U) {
                request->_tempObject = new (std::nothrow) LocalUpgradeBeginContext{};
                if (!request->_tempObject) {
                    request->_tempObject = reinterpret_cast<void*>(kRequestContextAllocationFailed);
                    return;
                }
            }
            if (request->_tempObject == reinterpret_cast<void*>(kRequestContextAllocationFailed)) return;
            auto* context = static_cast<LocalUpgradeBeginContext*>(request->_tempObject);
            if (!context) return;
            if (total == 0U || total > kLocalUpgradeManifestMax || index + len > total) {
                snprintf(context->error, sizeof(context->error), "release manifest too large");
                return;
            }
            memcpy(context->manifest + index, data, len);
            if (index + len != total) return;
            context->manifest[total] = '\0';
            if (!fwUpdateSvc_ && services_) {
                fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
            }
            if (!fwUpdateSvc_ || !fwUpdateSvc_->beginLocalRelease) {
                snprintf(context->error, sizeof(context->error), "upgrade service unavailable");
                return;
            }
            context->ok = fwUpdateSvc_->beginLocalRelease(
                fwUpdateSvc_->ctx,
                context->manifest,
                total,
                &context->transactionId,
                context->error,
                sizeof(context->error));
            if (!context->ok) {
                LOGW("[OTA-ZIP-HTTP] manifest_rejected bytes=%lu reason=%s",
                     (unsigned long)total,
                     context->error[0] ? context->error : "unspecified");
            }
        });

    const auto registerLocalImageRoute = [this, readLocalTransactionId](const char* route,
                                                                        FirmwareUpdateTarget target) {
        server_.on(
            route,
            HTTP_POST,
            [this](AsyncWebServerRequest* request) {
                if (request->_tempObject == reinterpret_cast<void*>(kRequestContextAllocationFailed)) {
                    request->_tempObject = nullptr;
                    request->send(503, "application/json",
                                  "{\"ok\":false,\"err\":{\"code\":\"NoMemory\",\"where\":\"upgrade.image\"}}");
                    return;
                }
                auto* context = static_cast<LocalUpgradeImageContext*>(request->_tempObject);
                if (!context || !context->ok) {
                    LOGW("[OTA-ZIP-HTTP] image_failed target=%u txn=%lu received=%lu total=%lu chunks=%lu slow=%lu elapsed_ms=%lu max_write_ms=%lu reason=%s",
                         context ? (unsigned)context->target : 0U,
                         context ? (unsigned long)context->transactionId : 0UL,
                         context ? (unsigned long)context->received : 0UL,
                         context ? (unsigned long)context->total : 0UL,
                         context ? (unsigned long)context->chunks : 0UL,
                         context ? (unsigned long)context->slowChunks : 0UL,
                         context ? (unsigned long)(millis() - context->startedAtMs) : 0UL,
                         context ? (unsigned long)context->maxWriteMs : 0UL,
                         context && context->error[0] ? context->error : "upload context missing");
                    char escaped[144] = {0};
                    snprintf(escaped,
                             sizeof(escaped),
                             "%s",
                             context && context->error[0] ? context->error : "upload failed");
                    if (context) {
                        delete context;
                        request->_tempObject = nullptr;
                    }
                    sanitizeJsonString_(escaped);
                    char response[240] = {0};
                    snprintf(response,
                             sizeof(response),
                             "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"upgrade.image\",\"msg\":\"%s\"}}",
                             escaped);
                    request->send(409, "application/json", response);
                    return;
                }
                const uint32_t transactionId = context->transactionId;
                const FirmwareUpdateTarget requestTarget = context->target;
                const size_t received = context->received;
                const size_t total = context->total;
                const uint32_t chunks = context->chunks;
                const uint32_t slowChunks = context->slowChunks;
                const uint32_t maxWriteMs = context->maxWriteMs;
                const uint32_t startedAtMs = context->startedAtMs;
                delete context;
                request->_tempObject = nullptr;
                char err[144] = {0};
                const uint32_t verifyStartMs = millis();
                if (!fwUpdateSvc_->endLocalImage(
                        fwUpdateSvc_->ctx, transactionId, requestTarget, err, sizeof(err))) {
                    LOGW("[OTA-ZIP-HTTP] verification_failed target=%u txn=%lu received=%lu total=%lu chunks=%lu elapsed_ms=%lu verify_ms=%lu reason=%s",
                         (unsigned)requestTarget, (unsigned long)transactionId,
                         (unsigned long)received, (unsigned long)total,
                         (unsigned long)chunks,
                         (unsigned long)(millis() - startedAtMs),
                         (unsigned long)(millis() - verifyStartMs),
                         err[0] ? err : "verification failed");
                    sanitizeJsonString_(err);
                    char response[240] = {0};
                    snprintf(response,
                             sizeof(response),
                             "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"upgrade.image.end\",\"msg\":\"%s\"}}",
                             err[0] ? err : "verification failed");
                    request->send(409, "application/json", response);
                    return;
                }
                // ZIP is only staged + SHA-verified at this point. The HTTP
                // callback must not wait for Flash erase/write/validation:
                // the dedicated fwupdate loop completes it asynchronously.
                LOGI("[OTA-ZIP-HTTP] image_staged target=%u txn=%lu bytes=%lu/%lu chunks=%lu slow=%lu elapsed_ms=%lu verify_ms=%lu max_write_ms=%lu",
                     (unsigned)requestTarget, (unsigned long)transactionId,
                     (unsigned long)received, (unsigned long)total,
                     (unsigned long)chunks, (unsigned long)slowChunks,
                     (unsigned long)(millis() - startedAtMs),
                     (unsigned long)(millis() - verifyStartMs),
                     (unsigned long)maxWriteMs);
                request->send(202, "application/json", "{\"ok\":true,\"staged\":true}");
            },
            nullptr,
            [this, readLocalTransactionId, target](AsyncWebServerRequest* request,
                                                    uint8_t* data,
                                                    size_t len,
                                                    size_t index,
                                                    size_t total) {
                if (index == 0U) {
                    request->_tempObject = new (std::nothrow) LocalUpgradeImageContext{};
                    if (!request->_tempObject) {
                        request->_tempObject = reinterpret_cast<void*>(kRequestContextAllocationFailed);
                        return;
                    }
                    auto* opened = static_cast<LocalUpgradeImageContext*>(request->_tempObject);
                    opened->target = target;
                    opened->startedAtMs = millis();
                    opened->total = total;
                    LOGI("[OTA-ZIP-HTTP] image_open target=%u bytes=%lu internal=%lu largest=%lu",
                         (unsigned)target, (unsigned long)total,
                         (unsigned long)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                         (unsigned long)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
                }
                if (request->_tempObject == reinterpret_cast<void*>(kRequestContextAllocationFailed)) return;
                auto* context = static_cast<LocalUpgradeImageContext*>(request->_tempObject);
                if (!context) return;
                if (index == 0U) {
                    if (!readLocalTransactionId(request, context->transactionId)) {
                        snprintf(context->error, sizeof(context->error), "invalid transaction id");
                        return;
                    }
                    if (!fwUpdateSvc_ && services_) {
                        fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
                    }
                    if (!fwUpdateSvc_ || !fwUpdateSvc_->beginLocalImage ||
                        !fwUpdateSvc_->writeLocalImage || !fwUpdateSvc_->endLocalImage) {
                        snprintf(context->error, sizeof(context->error), "upgrade service unavailable");
                        return;
                    }
                    context->ok = fwUpdateSvc_->beginLocalImage(
                        fwUpdateSvc_->ctx,
                        context->transactionId,
                        target,
                        total,
                        context->error,
                        sizeof(context->error));
                    if (!context->ok) {
                        LOGW("[OTA-ZIP-HTTP] begin refused target=%u txn=%lu total=%lu reason=%s",
                             (unsigned)target, (unsigned long)context->transactionId,
                             (unsigned long)total,
                             context->error[0] ? context->error : "begin failed");
                    } else {
                        LOGI("[OTA-ZIP-HTTP] image_begin_ok target=%u txn=%lu total=%lu elapsed_ms=%lu",
                             (unsigned)target, (unsigned long)context->transactionId,
                             (unsigned long)total,
                             (unsigned long)(millis() - context->startedAtMs));
                    }
                }
                if (!context->ok) return;
                const uint32_t writeStartMs = millis();
                context->ok = fwUpdateSvc_->writeLocalImage(
                    fwUpdateSvc_->ctx,
                    context->transactionId,
                    target,
                    data,
                    len,
                    index,
                    context->error,
                    sizeof(context->error));
                const uint32_t writeMs = millis() - writeStartMs;
                if (writeMs > context->maxWriteMs) context->maxWriteMs = writeMs;
                if (context->ok) {
                    context->received = index + len;
                    ++context->chunks;
                    if (index == 0U || context->received == total ||
                        index / (256U * 1024U) != context->received / (256U * 1024U)) {
                        LOGI("[OTA-ZIP-HTTP] image_progress target=%u txn=%lu bytes=%lu/%lu chunks=%lu write_ms=%lu max_write_ms=%lu",
                             (unsigned)target, (unsigned long)context->transactionId,
                             (unsigned long)context->received, (unsigned long)total,
                             (unsigned long)context->chunks, (unsigned long)writeMs,
                             (unsigned long)context->maxWriteMs);
                    }
                }
                if (writeMs >= 300U) {
                    ++context->slowChunks;
                    const uint32_t nowMs = millis();
                    if (context->lastSlowWarningMs == 0U ||
                        uint32_t(nowMs - context->lastSlowWarningMs) >= 5000U) {
                        context->lastSlowWarningMs = nowMs;
                        LOGW("[OTA-ZIP-HTTP] slow_callback target=%u txn=%lu offset=%lu len=%lu wait_ms=%lu count=%lu",
                             (unsigned)target, (unsigned long)context->transactionId,
                             (unsigned long)index, (unsigned long)len,
                             (unsigned long)writeMs,
                             (unsigned long)context->slowChunks);
                    }
                }
                if (!context->ok) {
                    LOGW("[OTA-ZIP-HTTP] chunk refused target=%u txn=%lu offset=%lu len=%lu total=%lu reason=%s",
                         (unsigned)target, (unsigned long)context->transactionId,
                         (unsigned long)index, (unsigned long)len, (unsigned long)total,
                         context->error[0] ? context->error : "write failed");
                }
            });
    };
    registerLocalImageRoute("/api/upgrade/filesystem", FirmwareUpdateTarget::Spiffs);
    registerLocalImageRoute("/api/upgrade/firmware", FirmwareUpdateTarget::Waveshare);

    // Lightweight state: do NOT call statusJson(), which also probes the
    // filesystem and could compete with an ongoing inactive-slot Flash write.
    server_.on("/api/upgrade/image/status", HTTP_GET,
        [this, readLocalTransactionId](AsyncWebServerRequest* request) {
            uint32_t transactionId = 0U;
            char targetValue[16]{};
            if (!readLocalTransactionId(request, transactionId) ||
                !copyRequestParamValue_(request, "target", false,
                                        targetValue, sizeof(targetValue), "")) {
                request->send(400, "application/json",
                              "{\"ok\":false,\"error\":\"invalid image status parameters\"}");
                return;
            }
            FirmwareUpdateTarget target = FirmwareUpdateTarget::Waveshare;
            if (strcmp(targetValue, "spiffs") == 0) {
                target = FirmwareUpdateTarget::Spiffs;
            } else if (strcmp(targetValue, "firmware") != 0) {
                request->send(400, "application/json",
                              "{\"ok\":false,\"error\":\"unknown image target\"}");
                return;
            }
            if (!fwUpdateSvc_ && services_) {
                fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
            }
            if (!fwUpdateSvc_ || !fwUpdateSvc_->localImageProgress) {
                request->send(503, "application/json",
                              "{\"ok\":false,\"error\":\"updater not ready\"}");
                return;
            }
            FirmwareLocalImageProgress progress{};
            if (!fwUpdateSvc_->localImageProgress(fwUpdateSvc_->ctx,
                                                   transactionId, target, &progress)) {
                request->send(409, "application/json",
                              "{\"ok\":false,\"error\":\"stale image transaction\"}");
                return;
            }
            const char* phase = "idle";
            switch (progress.phase) {
                case FirmwareLocalImagePhase::Receiving: phase = "receiving"; break;
                case FirmwareLocalImagePhase::Queued: phase = "queued"; break;
                case FirmwareLocalImagePhase::Flashing: phase = "flashing"; break;
                case FirmwareLocalImagePhase::Verifying: phase = "verifying"; break;
                case FirmwareLocalImagePhase::Verified: phase = "verified"; break;
                case FirmwareLocalImagePhase::Error: phase = "error"; break;
                default: break;
            }
            char reason[sizeof(progress.reason)]{};
            snprintf(reason, sizeof(reason), "%s", progress.reason);
            sanitizeJsonString_(reason);
            char reply[340]{};
            snprintf(reply, sizeof(reply),
                     "{\"ok\":true,\"transaction_id\":%lu,\"target\":\"%s\",\"phase\":\"%s\",\"progress\":%u,\"bytes\":%lu,\"total\":%lu,\"reason\":\"%s\"}",
                     (unsigned long)transactionId, targetValue, phase,
                     (unsigned)progress.percent,
                     (unsigned long)progress.receivedBytes,
                     (unsigned long)progress.totalBytes, reason);
            request->send(200, "application/json", reply);
        });

    server_.on("/api/upgrade/commit", HTTP_POST, [this, readLocalTransactionId](AsyncWebServerRequest* request) {
        const uint32_t startMs = millis();
        uint32_t transactionId = 0U;
        char err[144] = {0};
        if (!readLocalTransactionId(request, transactionId) || !fwUpdateSvc_ ||
            !fwUpdateSvc_->commitLocalRelease ||
            !fwUpdateSvc_->commitLocalRelease(fwUpdateSvc_->ctx, transactionId, err, sizeof(err))) {
            LOGW("[OTA-ZIP-HTTP] commit_failed txn=%lu elapsed_ms=%lu reason=%s",
                 (unsigned long)transactionId, (unsigned long)(millis() - startMs),
                 err[0] ? err : "commit refused");
            sanitizeJsonString_(err);
            char response[240] = {0};
            snprintf(response,
                     sizeof(response),
                     "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"upgrade.commit\",\"msg\":\"%s\"}}",
                     err[0] ? err : "commit failed");
            request->send(409, "application/json", response);
            return;
        }
        LOGI("[OTA-ZIP-HTTP] commit_ok txn=%lu elapsed_ms=%lu",
             (unsigned long)transactionId, (unsigned long)(millis() - startMs));
        request->send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
    });

    server_.on("/api/upgrade/abort", HTTP_POST, [this, readLocalTransactionId](AsyncWebServerRequest* request) {
        const uint32_t startMs = millis();
        uint32_t transactionId = 0U;
        char err[144] = {0};
        if (!readLocalTransactionId(request, transactionId) || !fwUpdateSvc_ ||
            !fwUpdateSvc_->abortLocalRelease ||
            !fwUpdateSvc_->abortLocalRelease(fwUpdateSvc_->ctx, transactionId, err, sizeof(err))) {
            LOGW("[OTA-ZIP-HTTP] abort_failed txn=%lu elapsed_ms=%lu reason=%s",
                 (unsigned long)transactionId, (unsigned long)(millis() - startMs),
                 err[0] ? err : "abort unavailable");
            request->send(409, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"upgrade.abort\"}}");
            return;
        }
        LOGI("[OTA-ZIP-HTTP] abort_ok txn=%lu elapsed_ms=%lu",
             (unsigned long)transactionId, (unsigned long)(millis() - startMs));
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.onNotFound([this, webInterfaceLandingUrl](AsyncWebServerRequest* request) {
        noteHttpActivity_();
        request->redirect(webInterfaceLandingUrl());
    });

    // Modbus TCP settings are only exposed in the full authenticated UI.
    if (!provisioningOnly_) {
        WebModbusRoutes::registerRoutes(server_, modbusTcp_);
    }

    // --- Authentication routes and middleware --------------------------------


    server_.on("/login", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/html",
                      reinterpret_cast<const uint8_t*>(kLoginPageHtml),
                      sizeof(kLoginPageHtml) - 1U);
    });

    server_.on("/login.html", HTTP_GET, [](AsyncWebServerRequest* request) {
        request->send(200, "text/html",
                      reinterpret_cast<const uint8_t*>(kLoginPageHtml),
                      sizeof(kLoginPageHtml) - 1U);
    });

    server_.on("/api/auth/login", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char username[40] = {0};
        char password[96] = {0};
        copyRequestParamValue_(request, "username", true, username, sizeof(username), "");
        copyRequestParamValue_(request, "password", true, password, sizeof(password), "");
        if (!userSvc_ || !userSvc_->authenticate) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"auth.login\"}}");
            return;
        }
        char token[kSessionTokenMax] = {0};
        char err[32] = {0};
        if (!userSvc_->authenticate(userSvc_->ctx, username, password, token, sizeof(token), err, sizeof(err))) {
            char out[192] = {0};
            snprintf(out, sizeof(out),
                     "{\"ok\":false,\"err\":{\"code\":\"Unauthorized\",\"where\":\"auth.login\",\"msg\":\"%s\"}}",
                     err[0] ? err : "invalid_credentials");
            request->send(401, "application/json", out);
            return;
        }
        auto* resp = request->beginResponseStream("application/json");
        char cookie[320] = {0};
        snprintf(cookie, sizeof(cookie),
                 "%s=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=%lu",
                 kSessionCookieName, token, (unsigned long)kSessionCookieMaxAgeSeconds);
        resp->addHeader("Set-Cookie", cookie);
        resp->print("{\"ok\":true}");
        request->send(resp);
    });

    server_.on("/api/auth/logout", HTTP_POST, [](AsyncWebServerRequest* request) {
        auto* resp = request->beginResponseStream("application/json");
        char cookie[96] = {0};
        snprintf(cookie, sizeof(cookie), "%s=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0", kSessionCookieName);
        resp->addHeader("Set-Cookie", cookie);
        resp->print("{\"ok\":true}");
        request->send(resp);
    });

    server_.on("/api/auth/session", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        UserRole role = UserRole::None;
        char username[40] = {0};
        const bool authorized =
            userSvc_ && userSvc_->sessionInfo &&
            userSvc_->sessionInfo(userSvc_->ctx, token, &role, username, sizeof(username));
        if (!authorized) role = UserRole::None;
        char out[160] = {0};
        snprintf(out, sizeof(out),
                 "{\"ok\":true,\"authenticated\":%s,\"role\":\"%s\",\"username\":\"%s\"}",
                 authorized ? "true" : "false", userRoleName(role), username);
        request->send(200, "application/json", out);
    });

    // Refreshes the browser cookie lifetime (sliding window) without re-issuing
    // the token: the token keeps its absolute 24h expiry, so the session can
    // never outlive UserModule::kTokenTtlSeconds even with continuous activity.
    server_.on("/api/auth/refresh", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        UserRole role = UserRole::None;
        const bool authorized =
            userSvc_ && userSvc_->authorize &&
            userSvc_->authorize(userSvc_->ctx, token, &role);
        auto* resp = request->beginResponseStream("application/json");
        char cookie[320] = {0};
        if (!authorized) {
            snprintf(cookie, sizeof(cookie),
                     "%s=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0",
                     kSessionCookieName);
            resp->addHeader("Set-Cookie", cookie);
            resp->setCode(401);
            resp->print("{\"ok\":false,\"err\":{\"code\":\"Unauthorized\",\"where\":\"auth.refresh\"}}");
            request->send(resp);
            return;
        }
        snprintf(cookie, sizeof(cookie),
                 "%s=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=%lu",
                 kSessionCookieName, token, (unsigned long)kSessionCookieMaxAgeSeconds);
        resp->addHeader("Set-Cookie", cookie);
        resp->print("{\"ok\":true}");
        request->send(resp);
    });

    server_.on("/api/auth/initial", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        NetworkAccessMode mode = NetworkAccessMode::None;
        if (netAccessSvc_ && netAccessSvc_->mode) {
            mode = netAccessSvc_->mode(netAccessSvc_->ctx);
        }
        if (mode != NetworkAccessMode::AccessPoint) {
            request->send(404, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"auth.initial\"}}");
            return;
        }
        char username[40] = {0};
        char password[40] = {0};
        if (!userSvc_ || !userSvc_->getInitialCredentials ||
            !userSvc_->getInitialCredentials(userSvc_->ctx, username, sizeof(username), password, sizeof(password))) {
            request->send(404, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotFound\",\"where\":\"auth.initial\"}}");
            return;
        }
        char out[128] = {0};
        snprintf(out, sizeof(out), "{\"ok\":true,\"username\":\"%s\",\"password\":\"%s\"}",
                 username, password);
        request->send(200, "application/json", out);
    });

    server_.on("/api/auth/users", HTTP_GET, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        if (!userSvc_ || !userSvc_->listUsers) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"auth.users\"}}");
            return;
        }
        char out[1400] = {0};
        bool truncated = false;
        if (userSvc_->listUsers(userSvc_->ctx, token, out, sizeof(out), &truncated)) {
            request->send(200, "application/json", out);
        } else {
            request->send(403, "application/json", out);
        }
    });

    server_.on("/api/auth/users", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        char username[40] = {0};
        char password[96] = {0};
        char roleName[16] = {0};
        copyRequestParamValue_(request, "username", true, username, sizeof(username), "");
        copyRequestParamValue_(request, "password", true, password, sizeof(password), "");
        copyRequestParamValue_(request, "role", true, roleName, sizeof(roleName), "operator");

        UserRole role = UserRole::None;
        if (!userRoleFromName(roleName, &role)) {
            request->send(400, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"BadRequest\",\"where\":\"auth.users.role\"}}");
            return;
        }
        if (!userSvc_ || !userSvc_->saveUser) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"auth.users\"}}");
            return;
        }
        char err[32] = {0};
        if (!userSvc_->saveUser(userSvc_->ctx, token, username, password, role, err, sizeof(err))) {
            char out[192] = {0};
            snprintf(out, sizeof(out),
                     "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"auth.users\",\"msg\":\"%s\"}}",
                     err[0] ? err : "failed");
            request->send(403, "application/json", out);
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/auth/users/delete", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        char username[40] = {0};
        copyRequestParamValue_(request, "username", true, username, sizeof(username), "");
        if (!userSvc_ || !userSvc_->deleteUser) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"auth.users.delete\"}}");
            return;
        }
        char err[32] = {0};
        if (!userSvc_->deleteUser(userSvc_->ctx, token, username, err, sizeof(err))) {
            char out[192] = {0};
            snprintf(out, sizeof(out),
                     "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"auth.users.delete\",\"msg\":\"%s\"}}",
                     err[0] ? err : "failed");
            request->send(403, "application/json", out);
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server_.on("/api/auth/password", HTTP_POST, [this](AsyncWebServerRequest* request) {
        if (!userSvc_ && services_) {
            userSvc_ = services_->get<UserService>(ServiceId::User);
        }
        char token[kSessionTokenMax] = {0};
        extractSessionCookie_(request, token, sizeof(token));
        char password[96] = {0};
        copyRequestParamValue_(request, "password", true, password, sizeof(password), "");
        if (!userSvc_ || !userSvc_->changeOwnPassword) {
            request->send(503, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"auth.password\"}}");
            return;
        }
        char err[32] = {0};
        if (!userSvc_->changeOwnPassword(userSvc_->ctx, token, password, err, sizeof(err))) {
            char out[192] = {0};
            snprintf(out, sizeof(out),
                     "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"auth.password\",\"msg\":\"%s\"}}",
                     err[0] ? err : "failed");
            request->send(400, "application/json", out);
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
    });

    if (!server_.routesReady()) {
        LOGE("Web route PSRAM allocation failed; server remains stopped");
        server_.resetRoutes();
        return;
    }
    LOGI("Web routes ready count=%u bytes=%u memory=psram",
         (unsigned)server_.routeCount(), (unsigned)server_.routeStorageBytes());
    WebMemoryDiagnostics::install(server_);
    server_.addMiddleware([this](AsyncWebServerRequest* request, ArMiddlewareNext next) {
        this->authGate_(request, next);
    });

    if (!provisioningOnly_) {
        configureRuntimeEvents_();
        wsLog_.onEvent([this](AsyncWebSocket* server,
                              AsyncWebSocketClient* client,
                              AwsEventType type,
                              void* arg,
                              uint8_t* data,
                              size_t len) {
            this->onWsLogEvent_(server, client, type, arg, data, len);
        });

        server_.addHandler(&wsLog_);
        wsLog_.addMiddleware([this](AsyncWebServerRequest* request, ArMiddlewareNext next) {
            this->authGate_(request, next);
        });
        if (!bridgeUartEnabled_) {
            LOGI("WebInterface flow serial stream unavailable (bridge UART unavailable)");
        }
    } else {
        LOGI("WebInterface WS handlers disabled in provisioning-only mode");
    }
    WebMemoryDiagnostics::sample("routes_ready");
    // Resolve the SPIFFS asset fingerprint on the Web task, not in AsyncTCP.
    // /api/web/meta may be requested immediately after server startup.
    if (spiffsReady_) {
#if FLOW_PERFORMANCE_DIAGNOSTICS
        const uint32_t fingerprintStartedMs = millis();
#endif
        const char* assetVersion = webAssetVersion_();
        LOGI("Web asset fingerprint ready version=%s", assetVersion);
#if FLOW_PERFORMANCE_DIAGNOSTICS
        LOGD("Web asset fingerprint elapsed_ms=%lu",
             (unsigned long)(millis() - fingerprintStartedMs));
#endif
    }
    server_.begin();
    WebMemoryDiagnostics::sample("listening");
    started_ = true;
    noteServerStarted_();
    LOGI("WebInterface server started, listening on 0.0.0.0:%d", kServerPort);

    if (hmiSvc_ && hmiSvc_->setStatusLedState && hmiSvc_->setStatusLedAutoWifiMode) {
        bool prevAutoMode = true;
        if (hmiSvc_->isStatusLedAutoWifiMode) {
            prevAutoMode = hmiSvc_->isStatusLedAutoWifiMode(hmiSvc_->ctx);
        }
        webStartLedPrevAutoMode_ = prevAutoMode;
        webStartLedPrevAutoModeValid_ = true;

        HmiStatusLedState webStartState{};
        webStartState.enabled = true;
        webStartState.blinkEnabled = true;
        webStartState.red = 0;
        webStartState.green = 255;
        webStartState.blue = 0;
        webStartState.brightness = 128;
        webStartState.blinkOnMs = 60;
        webStartState.blinkOffMs = 60;

        const bool autoModeDisabled = hmiSvc_->setStatusLedAutoWifiMode(hmiSvc_->ctx, false);
        const bool stateApplied = hmiSvc_->setStatusLedState(hmiSvc_->ctx, &webStartState);
        if (autoModeDisabled && stateApplied) {
            webStartLedPulseActive_ = true;
            webStartLedPulseUntilMs_ = millis() + 2000U;
            LOGI("Web start LED pulse active color=green duration_ms=2000");
        } else {
            if (autoModeDisabled && webStartLedPrevAutoModeValid_) {
                hmiSvc_->setStatusLedAutoWifiMode(hmiSvc_->ctx, webStartLedPrevAutoMode_);
            }
            webStartLedPulseActive_ = false;
            LOGW("Web start LED pulse failed auto_disabled=%d state_applied=%d",
                 autoModeDisabled ? 1 : 0,
                 stateApplied ? 1 : 0);
        }
    }

    char ip[16] = {0};
    NetworkAccessMode mode = NetworkAccessMode::None;
    if (getNetworkIp_(ip, sizeof(ip), &mode) && ip[0] != '\0') {
        if (mode == NetworkAccessMode::AccessPoint) {
            LOGI("WebInterface URL (AP): http://%s/webinterface", ip);
        } else {
            LOGI("WebInterface URL: http://%s/webinterface", ip);
        }
    } else {
        LOGI("WebInterface URL: waiting for network IP");
    }
}

void WebInterfaceModule::authGate_(AsyncWebServerRequest* request, ArMiddlewareNext next)
{
    if (!request) return;
    if (!userSvc_ && services_) {
        userSvc_ = services_->get<UserService>(ServiceId::User);
    }

    const char* url = request->url().c_str();

    // During AccessPoint (provisioning) mode the device is behind a WPA2-local
    // AP and acts as a trusted setup console: skip the auth gate entirely so
    // first-boot provisioning is never blocked.
    if (netAccessSvc_ && netAccessSvc_->mode &&
        netAccessSvc_->mode(netAccessSvc_->ctx) == NetworkAccessMode::AccessPoint) {
        next();
        return;
    }

    if (isPublicAuthPath_(request, url)) {
        next();
        return;
    }

    char token[kSessionTokenMax] = {0};
    extractSessionCookie_(request, token, sizeof(token));

    UserRole role = UserRole::None;
    const bool authorized =
        userSvc_ && userSvc_->authorize &&
        userSvc_->authorize(userSvc_->ctx, token, &role);

    if (!authorized) {
        const bool wantsPage = request->method() == HTTP_GET &&
                               !pathStartsWith_(url, "/api/") &&
                               !pathStartsWith_(url, "/webserial") &&
                               !pathStartsWith_(url, "/fwupdate");
        if (wantsPage) {
            request->redirect("/login");
        } else {
            request->send(401, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"Unauthorized\",\"where\":\"auth\"}}");
        }
        return;
    }

    if (requiresAdmin_(request, url) &&
        !roleHasPermission(role, UserPermission::UpdateSystem)) {
        request->send(403, "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"Forbidden\",\"where\":\"auth\"}}");
        return;
    }

    next();
}

void WebInterfaceModule::handleUpdateRequest_(AsyncWebServerRequest* request, FirmwareUpdateTarget target)
{
    if (!request) return;
    if (!hmiSvc_ && services_) {
        hmiSvc_ = services_->get<HmiService>(ServiceId::Hmi);
    }
    if (target == FirmwareUpdateTarget::Nextion && hmiSvc_ && hmiSvc_->getRemoteDisplayStatus) {
        bool remoteEnabled = false;
        bool remoteConnected = false;
        uint8_t remoteProtocol = 0U;
        if (hmiSvc_->getRemoteDisplayStatus(hmiSvc_->ctx, &remoteEnabled, &remoteConnected, &remoteProtocol) &&
            remoteEnabled) {
            request->send(409, "application/json",
                          "{\"ok\":false,\"err\":{\"code\":\"RemoteNextionDirectOnly\",\"where\":\"fwupdate.nextion\"}}");
            return;
        }
    }
    if (!fwUpdateSvc_ && services_) {
        fwUpdateSvc_ = services_->get<FirmwareUpdateService>(ServiceId::FirmwareUpdate);
    }
    if (!fwUpdateSvc_ || !fwUpdateSvc_->start) {
        request->send(503, "application/json",
                      "{\"ok\":false,\"err\":{\"code\":\"NotReady\",\"where\":\"fwupdate.start\"}}");
        return;
    }

    char urlBuf[224] = {0};
    copyRequestParamValue_(request, "url", true, urlBuf, sizeof(urlBuf), "");
    const char* url = (urlBuf[0] != '\0') ? urlBuf : nullptr;

    char err[144] = {0};
    uint32_t operationId = 0U;
    if (!fwUpdateSvc_->start(fwUpdateSvc_->ctx,
                             target,
                             url,
                             &operationId,
                             err,
                             sizeof(err))) {
        sanitizeJsonString_(err);
        char out[336] = {0};
        const int n = snprintf(out,
                               sizeof(out),
                               "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.start\",\"msg\":\"%s\"}}",
                               err[0] ? err : "failed");
        request->send(409,
                      "application/json",
                      (n > 0 && (size_t)n < sizeof(out))
                          ? out
                          : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.start\"}}");
        return;
    }

    char out[96] = {0};
    const int n = snprintf(out,
                           sizeof(out),
                           "{\"ok\":true,\"accepted\":true,\"operation_id\":%lu}",
                           (unsigned long)operationId);
    request->send(202,
                  "application/json",
                  (n > 0 && (size_t)n < sizeof(out))
                      ? out
                      : "{\"ok\":false,\"err\":{\"code\":\"Failed\",\"where\":\"fwupdate.start.response\"}}");
}

bool WebInterfaceModule::isWebReachable_() const
{
    if (netAccessSvc_ && netAccessSvc_->isWebReachable) {
        return netAccessSvc_->isWebReachable(netAccessSvc_->ctx);
    }
    if (wifiSvc_ && wifiSvc_->isConnected) {
        return wifiSvc_->isConnected(wifiSvc_->ctx);
    }
    return netReady_;
}

bool WebInterfaceModule::getNetworkIp_(char* out, size_t len, NetworkAccessMode* modeOut) const
{
    if (out && len > 0) out[0] = '\0';
    if (modeOut) *modeOut = NetworkAccessMode::None;
    if (!out || len == 0) return false;

    if (netAccessSvc_ && netAccessSvc_->getIP) {
        if (netAccessSvc_->getIP(netAccessSvc_->ctx, out, len)) {
            if (modeOut && netAccessSvc_->mode) {
                *modeOut = netAccessSvc_->mode(netAccessSvc_->ctx);
            }
            return out[0] != '\0';
        }
    }

    if (wifiSvc_ && wifiSvc_->getIP) {
        if (wifiSvc_->getIP(wifiSvc_->ctx, out, len)) {
            if (modeOut) *modeOut = NetworkAccessMode::Station;
            return out[0] != '\0';
        }
    }

    return false;
}

const char* WebInterfaceModule::networkTransport_(NetworkAccessMode mode) const
{
    if (mode != NetworkAccessMode::Station) return "none";

    const IPAddress ethIp = ETH.localIP();
    if (ethIp[0] != 0 || ethIp[1] != 0 || ethIp[2] != 0 || ethIp[3] != 0) {
        return "ethernet";
    }

    if (WiFi.isConnected()) return "wifi";
    return "none";
}
