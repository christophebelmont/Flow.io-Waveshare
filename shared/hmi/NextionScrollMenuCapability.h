#pragma once

#include <cstring>

// The old and new 800x480 TFTs both report 7.0.0. A model/version
// match alone cannot establish that the scrollbar component exists.
class NextionScrollMenuCapability {
public:
    void reset() { checked_ = false; supported_ = false; }

    template <typename Query>
    bool detect(bool candidate, Query query)
    {
        if (!candidate) return false;
        if (!checked_) {
            supported_ = query();
            checked_ = true;
        }
        return supported_;
    }

    static bool isCandidate(const char* version, const char* model)
    {
        return version && model && std::strcmp(version, "7.0.0") == 0 &&
            (std::strncmp(model, "NX8048P050", 10U) == 0 ||
             std::strncmp(model, "NX8048P070", 10U) == 0);
    }

private:
    bool checked_ = false;
    bool supported_ = false;
};
