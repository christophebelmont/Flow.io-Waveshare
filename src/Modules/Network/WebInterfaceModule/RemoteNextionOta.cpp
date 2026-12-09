#include "RemoteNextionOta.h"
#include "../../../../shared/hmi/NextionTftRecovery.h"

#include <Arduino.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <new>
#include <stdio.h>
#include <string.h>

namespace {
constexpr size_t kMaxTft = 8U * 1024U * 1024U;
constexpr uint32_t kTotalMs = 900000U;
constexpr uint32_t kIdleMs = 90000U;
constexpr uint32_t kPeerWaitMs = 15000U;
struct Job {
    char url[256]{};
    char name[96]{};
    char peerIp[16]{};
    char model[40]{};
    char sha[65]{};
    bool recovery = false;
    size_t size = 0U;
    const HmiService* hmi = nullptr;
};
struct Status {
    const char* phase = "idle";
    uint32_t sent = 0U;
    uint32_t total = 0U;
    char error[80]{};
};
portMUX_TYPE gLock = portMUX_INITIALIZER_UNLOCKED;
Status gStatus{};
bool gBusy = false;

void publish(const char* phase, size_t sent, size_t total, const char* error = "") {
    portENTER_CRITICAL(&gLock);
    gStatus.phase = phase;
    gStatus.sent = (uint32_t)sent;
    gStatus.total = (uint32_t)total;
    snprintf(gStatus.error, sizeof(gStatus.error), "%s", error);
    portEXIT_CRITICAL(&gLock);
}

bool isSameAuthenticatedPeer(const Job& job) {
    if (!job.hmi || !job.hmi->getRemoteDisplayStatus ||
        !job.hmi->getRemoteDisplayIp) return false;
    bool enabled = false, connected = false;
    if (!job.hmi->getRemoteDisplayStatus(job.hmi->ctx, &enabled, &connected, nullptr) ||
        !enabled || !connected) return false;
    char ip[16]{};
    return job.hmi->getRemoteDisplayIp(job.hmi->ctx, ip, sizeof(ip)) &&
           strcmp(ip, job.peerIp) == 0;
}

bool modelMatches(const Job& job) {
    if (!job.hmi || !job.hmi->getActiveDisplayIdentity) return false;
    HmiDisplayIdentity identity{};
    const bool known = job.hmi->getActiveDisplayIdentity(job.hmi->ctx, &identity) &&
                       identity.compatibility[0];
    // An identity discovered while the worker was queued overrides a manual
    // selection if, and ONLY if, its physically verified model agrees.
    return NextionTftRecovery::allowed(known ? &identity : nullptr,
                                      job.model, job.recovery);
}

bool validTftName(const char* name, const char* model) {
    if (!name || !model || !model[0] || strlen(name) >= 96U) return false;
    char prefix[76]{};
    const int written = snprintf(prefix, sizeof(prefix), "FlowIO_Nextion_%s-", model);
    if (written <= 0 || (size_t)written >= sizeof(prefix)) return false;
    const size_t pfx = (size_t)written, n = strlen(name);
    if (strncmp(name, prefix, pfx) || n <= pfx + 4U ||
        strcmp(name + n - 4U, ".tft")) return false;
    unsigned dots = 0U;
    bool digit = false;
    for (size_t i = pfx; i < n - 4U; ++i) {
        const char c = name[i];
        if (c >= '0' && c <= '9') digit = true;
        else if (c == '.' && digit && dots < 2U) {
            ++dots;
            digit = false;
        } else return false;
    }
    return dots == 2U && digit;
}

bool validSha(const char* sha) {
    if (!sha || strlen(sha) != 64U) return false;
    for (size_t i = 0U; i < 64U; ++i) {
        const char c = sha[i];
        if ((c < '0' || c > '9') && (c < 'a' || c > 'f')) return false;
    }
    return true;
}

static bool validOtaArtifactPath(const char* path, const char* filename) {
    if (!path || !filename || *path != '/') return false;
    const char* last = strrchr(path, '/');
    if (!last || strcmp(last + 1, filename) != 0) return false;
    for (const char* start = path + 1; start <= last;) {
        const char* end = strchr(start, '/');
        if (!end) return false;
        const size_t n = (size_t)(end - start);
        if (!n || (n == 1U && start[0] == '.') ||
            (n == 2U && start[0] == '.' && start[1] == '.')) return false;
        for (const char* p = start; p < end; ++p) {
            const char c = *p;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
        }
        start = end + 1;
    }
    return true;
}

bool validReleaseUrl(const char* url, const char* filename) {
    if (!url || !filename || strncmp(url, "http://", 7U) ||
        strlen(url) >= 256U || strpbrk(url, "@?#%\\") != nullptr) return false;
    const char* host = url + 7U;
    const char* slash = strchr(host, '/');
    if (!slash || (size_t)(slash - host) >= 64U) return false;
    char authority[64]{};
    memcpy(authority, host, (size_t)(slash - host));
    char* portText = strchr(authority, ':');
    if (portText) {
        *portText++ = '\0';
        if (!*portText) return false;
        unsigned long port = 0U;
        for (const char* q = portText; *q; ++q) {
            if (*q < '0' || *q > '9') return false;
            port = port * 10U + (unsigned)(*q - '0');
            if (port > 65535U) return false;
        }
        if (!port) return false;
    }
    IPAddress ip;
    if (!ip.fromString(authority) ||
        !(ip[0] == 10U ||
          (ip[0] == 172U && ip[1] >= 16U && ip[1] <= 31U) ||
          (ip[0] == 192U && ip[1] == 168U))) return false;
    return validOtaArtifactPath(slash, filename);
}

bool waitForOriginalPeer(const Job& job) {
    const uint32_t started = millis();
    while ((uint32_t)(millis() - started) < kPeerWaitMs) {
        if (isSameAuthenticatedPeer(job)) return true;
        vTaskDelay(pdMS_TO_TICKS(250));
    }
    return false;
}

void transfer(const Job& job) {
    // All peer and model checks happen BEFORE the first HTTP request, when
    // the TFT cannot yet have entered the irreversible UART write state.
    if (!waitForOriginalPeer(job)) {
        publish("error", 0U, job.size, "udp_peer_reconnect_timeout");
        return;
    }
    if (!modelMatches(job)) {
        publish("error", 0U, job.size, "remote_nextion_model_changed");
        return;
    }
    // Recovery adds one bounded model string; keep ample JSON capacity
    // without changing the existing small HTTP control-message contract.
    StaticJsonDocument<768> request;
    request["url"] = job.url;
    request["filename"] = job.name;
    request["size"] = (uint32_t)job.size;
    request["sha256"] = job.sha;
    if (job.recovery) request["recovery_model"] = job.model;
    String body;
    serializeJson(request, body);
    IPAddress remoteIp;
    if (!remoteIp.fromString(job.peerIp)) {
        publish("error", 0U, job.size, "remote_ip_invalid");
        return;
    }
    WiFiClient transport;
    HTTPClient http;
    http.setReuse(false);
    http.setConnectTimeout(7000);
    http.setTimeout(60000); // HTTPClient takes uint16_t milliseconds
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const String endpoint = String("http://") + remoteIp.toString() +
        "/api/system/nextion-firmware/pull";
    if (!http.begin(transport, endpoint)) {
        publish("error", 0U, job.size, "remote_http_connection_failed");
        return;
    }
    http.addHeader("Content-Type", "application/json");
    publish("connecting", 0U, job.size);
    const int httpCode = http.POST(body);
    if (httpCode != HTTP_CODE_OK) {
        char reason[80]{};
        snprintf(reason, sizeof(reason), "remote_http_%d", httpCode);
        // The RemoteDisplay returns a short JSON error such as
        // {"ok":false,"error":"nextion_model_not_detected"}. Read only
        // a bounded amount of its response; otherwise the Web UI reports
        // the unhelpful generic remote_http_503 for every UART denial.
        if (httpCode > 0) {
            WiFiClient* response = http.getStreamPtr();
            char responseBody[160]{};
            size_t received = 0U;
            const uint32_t started = millis();
            while (response && received + 1U < sizeof(responseBody) &&
                   (uint32_t)(millis() - started) < 1200U) {
                if (response->available() <= 0) {
                    if (!response->connected()) break;
                    vTaskDelay(pdMS_TO_TICKS(5));
                    continue;
                }
                const int next = response->read();
                if (next >= 0) responseBody[received++] = (char)next;
            }
            StaticJsonDocument<192> failure;
            if (received && !deserializeJson(failure, responseBody)) {
                const char* detail = failure["error"] | "";
                char safe[50]{};
                size_t used = 0U;
                while (detail[used] && used + 1U < sizeof(safe)) {
                    const char c = detail[used];
                    safe[used++] = ((c >= 'a' && c <= 'z') ||
                                    (c >= '0' && c <= '9') || c == '_')
                        ? c : '_';
                }
                if (safe[0])
                    snprintf(reason, sizeof(reason), "remote_http_%d_%s", httpCode, safe);
            }
        }
        publish("error", 0U, job.size, reason);
        http.end();
        return;
    }
    // RemoteDisplay's HTTP reply uses NDJSON. Each event comes from the
    // same outgoing HTTP response; there are no separate network polls.
    WiFiClient* source = http.getStreamPtr();
    size_t n = 0U;
    char line[256]{};
    bool accepted = false, failed = false;
    const uint32_t startedAt = millis();
    uint32_t lastData = startedAt;
    while ((uint32_t)(millis() - startedAt) < kTotalMs &&
           (uint32_t)(millis() - lastData) < kIdleMs) {
        const int available = source ? source->available() : 0;
        if (available <= 0) {
            if (!source || !source->connected()) break;
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        const int ch = source->read();
        if (ch < 0) continue;
        lastData = millis();
        if (ch != '\n') {
            if (n + 1U >= sizeof(line)) {
                publish("error", 0U, job.size, "remote_progress_overflow");
                failed = true;
                break;
            }
            line[n++] = (char)ch;
            continue;
        }
        line[n] = '\0';
        n = 0U;
        StaticJsonDocument<256> progress;
        if (deserializeJson(progress, line)) {
            publish("error", 0U, job.size, "remote_progress_invalid");
            failed = true;
            break;
        }
        const char* phase = progress["phase"] | "";
        const size_t sent = progress["sent"] | 0U;
        const size_t total = progress["total"] | 0U;
        if (!strcmp(phase, "verify") || !strcmp(phase, "upload")) {
            if (total != job.size || sent > total) {
                publish("error", 0U, job.size, "remote_progress_size_invalid");
                failed = true;
                break;
            }
            publish(!strcmp(phase, "verify") ? "verifying" : "uploading",
                    sent, total);
        } else if (!strcmp(phase, "verified")) {
            publish("verified", job.size, job.size);
        } else if (!strcmp(phase, "accepted")) {
            if (total != job.size || sent != job.size) {
                publish("error", 0U, job.size, "remote_final_ack_invalid");
                failed = true;
                break;
            }
            accepted = true;
            publish("done", job.size, job.size);
            break;
        } else if (!strcmp(phase, "error")) {
            const char* error = progress["error"] | "remote_nextion_uart_failed";
            char clean[80]{};
            for (size_t i = 0U; error[i] && i + 1U < sizeof(clean); ++i) {
                const char ch = error[i];
                clean[i] = ((ch >= 'a' && ch <= 'z') ||
                            (ch >= 'A' && ch <= 'Z') ||
                            (ch >= '0' && ch <= '9') ||
                            ch == '_' || ch == '-') ? ch : '_';
            }
            publish("error", sent, job.size, clean);
            failed = true;
            break;
        } else {
            publish("error", sent, job.size, "remote_unknown_progress_phase");
            failed = true;
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1));
    }
    if (!accepted && !failed) {
        // Never retry a transfer after the remote began programming UART.
        publish("error", 0U, job.size, "remote_tft_result_unconfirmed");
    }
    http.end();
}

void worker(void* raw) {
    Job* job = static_cast<Job*>(raw);
    if (job) {
        transfer(*job);
        delete job;
    }
    portENTER_CRITICAL(&gLock);
    gBusy = false;
    portEXIT_CRITICAL(&gLock);
    vTaskDelete(nullptr);
}
} // namespace

bool remoteNextionOtaStart(const char* url, const char* filename,
                          const char* peerIp, size_t size, const char* sha256,
                          const char* recoveryModel,
                          const HmiService* hmi, char* error, size_t errorLen) {
    const auto fail = [error,errorLen](const char* why) {
        if (error && errorLen) snprintf(error, errorLen, "%s", why);
        return false;
    };
    if (!url || !filename || !peerIp || !hmi || strlen(peerIp) >= 16U ||
        size < 256U || size > kMaxTft || !validSha(sha256)) {
        return fail("invalid_tft_metadata");
    }
    HmiDisplayIdentity identity{};
    const bool detected = hmi->getActiveDisplayIdentity &&
        hmi->getActiveDisplayIdentity(hmi->ctx, &identity) &&
        identity.compatibility[0];
    const bool manualRecovery = recoveryModel && recoveryModel[0];
    const char* chosenModel = manualRecovery ? recoveryModel :
                              detected ? identity.compatibility : "";
    if (!NextionTftRecovery::allowed(detected ? &identity : nullptr,
                                    chosenModel, manualRecovery) ||
        !validTftName(filename, chosenModel) ||
        !validReleaseUrl(url, filename)) {
        return fail("tft_model_or_release_mismatch");
    }
    IPAddress peer;
    if (!peer.fromString(peerIp)) return fail("remote_peer_ip_invalid");
    Job* job = new (std::nothrow) Job();
    if (!job) return fail("low_internal_memory");
    snprintf(job->url, sizeof(job->url), "%s", url);
    snprintf(job->name, sizeof(job->name), "%s", filename);
    snprintf(job->peerIp, sizeof(job->peerIp), "%s", peerIp);
    snprintf(job->model, sizeof(job->model), "%s", chosenModel);
    snprintf(job->sha, sizeof(job->sha), "%s", sha256);
    job->recovery = manualRecovery;
    job->size = size;
    job->hmi = hmi;
    portENTER_CRITICAL(&gLock);
    const bool busy = gBusy;
    if (!busy) {
        gBusy = true;
        gStatus = Status{};
        gStatus.phase = "connecting";
        gStatus.total = (uint32_t)size;
    }
    portEXIT_CRITICAL(&gLock);
    if (busy) {
        delete job;
        return fail("remote_nextion_ota_busy");
    }
    if (xTaskCreatePinnedToCore(worker, "remote_nextion_tft", 8192, job,
                                1U, nullptr, 0) != pdPASS) {
        portENTER_CRITICAL(&gLock);
        gBusy = false;
        portEXIT_CRITICAL(&gLock);
        delete job;
        return fail("tft_worker_unavailable");
    }
    return true;
}

bool remoteNextionOtaBusy() {
    portENTER_CRITICAL(&gLock);
    const bool busy = gBusy;
    portEXIT_CRITICAL(&gLock);
    return busy;
}

bool remoteNextionOtaStatus(char* out, size_t outLen) {
    if (!out || outLen < 180U) return false;
    Status s{};
    portENTER_CRITICAL(&gLock);
    s = gStatus;
    portEXIT_CRITICAL(&gLock);
    const int n = snprintf(out, outLen,
        "{\"ok\":true,\"phase\":\"%s\",\"sent\":%lu,\"total\":%lu,\"error\":\"%s\"}",
        s.phase, (unsigned long)s.sent, (unsigned long)s.total, s.error);
    return n > 0 && (size_t)n < outLen;
}
