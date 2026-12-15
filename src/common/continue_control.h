#pragma once
#include <cstdint>
// Local development bridge ABI. No saved credentials or server identifiers cross it.
struct ContinueControlStatus {
    uint32_t size=sizeof(ContinueControlStatus);
    uint32_t menuReady{},savedGame{},busy{},queued{},reserved{};
    uint64_t requestTick{};
    uint32_t errorKnown{},errorVisible{},errorKind{},errorResponses{};
    uint32_t errorResponsePending{},recoveryAvailable{},dismissQueued{},dismissResult{};
    uint64_t dismissRequestTick{};
};
using ContinueControlFn=int (*)(uint32_t action,ContinueControlStatus* status);
