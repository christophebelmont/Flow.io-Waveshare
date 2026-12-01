/**
 * @file ConfigMenuModel.cpp
 * @brief Implementation file.
 */

#include "Modules/HMIModule/ConfigMenuModel.h"
#include "Modules/HMIModule/ConfigMenuPaths.h"
#include "Domain/Pool/PoolDomain.h"

#include "Core/BufferUsageTracker.h"
#include "Core/SystemLimits.h"

#include <ArduinoJson.h>
#include <memory>
#include <new>
#include <algorithm>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {

static constexpr size_t kMenuJsonDocCapacity = Limits::Mqtt::Buffers::StateCfg + 512U;

static void copyStr_(char* dst, size_t cap, const char* src)
{
    if (!dst || cap == 0) return;
    if (!src) src = "";
    snprintf(dst, cap, "%s", src);
}

static bool parseBoolText_(const char* text, bool& out)
{
    if (!text) return false;
    if (strcasecmp(text, "1") == 0 || strcasecmp(text, "true") == 0 ||
        strcasecmp(text, "on") == 0 || strcasecmp(text, "yes") == 0) {
        out = true;
        return true;
    }
    if (strcasecmp(text, "0") == 0 || strcasecmp(text, "false") == 0 ||
        strcasecmp(text, "off") == 0 || strcasecmp(text, "no") == 0) {
        out = false;
        return true;
    }
    return false;
}

static void trimFloat_(char* s)
{
    if (!s) return;
    char* dot = strchr(s, '.');
    if (!dot) return;

    char* end = s + strlen(s) - 1;
    while (end > dot && *end == '0') {
        *end = '\0';
        --end;
    }
    if (end == dot) *end = '\0';
}

static bool isHexDisplayField_(const char* module, const char* key)
{
    if (!module || !key) return false;
    if (strcmp(key, "target_addr") == 0) {
        return strcmp(module, "elink/client") == 0;
    }
    if (strcmp(key, "address") != 0) return false;
    if (strcmp(module, "elink/server") == 0) return true;
    return strncmp(module, "io/drivers/", strlen("io/drivers/")) == 0;
}

static bool parseIntText_(const char* text, bool hexDisplay, int32_t& out)
{
    if (!text) return false;
    char* end = nullptr;
    const int base = hexDisplay ? 16 : 10;
    const long v = strtol(text, &end, base);
    if (!end || *end != '\0') return false;
    out = (int32_t)v;
    return true;
}

static bool parseFloatText_(const char* text, float& out)
{
    if (!text) return false;

    char normalized[64]{};
    const size_t maxCopy = sizeof(normalized) - 1U;
    size_t len = strnlen(text, maxCopy);
    memcpy(normalized, text, len);
    normalized[len] = '\0';

    size_t start = 0U;
    while (normalized[start] != '\0' && isspace((unsigned char)normalized[start])) ++start;

    while (len > start && isspace((unsigned char)normalized[len - 1U])) {
        normalized[len - 1U] = '\0';
        --len;
    }
    if (normalized[start] == '\0') return false;

    if (start > 0U) memmove(normalized, normalized + start, strlen(normalized + start) + 1U);
    for (size_t i = 0U; normalized[i] != '\0'; ++i) {
        if (normalized[i] == ',') normalized[i] = '.';
    }

    char* end = nullptr;
    const float v = strtof(normalized, &end);
    if (!end || *end != '\0') return false;
    out = v;
    return true;
}

static void formatHexInt_(char* out, size_t outLen, int32_t value)
{
    if (!out || outLen == 0) return;

    const bool negative = value < 0;
    const uint32_t raw = negative ? (uint32_t)(-(int64_t)value) : (uint32_t)value;
    const int width = (raw <= 0xFFU) ? 2 : 0;
    if (negative) {
        if (width > 0) snprintf(out, outLen, "-0x%0*lX", width, (unsigned long)raw);
        else snprintf(out, outLen, "-0x%lX", (unsigned long)raw);
        return;
    }
    if (width > 0) snprintf(out, outLen, "0x%0*lX", width, (unsigned long)raw);
    else snprintf(out, outLen, "0x%lX", (unsigned long)raw);
}

static bool jsonEscape_(char* out, size_t outLen, const char* in)
{
    if (!out || outLen == 0) return false;
    if (!in) in = "";

    size_t pos = 0;
    for (size_t i = 0; in[i] != '\0'; ++i) {
        const unsigned char uc = (unsigned char)in[i];
        const char c = (char)uc;
        if (c == '"' || c == '\\') {
            if (pos + 2 >= outLen) return false;
            out[pos++] = '\\';
            out[pos++] = c;
        } else if (uc < 32U) {
            if (pos + 6 >= outLen) return false;
            const int n = snprintf(out + pos, outLen - pos, "\\u%04X", (unsigned)uc);
            if (n != 6) return false;
            pos += 6U;
        } else {
            if (pos + 1 >= outLen) return false;
            out[pos++] = c;
        }
    }
    out[pos] = '\0';
    return true;
}

static uint8_t countCsvOptions_(const char* csv)
{
    if (!csv || csv[0] == '\0') return 0;

    uint8_t count = 0;
    const char* p = csv;
    while (*p != '\0') {
        bool hasToken = false;
        while (*p != '\0' && *p != '|') {
            hasToken = true;
            ++p;
        }
        if (hasToken && count < 0xFFU) ++count;
        if (*p == '|') ++p;
    }
    return count;
}

static bool csvOptionAt_(const char* csv, uint8_t wanted, char* out, size_t outLen)
{
    if (!out || outLen == 0) return false;
    out[0] = '\0';
    if (!csv || csv[0] == '\0') return false;

    uint8_t index = 0;
    const char* p = csv;
    while (*p != '\0') {
        char token[48]{};
        uint8_t n = 0;
        while (*p != '\0' && *p != '|') {
            if (n < (uint8_t)(sizeof(token) - 1U)) token[n++] = *p;
            ++p;
        }
        token[n] = '\0';
        if (n > 0) {
            if (index == wanted) {
                copyStr_(out, outLen, token);
                return true;
            }
            ++index;
        }
        if (*p == '|') ++p;
    }
    return false;
}

static bool csvOptionIndex_(const char* csv, const char* value, uint8_t& out)
{
    if (!csv || !value) return false;

    uint8_t index = 0;
    const char* p = csv;
    while (*p != '\0') {
        char token[48]{};
        uint8_t n = 0;
        while (*p != '\0' && *p != '|') {
            if (n < (uint8_t)(sizeof(token) - 1U)) token[n++] = *p;
            ++p;
        }
        token[n] = '\0';
        if (n > 0) {
            if (strcmp(token, value) == 0) {
                out = index;
                return true;
            }
            ++index;
        }
        if (*p == '|') ++p;
    }
    return false;
}

// Match the Web Config Store policy: expander02 and expander03 have no
// hardware in the Waveshare profile. Hide their menu entries on all Nextion
// sizes without removing persistent settings or changing the HMI files.
static bool hiddenWaveshareExpanderPath_(const char* path)
{
    if (!path) return false;
    for (const char* p = path; *p; ++p) {
        if (p != path && p[-1] != '/') continue;
        if ((strncmp(p, "expander02", 10U) == 0 ||
             strncmp(p, "expander03", 10U) == 0) &&
            (p[10] == '\0' || p[10] == '/')) return true;
    }
    return false;
}

static bool startsWithBranch_(const char* module, const char* branch)
{
    if (!module) return false;
    if (!branch || branch[0] == '\0') return true;
    const size_t len = strlen(branch);
    return strncmp(module, branch, len) == 0 && module[len] == '/';
}

static bool immediateChildForBranch_(const char* module,
                                     const char* branch,
                                     char* child,
                                     size_t childLen,
                                     char* fullPath,
                                     size_t fullPathLen)
{
    if (!module || !child || childLen == 0 || !fullPath || fullPathLen == 0) return false;
    child[0] = '\0';
    fullPath[0] = '\0';

    const char* rel = module;
    if (branch && branch[0] != '\0') {
        if (!startsWithBranch_(module, branch)) return false;
        rel = module + strlen(branch) + 1U;
    }
    if (!rel || rel[0] == '\0') return false;

    uint8_t n = 0;
    while (rel[n] != '\0' && rel[n] != '/' && n + 1U < childLen) {
        child[n] = rel[n];
        ++n;
    }
    child[n] = '\0';
    if (child[0] == '\0') return false;

    if (branch && branch[0] != '\0') {
        const int written = snprintf(fullPath, fullPathLen, "%s/%s", branch, child);
        return written > 0 && (size_t)written < fullPathLen;
    }

    copyStr_(fullPath, fullPathLen, child);
    return fullPath[0] != '\0';
}

static uint8_t editTypeFromValueType_(ConfigMenuValueType type)
{
    switch (type) {
        case ConfigMenuValueType::Bool:
            return 3U;
        case ConfigMenuValueType::Int:
            return 1U;
        case ConfigMenuValueType::Float:
            return 2U;
        case ConfigMenuValueType::Text:
        case ConfigMenuValueType::Unknown:
        default:
            return 0U;
    }
}

} // namespace

bool ConfigMenuModel::begin(const ConfigStoreService* cfgSvc)
{
    cfgSvc_ = cfgSvc;
    hints_ = nullptr;
    hintCount_ = 0;
    mode_ = ConfigMenuMode::Browse;
    pageIndex_ = 0;
    editReturnPageIndex_ = 0;
    currentModule_[0] = '\0';
    previousModule_[0] = '\0';
    BufferUsageTracker::note(TrackedBufferId::ConfigMenuHeap, 0U, 0U, "stateless", nullptr);
    return cfgSvc_ != nullptr;
}

void ConfigMenuModel::setHints(const ConfigMenuHint* hints, uint8_t count)
{
    hints_ = hints;
    hintCount_ = count;
}

bool ConfigMenuModel::home()
{
    if (!isHome()) copyStr_(previousModule_, sizeof(previousModule_), currentModule_);
    mode_ = ConfigMenuMode::Browse;
    currentModule_[0] = '\0';
    pageIndex_ = 0;
    editReturnPageIndex_ = 0;
    return cfgSvc_ && cfgSvc_->listModules;
}

bool ConfigMenuModel::back()
{
    if (mode_ == ConfigMenuMode::Edit) {
        mode_ = ConfigMenuMode::Browse;
        copyStr_(currentModule_, sizeof(currentModule_), previousModule_);
        previousModule_[0] = '\0';
        pageIndex_ = editReturnPageIndex_;
        const uint8_t cnt = pageCount();
        if (cnt == 0U) pageIndex_ = 0U;
        else if (pageIndex_ >= cnt) pageIndex_ = (uint8_t)(cnt - 1U);
        editReturnPageIndex_ = 0U;
        return true;
    }

    if (isHome()) return false;
    char* slash = strrchr(currentModule_, '/');
    if (!slash) {
        currentModule_[0] = '\0';
    } else {
        *slash = '\0';
    }
    pageIndex_ = 0;
    return true;
}

bool ConfigMenuModel::openModule(const char* module)
{
    if (!module || module[0] == '\0' ||
        hiddenWaveshareExpanderPath_(module)) return false;
    if (!cfgSvc_ || !cfgSvc_->toJsonModule) return false;
    if (!moduleExists_(module)) return false;

    if (!isHome()) copyStr_(previousModule_, sizeof(previousModule_), currentModule_);
    else previousModule_[0] = '\0';
    editReturnPageIndex_ = pageIndex_;

    copyStr_(currentModule_, sizeof(currentModule_), module);
    mode_ = ConfigMenuMode::Edit;
    pageIndex_ = 0;
    return true;
}

bool ConfigMenuModel::refreshCurrent()
{
    return cfgSvc_ != nullptr;
}

bool ConfigMenuModel::enterRow(uint8_t rowOnPage)
{
    if (mode_ != ConfigMenuMode::Browse) return false;
    if (rowOnPage >= RowsPerPage) return false;

    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);

    char fullPath[PathCapacity]{};
    char label[28]{};
    bool hasChildren = false;
    bool hasModule = false;
    if (!branchRowAt_(currentModule_,
                      idx,
                      fullPath,
                      sizeof(fullPath),
                      label,
                      sizeof(label),
                      hasChildren,
                      hasModule)) {
        return false;
    }
    if (!hasChildren) return false;

    copyStr_(previousModule_, sizeof(previousModule_), currentModule_);
    copyStr_(currentModule_, sizeof(currentModule_), fullPath);
    pageIndex_ = 0;
    return true;
}

bool ConfigMenuModel::editRow(uint8_t rowOnPage)
{
    if (mode_ != ConfigMenuMode::Browse) return false;
    if (rowOnPage >= RowsPerPage) return false;

    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);

    char fullPath[PathCapacity]{};
    char label[28]{};
    bool hasChildren = false;
    bool hasModule = false;
    if (!branchRowAt_(currentModule_,
                      idx,
                      fullPath,
                      sizeof(fullPath),
                      label,
                      sizeof(label),
                      hasChildren,
                      hasModule)) {
        return false;
    }
    // Opening a registered leaf must not depend on its JSON having already
    // been exported and fully parsed by moduleRowCount_().
    if (!hasModule) return false;
    return openModule(fullPath);
}

uint8_t ConfigMenuModel::pageCount() const
{
    const uint8_t rows = currentRowCount_();
    if (rows == 0) return 1;
    return (uint8_t)((rows + RowsPerPage - 1U) / RowsPerPage);
}

bool ConfigMenuModel::nextPage()
{
    const uint8_t cnt = pageCount();
    if (pageIndex_ + 1U >= cnt) return false;
    ++pageIndex_;
    return true;
}

bool ConfigMenuModel::prevPage()
{
    if (pageIndex_ == 0) return false;
    --pageIndex_;
    return true;
}

size_t ConfigMenuModel::listSortedModules_(const char** modules, size_t max) const
{
    if (!modules || max == 0 || !cfgSvc_ || !cfgSvc_->listModules) return 0;
    const size_t count = std::min(cfgSvc_->listModules(cfgSvc_->ctx, modules, max), max);
    for (size_t i = 0; i < count; ++i) if (!modules[i]) modules[i] = "";
    std::sort(modules, modules + count, [](const char* a, const char* b) { return strcmp(a, b) < 0; });
    return count;
}

uint8_t ConfigMenuModel::currentRowCount_() const
{
    if (mode_ == ConfigMenuMode::Browse) return branchRowCount_(currentModule_);
    return moduleRowCount_(currentModule_);
}

uint8_t ConfigMenuModel::collectBranchPaths_(const char* branch, BranchPath* paths) const
{
    if (!paths) return 0U;
    // Same semantics as the Web: a declared virtual folder uses its
    // explicit children, not an independently reconstructed list.
    // These are generated from the SAME Web metadata at build time.
    if (HmiConfigPaths::isVirtualBranch(branch)) {
        const size_t childCount = HmiConfigPaths::virtualChildCount(branch);
        const uint8_t bounded = (uint8_t)((childCount < MaxRows) ? childCount : MaxRows);
        uint8_t count = 0U;
        for (uint8_t i = 0U; i < bounded; ++i) {
            char child[PathCapacity]{};
            if (!HmiConfigPaths::virtualChildAt(branch, i, child, sizeof(child))) return count;
            if (hiddenWaveshareExpanderPath_(child)) continue;
            copyStr_(paths[count].path, sizeof(paths[count].path), child);
            ++count;
        }
        return count;
    }
    // Normal folders use registered modules and the generated display aliases.
    // Keep lists on heap to protect the small ESP32 HMI task stack.
    std::unique_ptr<const char*[]> modules(new (std::nothrow) const char*[MaxModules]{});
    const size_t moduleCount = listSortedModules_(modules.get(), MaxModules);
    uint8_t count = 0U;
    for (size_t i = 0; i < moduleCount; ++i) {
        if (hiddenWaveshareExpanderPath_(modules[i])) continue;
        char display[PathCapacity]{};
        if (!HmiConfigPaths::toDisplay(modules[i], display, sizeof(display))) continue;
        if (hiddenWaveshareExpanderPath_(display)) continue;
        char child[PathCapacity]{};
        char full[PathCapacity]{};
        if (!immediateChildForBranch_(display, branch, child, sizeof(child),
                                      full, sizeof(full))) continue;
        bool duplicate = false;
        for (uint8_t j = 0; j < count; ++j) {
            if (strcmp(paths[j].path, full) == 0) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        if (count >= MaxRows) break;
        copyStr_(paths[count].path, sizeof(paths[count].path), full);
        ++count;
    }
    std::sort(paths, paths + count,
              [](const BranchPath& a, const BranchPath& b) {
                  return strcmp(a.path, b.path) < 0;
              });
    return count;
}

uint8_t ConfigMenuModel::branchRowCount_(const char* branch) const
{
    std::unique_ptr<BranchPath[]> paths(new (std::nothrow) BranchPath[MaxRows]{});
    return paths ? collectBranchPaths_(branch, paths.get()) : 0U;
}

uint8_t ConfigMenuModel::moduleRowCount_(const char* module) const
{
    if (!cfgSvc_ || !cfgSvc_->toJsonModule || !module || module[0] == '\0') return 0;

    char* jsonBuf = (char*)malloc(Limits::Mqtt::Buffers::StateCfg);
    if (!jsonBuf) return 0;
    jsonBuf[0] = '\0';

    bool truncated = false;
    char store[PathCapacity]{};
    if (!HmiConfigPaths::toStore(module, store, sizeof(store))) {
        free(jsonBuf);
        return 0;
    }
    const bool ok = cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                          store,
                                          jsonBuf,
                                          Limits::Mqtt::Buffers::StateCfg,
                                          &truncated);
    if (!ok || truncated) {
        free(jsonBuf);
        return 0;
    }

    DynamicJsonDocument doc(kMenuJsonDocCapacity);
    const DeserializationError err = deserializeJson(doc, jsonBuf);
    free(jsonBuf);
    if (err || !doc.is<JsonObjectConst>()) return 0;

    uint8_t count = 0;
    JsonObjectConst obj = doc.as<JsonObjectConst>();
    for (JsonPairConst kv : obj) {
        if (count >= MaxRows) break;
        Row row{};
        if (fillRowFromJson_(store, kv.key().c_str(), kv.value(), row)) {
            ++count;
        }
    }
    return count;
}

bool ConfigMenuModel::branchRowAt_(const char* branch,
                                   uint8_t index,
                                   char* fullPath,
                                   size_t fullPathLen,
                                   char* label,
                                   size_t labelLen,
                                   bool& hasChildren,
                                   bool& hasModule) const
{
    if (!fullPath || fullPathLen == 0U || !label || labelLen == 0U) return false;
    fullPath[0] = '\0';
    label[0] = '\0';
    hasChildren = false;
    hasModule = false;

    std::unique_ptr<BranchPath[]> paths(new (std::nothrow) BranchPath[MaxRows]{});
    if (!paths || index >= collectBranchPaths_(branch, paths.get())) return false;
    const char* selected = paths[index].path;
    if (!HmiConfigPaths::copyPath(selected, fullPath, fullPathLen)) return false;
    const char* slash = strrchr(selected, '/');
    const char* child = slash ? slash + 1U : selected;
    if (!decorateBranchLabel_(selected, child, label, labelLen))
        copyStr_(label, labelLen, child);
    hasModule = moduleExists_(selected);
    hasChildren = moduleHasChildren_(selected);
    // Browse never requires a successful JSON field snapshot to select a
    // registered module. The edit screen reads its values after entry.
    return label[0] != '\0';
}

bool ConfigMenuModel::decorateBranchLabel_(const char* fullPath,
                                           const char* child,
                                           char* out,
                                           size_t outLen) const
{
    if (!fullPath || !child || !out || outLen == 0) return false;
    out[0] = '\0';

    const char* slash = strrchr(fullPath, '/');
    const char* ref = slash ? (slash + 1) : child;
    if (!ref || ref[0] == '\0') ref = child;
    if (!ref || ref[0] == '\0') return false;

    // Match the Web ConfigStore tree: show Port 502/503/504 rather than
    // anonymous numeric leaves, keeping the real key untouched.
    if (strncmp(fullPath, "network/modbus-tcp/", 19U) == 0 &&
        (strcmp(ref, "502") == 0 || strcmp(ref, "503") == 0 ||
         strcmp(ref, "504") == 0)) {
        const int n = snprintf(out, outLen, "Port %s", ref);
        return n > 0 && (size_t)n < outLen;
    }

    char textName[40]{};
    bool hasName = false;

    if (strncmp(fullPath, "io/input/", 9) == 0 && strlen(ref) == 3 &&
        (ref[0] == 'a' || ref[0] == 'i') &&
        isdigit((unsigned char)ref[1]) &&
        isdigit((unsigned char)ref[2])) {
        char nameKey[16]{};
        snprintf(nameKey, sizeof(nameKey), "%c%c%c_name", ref[0], ref[1], ref[2]);
        hasName = readModuleNameField_(fullPath, nameKey, textName, sizeof(textName));
    } else if (strncmp(fullPath, "pdm/pd", 6) == 0 && strlen(ref) >= 3 && strncmp(ref, "pd", 2) == 0) {
        const char* pdName = poolDeviceDisplayNameByRef_(ref);
        if (pdName && pdName[0] != '\0') {
            copyStr_(textName, sizeof(textName), pdName);
            hasName = true;
        }
    }

    if (hasName && textName[0] != '\0') {
        const int n = snprintf(out, outLen, "%s [%s]", ref, textName);
        if (n > 0 && (size_t)n < outLen) return true;
    }

    copyStr_(out, outLen, ref);
    return true;
}

bool ConfigMenuModel::readModuleNameField_(const char* modulePath,
                                           const char* key,
                                           char* out,
                                           size_t outLen) const
{
    if (!modulePath || !key || !out || outLen == 0) return false;
    out[0] = '\0';
    if (!cfgSvc_ || !cfgSvc_->toJsonModule) return false;

    char* jsonBuf = (char*)malloc(Limits::Mqtt::Buffers::StateCfg);
    if (!jsonBuf) return false;
    jsonBuf[0] = '\0';

    bool truncated = false;
    char store[PathCapacity]{};
    if (!HmiConfigPaths::toStore(modulePath, store, sizeof(store))) {
        free(jsonBuf);
        return false;
    }
    const bool ok = cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                          store,
                                          jsonBuf,
                                          Limits::Mqtt::Buffers::StateCfg,
                                          &truncated);
    if (!ok || truncated) {
        free(jsonBuf);
        return false;
    }

    DynamicJsonDocument doc(kMenuJsonDocCapacity);
    const DeserializationError err = deserializeJson(doc, jsonBuf);
    free(jsonBuf);
    if (err || !doc.is<JsonObjectConst>()) return false;

    JsonObjectConst obj = doc.as<JsonObjectConst>();
    JsonVariantConst nameVar = obj[key];
    if (!nameVar.is<const char*>()) return false;

    const char* raw = nameVar.as<const char*>();
    if (!raw) return false;
    while (*raw == ' ' || *raw == '\t') ++raw;
    if (*raw == '\0') return false;
    copyStr_(out, outLen, raw);
    return out[0] != '\0';
}

const char* ConfigMenuModel::poolDeviceDisplayNameByRef_(const char* ref) const
{
    if (!ref || strncmp(ref, "pd", 2) != 0) return nullptr;
    const int slot = atoi(ref + 2);
    if (slot < 0) return nullptr;
    const uint8_t uSlot = (uint8_t)slot;

    const uint8_t count = (uint8_t)(sizeof(PoolDomain::kPoolDevices) / sizeof(PoolDomain::kPoolDevices[0]));
    for (uint8_t i = 0; i < count; ++i) {
        const PoolDevicePreset& preset = PoolDomain::kPoolDevices[i];
        if (preset.id == uSlot) {
            return preset.displayName;
        }
    }
    return nullptr;
}

bool ConfigMenuModel::moduleExists_(const char* module) const
{
    if (!module || module[0] == '\0' ||
        hiddenWaveshareExpanderPath_(module) ||
        HmiConfigPaths::isVirtualBranch(module)) return false;
    char store[PathCapacity]{};
    if (!HmiConfigPaths::toStore(module, store, sizeof(store)) ||
        hiddenWaveshareExpanderPath_(store)) return false;
    std::unique_ptr<const char*[]> modules(new (std::nothrow) const char*[MaxModules]{});
    const size_t moduleCount = listSortedModules_(modules.get(), MaxModules);
    for (size_t i = 0; i < moduleCount; ++i) {
        if (strcmp(modules[i], store) == 0) return true;
    }
    return false;
}

bool ConfigMenuModel::moduleHasChildren_(const char* module) const
{
    if (!module || module[0] == '\0' ||
        hiddenWaveshareExpanderPath_(module)) return false;
    if (HmiConfigPaths::isVirtualBranch(module))
        return HmiConfigPaths::virtualChildCount(module) != 0U;
    std::unique_ptr<const char*[]> modules(new (std::nothrow) const char*[MaxModules]{});
    const size_t moduleCount = listSortedModules_(modules.get(), MaxModules);
    for (size_t i = 0; i < moduleCount; ++i) {
        char display[PathCapacity]{};
        if (!HmiConfigPaths::toDisplay(modules[i], display, sizeof(display))) continue;
        if (startsWithBranch_(display, module)) return true;
    }
    return false;
}

bool ConfigMenuModel::configRowAt_(const char* module, uint8_t index, Row& out) const
{
    out = Row{};
    if (!cfgSvc_ || !cfgSvc_->toJsonModule || !module || module[0] == '\0') return false;

    char* jsonBuf = (char*)malloc(Limits::Mqtt::Buffers::StateCfg);
    if (!jsonBuf) return false;
    jsonBuf[0] = '\0';

    bool truncated = false;
    char store[PathCapacity]{};
    if (!HmiConfigPaths::toStore(module, store, sizeof(store))) {
        free(jsonBuf);
        return false;
    }
    const bool ok = cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                          store,
                                          jsonBuf,
                                          Limits::Mqtt::Buffers::StateCfg,
                                          &truncated);
    if (!ok || truncated) {
        free(jsonBuf);
        return false;
    }

    DynamicJsonDocument doc(kMenuJsonDocCapacity);
    const DeserializationError err = deserializeJson(doc, jsonBuf);
    free(jsonBuf);
    if (err || !doc.is<JsonObjectConst>()) return false;

    uint8_t current = 0;
    JsonObjectConst obj = doc.as<JsonObjectConst>();
    for (JsonPairConst kv : obj) {
        if (current >= MaxRows) break;
        Row row{};
        if (!fillRowFromJson_(store, kv.key().c_str(), kv.value(), row)) continue;
        if (current == index) {
            out = row;
            return true;
        }
        ++current;
    }
    return false;
}

bool ConfigMenuModel::fillRowFromJson_(const char* module, const char* key, JsonVariantConst value, Row& row) const
{
    row = Row{};
    if (!module || !key || key[0] == '\0') return false;

    row.editable = true;
    row.widget = ConfigMenuWidget::Text;
    copyStr_(row.module, sizeof(row.module), module);
    copyStr_(row.key, sizeof(row.key), key);
    copyStr_(row.label, sizeof(row.label), key);
    row.hexDisplay = isHexDisplayField_(module, key);

    if (value.is<bool>()) {
        row.type = ConfigMenuValueType::Bool;
        row.boolCur = value.as<bool>();
        row.widget = ConfigMenuWidget::Switch;
    } else if (value.is<int32_t>() || value.is<uint32_t>()) {
        row.type = ConfigMenuValueType::Int;
        row.intCur = value.as<int32_t>();
    } else if (value.is<float>() || value.is<double>()) {
        row.type = ConfigMenuValueType::Float;
        row.floatCur = value.as<float>();
    } else if (value.is<const char*>()) {
        row.type = ConfigMenuValueType::Text;
        copyStr_(row.textCur, sizeof(row.textCur), value.as<const char*>());
    } else {
        return false;
    }

    applyHints_(row);
    // Effective Nextion transport is a boot-time diagnostic, never editable
    // from either the on-device Nextion menu or the web ConfigStore.
    if (strcmp(module, "hmi/nextion") == 0 && strcmp(key, "transport") == 0) {
        row.editable = false;
    }
    formatValueText_(row);
    return true;
}

bool ConfigMenuModel::setRowValueFromText_(Row& row, const char* value) const
{
    if (!value) value = "";

    switch (row.type) {
        case ConfigMenuValueType::Bool: {
            bool b = false;
            if (!parseBoolText_(value, b)) return false;
            row.boolCur = b;
            return true;
        }
        case ConfigMenuValueType::Int:
            return parseIntText_(value, row.hexDisplay, row.intCur);
        case ConfigMenuValueType::Float: {
            float v = 0.0f;
            if (!parseFloatText_(value, v)) return false;
            row.floatCur = v;
            return true;
        }
        case ConfigMenuValueType::Text:
            copyStr_(row.textCur, sizeof(row.textCur), value);
            return true;
        default:
            return false;
    }
}

bool ConfigMenuModel::setText(uint8_t rowOnPage, const char* value)
{
    if (mode_ != ConfigMenuMode::Edit) return false;
    if (rowOnPage >= RowsPerPage) return false;

    Row row{};
    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);
    if (!configRowAt_(currentModule_, idx, row)) return false;
    if (!row.editable) return false;
    if (!setRowValueFromText_(row, value)) return false;

    return applySingleRow_(row);
}

bool ConfigMenuModel::toggleSwitch(uint8_t rowOnPage)
{
    if (mode_ != ConfigMenuMode::Edit) return false;
    if (rowOnPage >= RowsPerPage) return false;

    Row row{};
    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);
    if (!configRowAt_(currentModule_, idx, row)) return false;
    if (!row.editable) return false;
    if (row.type != ConfigMenuValueType::Bool) return false;
    row.boolCur = !row.boolCur;
    return applySingleRow_(row);
}

bool ConfigMenuModel::cycleSelect(uint8_t rowOnPage, int8_t direction)
{
    if (mode_ != ConfigMenuMode::Edit) return false;
    if (rowOnPage >= RowsPerPage) return false;

    Row row{};
    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);
    if (!configRowAt_(currentModule_, idx, row)) return false;
    if (!row.editable) return false;
    if (row.widget != ConfigMenuWidget::Select || row.optionCount == 0 || !row.optionsCsv) return false;

    uint8_t cur = 0;
    if (!csvOptionIndex_(row.optionsCsv, row.value, cur)) cur = 0;

    int16_t next = (int16_t)cur + direction;
    while (next < 0) next += row.optionCount;
    while (next >= row.optionCount) next -= row.optionCount;

    char nextValue[48]{};
    if (!csvOptionAt_(row.optionsCsv, (uint8_t)next, nextValue, sizeof(nextValue))) return false;
    if (!setRowValueFromText_(row, nextValue)) return false;
    return applySingleRow_(row);
}

bool ConfigMenuModel::setSlider(uint8_t rowOnPage, float value)
{
    if (mode_ != ConfigMenuMode::Edit) return false;
    if (rowOnPage >= RowsPerPage) return false;

    Row row{};
    const uint8_t idx = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage + rowOnPage);
    if (!configRowAt_(currentModule_, idx, row)) return false;
    if (!row.editable) return false;
    if (row.widget != ConfigMenuWidget::Slider) return false;
    if (row.type != ConfigMenuValueType::Int && row.type != ConfigMenuValueType::Float) return false;

    float v = value;
    if (v < row.sliderMin) v = row.sliderMin;
    if (v > row.sliderMax) v = row.sliderMax;
    if (row.sliderStep > 0.0f) {
        const float k = roundf((v - row.sliderMin) / row.sliderStep);
        v = row.sliderMin + (k * row.sliderStep);
    }

    if (row.type == ConfigMenuValueType::Int) row.intCur = (int32_t)lroundf(v);
    else row.floatCur = v;
    return applySingleRow_(row);
}

bool ConfigMenuModel::validate(char* ack, size_t ackLen)
{
    if (ack && ackLen > 0) snprintf(ack, ackLen, "{\"ok\":true,\"applied\":0}");
    return true;
}

void ConfigMenuModel::buildView(ConfigMenuView& out) const
{
    out = ConfigMenuView{};

    buildBreadcrumb_(out.breadcrumb, sizeof(out.breadcrumb));
    out.pageIndex = pageIndex_;
    out.pageCount = 1;
    out.canHome = true;
    out.canBack = (mode_ == ConfigMenuMode::Edit) || !isHome();
    out.canValidate = false;
    out.isHome = (mode_ == ConfigMenuMode::Browse && isHome());
    out.mode = mode_;

    if (mode_ == ConfigMenuMode::Browse) buildHomeView_(out);
    else buildModuleView_(out);
}

void ConfigMenuModel::buildHomeView_(ConfigMenuView& out) const
{
    // One branch listing and one registered-module listing per page render.
    // Previously branchRowAt_ repeated enumeration, sorting and heap
    // allocations for every visible row (as many as six times per render),
    // plus a complete JSON export for every prospective leaf.
    std::unique_ptr<BranchPath[]> paths(new (std::nothrow) BranchPath[MaxRows]{});
    if (!paths) return;
    const uint8_t count = collectBranchPaths_(currentModule_, paths.get());
    out.pageCount = count == 0 ? 1 :
        (uint8_t)((count + RowsPerPage - 1U) / RowsPerPage);
    if (!count || !cfgSvc_ || !cfgSvc_->listModules) return;

    std::unique_ptr<const char*[]> modules(new (std::nothrow) const char*[MaxModules]{});
    if (!modules) return;
    const size_t moduleCount = std::min(
        cfgSvc_->listModules(cfgSvc_->ctx, modules.get(), MaxModules), MaxModules);

    const uint8_t first = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage);
    uint8_t visible = 0;
    for (uint8_t i = 0; i < RowsPerPage; ++i) {
        const uint8_t idx = (uint8_t)(first + i);
        if (idx >= count) break;

        const char* selected = paths[idx].path;
        if (!selected || !selected[0]) break;
        const char* slash = strrchr(selected, '/');
        const char* child = slash ? slash + 1U : selected;

        char label[28]{};
        if (!decorateBranchLabel_(selected, child, label, sizeof(label)))
            copyStr_(label, sizeof(label), child);

        const bool virtualBranch = HmiConfigPaths::isVirtualBranch(selected);
        bool hasChildren = virtualBranch &&
                           HmiConfigPaths::virtualChildCount(selected) != 0U;
        bool hasModule = false;
        char store[PathCapacity]{};
        const bool storeReady = !virtualBranch &&
                                HmiConfigPaths::toStore(selected, store, sizeof(store));

        for (size_t j = 0; j < moduleCount; ++j) {
            const char* module = modules[j];
            if (!module || !module[0]) continue;
            if (storeReady && !hasModule && strcmp(module, store) == 0)
                hasModule = true;
            if (!virtualBranch && !hasChildren) {
                char display[PathCapacity]{};
                if (HmiConfigPaths::toDisplay(module, display, sizeof(display)) &&
                    startsWithBranch_(display, selected))
                    hasChildren = true;
            }
            if (hasModule && hasChildren) break;
        }

        ConfigMenuRowView& vr = out.rows[i];
        vr.visible = true;
        vr.valueVisible = false;
        vr.editable = hasModule;
        vr.canEnter = hasChildren;
        vr.canEdit = hasModule;
        vr.widget = ConfigMenuWidget::Text;
        vr.editType = 0U;
        copyStr_(vr.key, sizeof(vr.key), selected);
        if (hasChildren)
            snprintf(vr.label, sizeof(vr.label), "%.*s/",
                     (int)(sizeof(vr.label) - 2U), label);
        else copyStr_(vr.label, sizeof(vr.label), label);
        vr.value[0] = '\0';
        ++visible;
    }
    out.rowCountOnPage = visible;
}

void ConfigMenuModel::buildModuleView_(ConfigMenuView& out) const
{
    if (!cfgSvc_ || !cfgSvc_->toJsonModule || currentModule_[0] == '\0') return;

    char* jsonBuf = (char*)malloc(Limits::Mqtt::Buffers::StateCfg);
    if (!jsonBuf) return;
    jsonBuf[0] = '\0';

    bool truncated = false;
    char store[PathCapacity]{};
    if (!HmiConfigPaths::toStore(currentModule_, store, sizeof(store))) {
        free(jsonBuf);
        return ;
    }
    const bool ok = cfgSvc_->toJsonModule(cfgSvc_->ctx,
                                          store,
                                          jsonBuf,
                                          Limits::Mqtt::Buffers::StateCfg,
                                          &truncated);
    if (!ok || truncated) {
        free(jsonBuf);
        return;
    }

    DynamicJsonDocument doc(kMenuJsonDocCapacity);
    const DeserializationError err = deserializeJson(doc, jsonBuf);
    free(jsonBuf);
    if (err || !doc.is<JsonObjectConst>()) return;

    const uint8_t first = (uint8_t)((uint16_t)pageIndex_ * RowsPerPage);
    uint8_t total = 0;
    uint8_t visible = 0;
    JsonObjectConst obj = doc.as<JsonObjectConst>();
    for (JsonPairConst kv : obj) {
        if (total >= MaxRows) break;

        Row row{};
        if (!fillRowFromJson_(store, kv.key().c_str(), kv.value(), row)) continue;

        if (total >= first && visible < RowsPerPage) {
            ConfigMenuRowView& vr = out.rows[visible];
            vr.visible = true;
            vr.valueVisible = true;
            vr.editable = row.editable;
            vr.dirty = false;
            vr.canEnter = false;
            vr.canEdit = false;
            vr.widget = row.widget;
            vr.editType = editTypeFromValueType_(row.type);
            copyStr_(vr.key, sizeof(vr.key), row.key);
            copyStr_(vr.label, sizeof(vr.label), row.label);
            copyStr_(vr.value, sizeof(vr.value), row.value);
            ++visible;
        }
        ++total;
    }

    out.pageCount = total == 0 ? 1 : (uint8_t)((total + RowsPerPage - 1U) / RowsPerPage);
    out.rowCountOnPage = visible;
}

bool ConfigMenuModel::applySingleRow_(const Row& row) const
{
    if (!cfgSvc_ || !cfgSvc_->applyJson) return false;
    if (row.module[0] == '\0' || row.key[0] == '\0') return false;

    char value[112]{};
    switch (row.type) {
        case ConfigMenuValueType::Bool:
            copyStr_(value, sizeof(value), row.boolCur ? "true" : "false");
            break;
        case ConfigMenuValueType::Int:
            snprintf(value, sizeof(value), "%ld", (long)row.intCur);
            break;
        case ConfigMenuValueType::Float:
            snprintf(value, sizeof(value), "%.6g", (double)row.floatCur);
            break;
        case ConfigMenuValueType::Text: {
            char escaped[96]{};
            if (!jsonEscape_(escaped, sizeof(escaped), row.textCur)) return false;
            const int n = snprintf(value, sizeof(value), "\"%s\"", escaped);
            if (n <= 0 || (size_t)n >= sizeof(value)) return false;
            break;
        }
        default:
            return false;
    }

    char payload[256]{};
    const int n = snprintf(payload,
                           sizeof(payload),
                           "{\"%s\":{\"%s\":%s}}",
                           row.module,
                           row.key,
                           value);
    if (n <= 0 || (size_t)n >= sizeof(payload)) return false;
    return cfgSvc_->applyJson(cfgSvc_->ctx, payload);
}

void ConfigMenuModel::formatValueText_(Row& row) const
{
    switch (row.type) {
        case ConfigMenuValueType::Bool:
            copyStr_(row.value, sizeof(row.value), row.boolCur ? "ON" : "OFF");
            break;
        case ConfigMenuValueType::Int:
            if (row.hexDisplay) formatHexInt_(row.value, sizeof(row.value), row.intCur);
            else snprintf(row.value, sizeof(row.value), "%ld", (long)row.intCur);
            break;
        case ConfigMenuValueType::Float:
            snprintf(row.value, sizeof(row.value), "%.3f", (double)row.floatCur);
            trimFloat_(row.value);
            break;
        case ConfigMenuValueType::Text:
            copyStr_(row.value, sizeof(row.value), row.textCur);
            break;
        default:
            row.value[0] = '\0';
            break;
    }
}

const ConfigMenuHint* ConfigMenuModel::findHint_(const char* module, const char* key) const
{
    if (!hints_ || hintCount_ == 0 || !key) return nullptr;
    for (uint8_t i = 0; i < hintCount_; ++i) {
        const ConfigMenuHint& h = hints_[i];
        if (!h.key || strcmp(h.key, key) != 0) continue;
        if (h.module && module && strcmp(h.module, module) != 0) continue;
        if (h.module && !module) continue;
        return &h;
    }
    return nullptr;
}

void ConfigMenuModel::applyHints_(Row& row) const
{
    const ConfigMenuHint* hint = findHint_(row.module, row.key);
    if (!hint) return;

    row.widget = hint->constraints.widget;
    row.editable = hint->constraints.editable;

    if (row.widget == ConfigMenuWidget::Select) {
        row.optionsCsv = hint->constraints.optionsCsv;
        row.optionCount = countCsvOptions_(row.optionsCsv);
        if (row.optionCount == 0) {
            row.optionsCsv = nullptr;
            row.widget = ConfigMenuWidget::Text;
        }
    }

    if (row.widget == ConfigMenuWidget::Slider &&
        (row.type == ConfigMenuValueType::Int || row.type == ConfigMenuValueType::Float)) {
        if (hint->constraints.maxValue > hint->constraints.minValue) {
            row.sliderMin = hint->constraints.minValue;
            row.sliderMax = hint->constraints.maxValue;
            row.sliderStep = hint->constraints.step > 0.0f ? hint->constraints.step : 1.0f;
        } else {
            row.widget = ConfigMenuWidget::Text;
        }
    }
}

bool ConfigMenuModel::appendText_(char* out, size_t outLen, size_t& pos, const char* text) const
{
    if (!out || outLen == 0 || !text) return false;
    const int n = snprintf(out + pos, outLen - pos, "%s", text);
    if (n <= 0) return false;
    pos += (size_t)n;
    if (pos >= outLen) {
        out[outLen - 1] = '\0';
        return false;
    }
    return true;
}

void ConfigMenuModel::buildBreadcrumb_(char* out, size_t outLen) const
{
    if (!out || outLen == 0) return;
    out[0] = '\0';
    size_t pos = 0;

    if (!appendText_(out, outLen, pos, "config")) return;
    if (isHome()) return;
    if (!appendText_(out, outLen, pos, " > ")) return;

    const char* p = currentModule_;
    while (*p != '\0') {
        if (*p == '/') {
            if (!appendText_(out, outLen, pos, " > ")) return;
            ++p;
            continue;
        }
        char c[2]{*p, '\0'};
        if (!appendText_(out, outLen, pos, c)) return;
        ++p;
    }

    if (mode_ == ConfigMenuMode::Edit) {
        (void)appendText_(out, outLen, pos, " [EDIT]");
    }
}
