#include "LegacyRemoteOta.h"

#include <Arduino.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <esp_heap_caps.h>
#include <mbedtls/sha256.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include "Core/OtaPsramPolicy.h"

namespace {
constexpr size_t kMaxImage = 0x180000U;
constexpr size_t kChunk = 512U;
struct Job {
    char url[256]{};
    char peerIp[16]{};
    char version[24]{};
    // Authenticated UDP FirmwareInfo captured BEFORE the OTA. For a
    // same-semver new-build update, "0.7.3" alone is NOT reboot evidence.
    char previousFirmwareVersion[40]{};
    uint32_t previousBootGeneration = 0U;
    size_t size = 0U;
    uint8_t expected[32]{};
    const HmiService* hmi = nullptr;
};
struct Status {
    const char* stage = "idle";
    uint32_t sent = 0U, total = 0U;
    char error[80]{};
};
portMUX_TYPE gMux = portMUX_INITIALIZER_UNLOCKED;
Status gStatus{};
bool gBusy = false;

void state(const char* stage, size_t sent, size_t total, const char* error = "") {
    portENTER_CRITICAL(&gMux);
    gStatus.stage = stage;
    gStatus.sent = (uint32_t)sent;
    gStatus.total = (uint32_t)total;
    snprintf(gStatus.error, sizeof(gStatus.error), "%s", error);
    portEXIT_CRITICAL(&gMux);
}

bool parseName(const char* name, char* version, size_t capacity) {
    constexpr char prefix[] = "FlowIO_RemoteDisplay_ESP32-";
    const size_t pfx = sizeof(prefix) - 1U;
    if (!name || !version) return false;
    const size_t len = strlen(name);
    if (len <= pfx + 4U || len >= 96U || strncmp(name, prefix, pfx) != 0 ||
        strcmp(name + len - 4U, ".bin") != 0 ||
        len - pfx - 4U >= capacity) return false;
    uint8_t dots = 0U;
    bool digit = false;
    for (size_t i = pfx; i < len - 4U; ++i) {
        const char c = name[i];
        if (c >= '0' && c <= '9') digit = true;
        else if (c == '.' && digit && dots < 2U) {
            ++dots;
            digit = false;
        } else return false;
    }
    if (dots != 2U || !digit) return false;
    memcpy(version, name + pfx, len - pfx - 4U);
    version[len - pfx - 4U] = '\0';
    return true;
}

bool parseSha(const char* hex, uint8_t sha[32]) {
    if (!hex || strlen(hex) != 64U) return false;
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + c - 'a';
        return -1;
    };
    for (size_t i = 0U; i < 32U; ++i) {
        const int hi = digit(hex[2U*i]), lo = digit(hex[2U*i+1U]);
        if (hi < 0 || lo < 0) return false;
        sha[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

// The UDP lease is deliberately short (4 s) to reconnect a sleeping
// Nextion quickly. A long release HTTP GET can briefly make the peer appear
// offline even when it reconnects to the SAME authenticated IP. Distinguish
// a missing lease from an actually different authenticated peer.
enum class PeerState : uint8_t { Reconnecting, SameIp, DifferentIp };

PeerState peerState(const Job& job) {
    if (!job.hmi || !job.hmi->getRemoteDisplayStatus ||
        !job.hmi->getRemoteDisplayIp) return PeerState::Reconnecting;
    bool enabled = false, connected = false;
    if (!job.hmi->getRemoteDisplayStatus(job.hmi->ctx, &enabled, &connected, nullptr) ||
        !enabled || !connected) return PeerState::Reconnecting;
    char ip[16]{};
    if (!job.hmi->getRemoteDisplayIp(job.hmi->ctx, ip, sizeof(ip)))
        return PeerState::Reconnecting;
    return strcmp(ip, job.peerIp) == 0
        ? PeerState::SameIp : PeerState::DifferentIp;
}

bool samePeer(const Job& job) {
    return peerState(job) == PeerState::SameIp;
}

// Called ONLY in the OTA worker, once the full image has passed SHA-256
// verification and BEFORE any byte is written to the remote ESP32. Never
// change the destination IP, and never retry a partial Flash write.
bool waitForOriginalPeer(const Job& job, const char*& failure) {
    constexpr uint32_t ReauthWaitMs = 15000U;
    constexpr uint32_t ReauthCheckMs = 250U;
    PeerState stateNow = peerState(job);
    if (stateNow == PeerState::SameIp) return true;
    if (stateNow == PeerState::DifferentIp) {
        failure = "udp_peer_changed";
        return false;
    }
    state("waiting_peer", job.size, job.size);
    const uint32_t startedAt = millis();
    while ((uint32_t)(millis() - startedAt) < ReauthWaitMs) {
        vTaskDelay(pdMS_TO_TICKS(ReauthCheckMs));
        stateNow = peerState(job);
        if (stateNow == PeerState::SameIp) {
            return true;
        }
        if (stateNow == PeerState::DifferentIp) {
            failure = "udp_peer_changed";
            return false;
        }
    }
    failure = "udp_peer_reconnect_timeout";
    return false;
}

bool firmwareConfirmed(const Job& job) {
    if (!samePeer(job) || !job.hmi->getRemoteDisplayFirmwareVersion) return false;
    char current[40]{};
    if (!job.hmi->getRemoteDisplayFirmwareVersion(job.hmi->ctx, current, sizeof(current)))
        return false;
    // Never confirm the *old* 0.7.3+build as a successful 0.7.3+newBuild.
    // The UDP source IP and protocol can remain connected until reboot;
    // accepting just the semantic version would falsely show 100%.
    if (job.previousFirmwareVersion[0] != '\0' &&
        strcmp(current, job.previousFirmwareVersion) == 0) {
        // Reinstalling an identical image is valid, but the old UDP
        // FirmwareInfo cannot prove that the ESP32 rebooted. Require
        // a new authenticated process generation for same-image OTA.
        if (!job.previousBootGeneration ||
            !job.hmi->getRemoteDisplayBootGeneration ||
            job.hmi->getRemoteDisplayBootGeneration(job.hmi->ctx) <= job.previousBootGeneration)
            return false;
    }
    const size_t n = strlen(job.version);
    return strncmp(current, job.version, n) == 0 &&
           (current[n] == '+' || current[n] == '\0');
}

void perform(const Job& job) {
    const char* failure = nullptr;
    uint8_t* image = nullptr;
    do {
        const size_t freeBytes = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
        if (!OtaPsramPolicy::canStageImage(job.size, freeBytes, largest)) {
            failure = "psram_preverify_unavailable";
            break;
        }
        image = (uint8_t*)heap_caps_malloc(job.size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!image) { failure = "psram_allocation_failed"; break; }
        state("downloading", 0U, job.size);
        WiFiClient sourceClient;
        HTTPClient http;
        http.setReuse(false);
        http.setConnectTimeout(7000);
        http.setTimeout(30000);
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        if (!http.begin(sourceClient, String(job.url))) {
            failure = "release_http_unavailable";
            break;
        }
        const int code = http.GET();
        if (code != HTTP_CODE_OK || http.getSize() != (int)job.size) {
            failure = "release_http_size_mismatch";
            http.end();
            break;
        }
        WiFiClient* source = http.getStreamPtr();
        const uint32_t started = millis();
        uint32_t lastData = started;
        size_t received = 0U;
        while (received < job.size) {
            if ((uint32_t)(millis() - started) >= 300000U ||
                (uint32_t)(millis() - lastData) >= 30000U) {
                failure = "release_download_timeout";
                break;
            }
            const int available = source ? source->available() : 0;
            if (available <= 0) {
                if (!source || !source->connected()) {
                    failure = "release_download_interrupted";
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(5));
                continue;
            }
            const size_t remaining = job.size - received;
            const size_t take = min((size_t)available, min(kChunk, remaining));
            const int n = source->read(image + received, take);
            if (n <= 0) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
            received += (size_t)n;
            lastData = millis();
            if ((received % 16384U) < kChunk || received == job.size)
                state("downloading", received, job.size);
            vTaskDelay(pdMS_TO_TICKS(2));
        }
        http.end();
        if (failure) break;

        state("verifying", job.size, job.size);
        mbedtls_sha256_context sha;
        mbedtls_sha256_init(&sha);
        unsigned char digest[32]{};
        const bool valid =
            mbedtls_sha256_starts(&sha, 0) == 0 &&
            mbedtls_sha256_update(&sha, image, job.size) == 0 &&
            mbedtls_sha256_finish(&sha, digest) == 0;
        mbedtls_sha256_free(&sha);
        if (!valid || memcmp(digest, job.expected, sizeof(digest)) != 0) {
            failure = "release_sha256_mismatch";
            break;
        }
        if (!waitForOriginalPeer(job, failure)) break;
        IPAddress target;
        if (!target.fromString(job.peerIp)) { failure = "remote_ip_invalid"; break; }
        WiFiClient remote;
        remote.setTimeout(15000);
        if (!remote.connect(target, 80, 7000)) {
            failure = "remote_http_unavailable";
            break;
        }
        remote.printf("POST /api/system/firmware HTTP/1.1\r\n"
                      "Host: %s\r\nContent-Type: application/octet-stream\r\n"
                      "Content-Length: %lu\r\nConnection: close\r\n\r\n",
                      job.peerIp, (unsigned long)job.size);
        state("uploading", 0U, job.size);
        const uint32_t uploadStarted = millis();
        uint32_t lastSent = uploadStarted;
        size_t sent = 0U;
        while (sent < job.size) {
            if ((uint32_t)(millis() - uploadStarted) >= 180000U ||
                (uint32_t)(millis() - lastSent) >= 10000U || !remote.connected()) {
                failure = "remote_upload_interrupted";
                break;
            }
            const size_t count = min(kChunk, job.size - sent);
            const size_t n = remote.write(image + sent, count);
            if (!n) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
            sent += n;
            lastSent = millis();
            if ((sent % 16384U) < kChunk || sent == job.size)
                state("uploading", sent, job.size);
            vTaskDelay(pdMS_TO_TICKS(2));
        }
        if (failure) { remote.stop(); break; }
        // A 202 is definitive acknowledgement; a closed connection is not.
        char line[64]{};
        size_t used = 0U;
        const uint32_t replyStarted = millis();
        while (remote.connected() && (uint32_t)(millis() - replyStarted) < 15000U) {
            const int ch = remote.read();
            if (ch < 0) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
            if (ch == '\n') break;
            if (ch != '\r' && used + 1U < sizeof(line)) line[used++] = (char)ch;
        }
        remote.stop();
        if (used && strstr(line, " 202 ") == nullptr) {
            failure = "remote_rejected_firmware";
            break;
        }
        state("confirming", job.size, job.size);
        heap_caps_free(image);
        image = nullptr;
        bool confirmed = false;
        const uint32_t bootStarted = millis();
        while ((uint32_t)(millis() - bootStarted) < 90000U) {
            if (firmwareConfirmed(job)) { confirmed = true; break; }
            vTaskDelay(pdMS_TO_TICKS(3000));
        }
        if (confirmed) state("done", job.size, job.size);
        else failure = "new_remote_firmware_unconfirmed";
    } while (false);
    if (image) heap_caps_free(image);
    if (failure) state("error", 0U, job.size, failure);
}

void task(void* context) {
    Job* job = static_cast<Job*>(context);
    if (job) { perform(*job); delete job; }
    portENTER_CRITICAL(&gMux);
    gBusy = false;
    portEXIT_CRITICAL(&gMux);
    vTaskDelete(nullptr);
}
} // namespace

bool legacyRemoteOtaStart(const char* url, const char* filename, const char* peerIp,
                          size_t size, const char* sha256, const HmiService* hmi,
                          char* error, size_t errorLen) {
    const auto fail = [error,errorLen](const char* reason) {
        if (error && errorLen) snprintf(error, errorLen, "%s", reason);
        return false;
    };
    if (!url || strncmp(url, "http://", 7U) != 0 || strlen(url) >= 256U ||
        !peerIp || strlen(peerIp) >= 16U || size < 4096U ||
        size > kMaxImage || !hmi) return fail("invalid_migration_request");
    Job* job = new (std::nothrow) Job();
    if (!job) return fail("low_internal_memory");
    job->size = size;
    job->hmi = hmi;
    snprintf(job->url, sizeof(job->url), "%s", url);
    snprintf(job->peerIp, sizeof(job->peerIp), "%s", peerIp);
    if (!parseName(filename, job->version, sizeof(job->version)) ||
        !parseSha(sha256, job->expected) || !samePeer(*job)) {
        delete job;
        return fail("manifest_or_peer_invalid");
    }
    // Snapshot the initial full version via the existing authenticated
    // UDP session before spawning the worker. No extra HTTP request.
    if (hmi->getRemoteDisplayFirmwareVersion) {
        (void)hmi->getRemoteDisplayFirmwareVersion(
            hmi->ctx, job->previousFirmwareVersion,
            sizeof(job->previousFirmwareVersion));
    }
    if (hmi->getRemoteDisplayBootGeneration) {
        job->previousBootGeneration = hmi->getRemoteDisplayBootGeneration(hmi->ctx);
    }
    LOGI("RemoteDisplay OTA confirmation baseline version=%s boot_generation=%lu",
         job->previousFirmwareVersion,
         (unsigned long)job->previousBootGeneration);
    portENTER_CRITICAL(&gMux);
    const bool busy = gBusy;
    if (!busy) { gBusy = true; gStatus = Status{}; gStatus.stage = "downloading"; gStatus.total = (uint32_t)size; }
    portEXIT_CRITICAL(&gMux);
    if (busy) { delete job; return fail("migration_busy"); }
    if (xTaskCreatePinnedToCore(task, "remote_ota_legacy", 8192, job,
                                1U, nullptr, 0) != pdPASS) {
        portENTER_CRITICAL(&gMux);
        gBusy = false;
        portEXIT_CRITICAL(&gMux);
        delete job;
        return fail("worker_unavailable");
    }
    return true;
}

bool legacyRemoteOtaBusy() {
    portENTER_CRITICAL(&gMux);
    const bool busy = gBusy;
    portEXIT_CRITICAL(&gMux);
    return busy;
}

bool legacyRemoteOtaStatus(char* out, size_t outLen) {
    if (!out || outLen < 180U) return false;
    Status s{};
    portENTER_CRITICAL(&gMux);
    s = gStatus;
    portEXIT_CRITICAL(&gMux);
    const int n = snprintf(out, outLen,
        "{\"ok\":true,\"stage\":\"%s\",\"sent\":%lu,\"total\":%lu,\"error\":\"%s\"}",
        s.stage, (unsigned long)s.sent, (unsigned long)s.total, s.error);
    return n > 0 && (size_t)n < outLen;
}
