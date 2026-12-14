#pragma once
/**
 * @file ConfigMenuModel.h
 * @brief UI-agnostic configuration menu model with pagination and typed fields.
 */

#include <stddef.h>
#include <stdint.h>

#include <ArduinoJson.h>

#include "Core/SystemLimits.h"
#include "Core/Services/IConfig.h"

// Shared view definitions with 64-byte key capacity on this target.
#include "../../../shared/hmi/HmiViews/ConfigMenuView.h"
using ConfigMenuRowView = ConfigMenuRowViewTemplate<64>;
using ConfigMenuView = ConfigMenuViewTemplate<64>;
static_assert(sizeof(((ConfigMenuRowView*)nullptr)->key) == 64, "ConfigMenu key capacity changed");

class ConfigMenuModel {
public:
    static constexpr uint8_t RowsPerPage = 6;
    static constexpr uint8_t MaxRows = 64; // supports the 32 analog inputs on a paged view
    static constexpr size_t MaxModules = Limits::Config::Capacity::ModuleListMax;

    bool begin(const ConfigStoreService* cfgSvc);
    void setHints(const ConfigMenuHint* hints, uint8_t count);

    bool home();
    bool back();
    bool openModule(const char* module);
    bool refreshCurrent();
    bool enterRow(uint8_t rowOnPage);
    bool editRow(uint8_t rowOnPage);

    bool nextPage();
    bool prevPage();

    bool setText(uint8_t rowOnPage, const char* value);
    bool toggleSwitch(uint8_t rowOnPage);
    bool cycleSelect(uint8_t rowOnPage, int8_t direction = 1);
    bool setSlider(uint8_t rowOnPage, float value);

    bool validate(char* ack, size_t ackLen);
    void buildView(ConfigMenuView& out) const;

    bool isHome() const { return currentModule_[0] == '\0'; }
    bool isEditing() const { return mode_ == ConfigMenuMode::Edit; }
    ConfigMenuMode mode() const { return mode_; }
    const char* currentModule() const { return currentModule_; }
    uint8_t pageIndex() const { return pageIndex_; }
    uint8_t pageCount() const;
    void invalidatePageCount() { cachedPageCount_ = 0; }

private:
    struct Row {
        bool editable = false;
        bool hexDisplay = false;
        ConfigMenuWidget widget = ConfigMenuWidget::Text;
        ConfigMenuValueType type = ConfigMenuValueType::Unknown;

        char module[28]{};
        char key[28]{};
        char label[28]{};
        char value[40]{};

        bool boolCur = false;

        int32_t intCur = 0;

        float floatCur = 0.0f;

        char textCur[40]{};

        float sliderMin = 0.0f;
        float sliderMax = 100.0f;
        float sliderStep = 1.0f;

        uint8_t optionCount = 0;
        const char* optionsCsv = nullptr;
    };

    const ConfigStoreService* cfgSvc_ = nullptr;
    const ConfigMenuHint* hints_ = nullptr;
    uint8_t hintCount_ = 0;

    ConfigMenuMode mode_ = ConfigMenuMode::Browse;
    uint8_t pageIndex_ = 0;
    mutable uint8_t cachedPageCount_ = 0;
    uint8_t editReturnPageIndex_ = 0;

    static constexpr size_t PathCapacity = 64;
    struct BranchPath { char path[PathCapacity]{}; };
    char currentModule_[PathCapacity]{};
    char previousModule_[PathCapacity]{};

    size_t listSortedModules_(const char** modules, size_t max) const;
    uint8_t currentRowCount_() const;
    uint8_t branchRowCount_(const char* branch) const;
    uint8_t collectBranchPaths_(const char* branch, BranchPath* paths) const;
    // Refuse a stale tap if changing a mode or assignment moved the field.
    mutable char shownFields_[RowsPerPage][56]{};
    uint8_t collectModuleRows_(const char* module, ConfigMenuView* view, uint8_t index, Row* selected) const;
    uint8_t moduleRowCount_(const char* module) const;
    bool branchRowAt_(const char* branch,
                      uint8_t index,
                      char* fullPath,
                      size_t fullPathLen,
                      char* label,
                      size_t labelLen,
                      bool& hasChildren,
                      bool& hasModule) const;
    bool decorateBranchLabel_(const char* fullPath, const char* child, char* out, size_t outLen) const;
    bool readModuleNameField_(const char* modulePath, const char* key, char* out, size_t outLen) const;
    const char* poolDeviceDisplayNameByRef_(const char* ref) const;
    bool moduleExists_(const char* module) const;
    bool moduleHasChildren_(const char* module) const;
    bool configRowAt_(const char* module, uint8_t index, Row& out) const;
    bool fillRowFromJson_(const char* module, const char* key, JsonVariantConst value, Row& row) const;
    bool applySingleRow_(const Row& row) const;
    bool setRowValueFromText_(Row& row, const char* value) const;
    void buildHomeView_(ConfigMenuView& out) const;
    void buildModuleView_(ConfigMenuView& out) const;
    void formatValueText_(Row& row) const;
    void applyHints_(Row& row) const;
    const ConfigMenuHint* findHint_(const char* module, const char* key) const;
    void buildBreadcrumb_(char* out, size_t outLen) const;
    bool appendText_(char* out, size_t outLen, size_t& pos, const char* text) const;
};
