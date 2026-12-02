#pragma once

#ifndef FIRMW
#define FIRMW "unknown"
#endif

namespace FirmwareVersion {

// The product version is stable and remains usable as a compile-time constant.
inline constexpr const char* Core = FIRMW;

// The timestamp changes every build, but lives in one .cpp translation unit
// instead of being injected into every compiler invocation.
extern const char* const BuildRef;
extern const char* const Full;

}  // namespace FirmwareVersion
