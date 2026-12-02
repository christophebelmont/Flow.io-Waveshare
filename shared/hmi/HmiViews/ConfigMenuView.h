#pragma once
/**
 * @file ConfigMenuView.h
 * @brief Canonical HMI configuration view data, parameterized per controller.
 *
 * The ESP32-S3 uses 64-byte row keys, the classic ESP32 28-byte row keys.
 * The layout and row count otherwise remain unchanged. This structure is
 * internal to each device; the UDP v7 representation remains fixed in
 * HmiWireTypes.h and is explicitly serialized by HmiUdpProtocol.cpp.
 */
#include <stddef.h>
#include <stdint.h>

enum class ConfigMenuWidget : uint8_t {
    Text = 0,
    Switch = 1,
    Select = 2,
    Slider = 3
};

enum class ConfigMenuValueType : uint8_t {
    Unknown = 0,
    Bool = 1,
    Int = 2,
    Float = 3,
    Text = 4
};

enum class ConfigMenuMode : uint8_t {
    Browse = 0,
    Edit = 1
};

struct ConfigMenuConstraints {
    ConfigMenuWidget widget = ConfigMenuWidget::Text;
    bool editable = true;
    float minValue = 0.0f;
    float maxValue = 100.0f;
    float step = 1.0f;
    const char* optionsCsv = nullptr; // "auto|manual|winter"
};

struct ConfigMenuHint {
    const char* module = nullptr; // exact module name (ex: "poollogic"), nullptr for wildcard
    const char* key = nullptr;    // exact key name
    ConfigMenuConstraints constraints{};
};

template <size_t KeyCapacity>
struct ConfigMenuRowViewTemplate {
    bool visible = false;
    bool valueVisible = false;
    bool editable = false;
    bool dirty = false;
    bool canEnter = false;
    bool canEdit = false;
    ConfigMenuWidget widget = ConfigMenuWidget::Text;
    uint8_t editType = 0; // 0=text, 1=int, 2=float, 3=bool
    char key[KeyCapacity]{};
    char label[28]{};
    char value[40]{};
};

template <size_t KeyCapacity>
struct ConfigMenuViewTemplate {
    char breadcrumb[96]{};
    uint32_t contextRef = 0U;
    uint8_t pageIndex = 0;
    uint8_t pageCount = 1;
    uint8_t rowCountOnPage = 0;
    ConfigMenuMode mode = ConfigMenuMode::Browse;
    ConfigMenuRowViewTemplate<KeyCapacity> rows[6]{};

    bool canHome = true;
    bool canBack = false;
    bool canValidate = false;
    bool isHome = true;
};

