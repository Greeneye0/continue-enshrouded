#pragma once
#include <cstdint>

namespace error_recovery {
// Paired live native-state/screenshot evidence after the authorized dedicated
// restart: kinds17 and4 have now each been paired with a live screenshot saying
// "Lost connection to the server." and OK mask128. Kind4 was observed during
// the 2026-10-29 multi-altar baseline shutdown; do not generalize to other errors.
constexpr uint8_t kConnectionLost = 17;
constexpr uint8_t kConnectionClosed = 4;
inline bool IsConnectionLost(uint8_t kind) {
    return kind == kConnectionLost || kind == kConnectionClosed;
}
constexpr uint8_t kOkResponse = 7;
constexpr uint64_t kFreshMs = 1000;
constexpr uint64_t kRequestMs = 2000;
constexpr const char* kResponseSignature =
    "48 8B 41 10 80 B8 81 06 00 00 00 75 07 C6 80 81 06 00 00 01 88 90 80 06 00 00 C3";
constexpr const char* kDrawSignature =
    "48 8B C4 55 56 48 8D A8 48 F9 FF FF 48 81 EC A8 07 00 00 80 B9 50 05 00 00 00 48 8B F1";

struct Snapshot {
    bool known{}, visible{};
    uint8_t kind{};
    uint16_t responses{};
    bool responsePending{};
};

inline bool CanDismiss(const Snapshot& s) {
    return s.known && s.visible && IsConnectionLost(s.kind) &&
           (s.responses & (1u << kOkResponse)) && !s.responsePending;
}

// All access occurs on the native UI thread. A request is consumed only by a
// fresh error-window draw, with that frame's context and error checked again.
class Controller {
public:
    enum Result : uint32_t { None, Queued, Submitted, Expired, Changed, Failed };
    using Submit = bool (*)(void*);

    bool Fresh(uint64_t now) const {
        return snapshot_.known && frameTick_ && now >= frameTick_ && now - frameTick_ < kFreshMs;
    }
    int Request(uint64_t now, bool available) {
        if (!available) return -4;
        if (!Fresh(now)) return -5;
        if (attempted_ && snapshot_.visible && IsConnectionLost(snapshot_.kind))
            return result_ == Submitted ? 1 : -7;
        if (!CanDismiss(snapshot_)) return -6;
        Expire(now);
        if (!queued_) {
            requestTick_ = now;
            requestKind_ = snapshot_.kind;
            queued_ = true;
            result_ = Queued;
        }
        return 1;
    }
    void Expire(uint64_t now) {
        if (queued_ && (now < requestTick_ || now - requestTick_ >= kRequestMs)) {
            queued_ = false;
            result_ = Expired;
        }
    }
    void Frame(const Snapshot& current, uint64_t now, void* context, Submit submit) {
        const bool changedKind = current.known && snapshot_.known && current.kind != snapshot_.kind;
        snapshot_ = current;
        frameTick_ = now;
        if (current.known && (!current.visible || !IsConnectionLost(current.kind) || changedKind))
            attempted_ = false;
        Expire(now);
        if (!queued_) return;
        queued_ = false;
        if (!CanDismiss(current) || current.kind != requestKind_) {
            result_ = Changed;
            return;
        }
        // Claim the attempt before the native call. An exception or uncertain
        // result must never cause another submission for this visible error.
        attempted_ = true;
        result_ = Failed;
        if (submit && submit(context)) result_ = Submitted;
    }
    const Snapshot& snapshot() const { return snapshot_; }
    bool queued() const { return queued_; }
    Result result() const { return result_; }
    uint64_t requestTick() const { return requestTick_; }
    bool attempted() const { return attempted_; }
    void Cancel() { if(queued_){queued_=false;result_=Changed;} }
private:
    Snapshot snapshot_{};
    uint64_t frameTick_{}, requestTick_{};
    bool queued_{}, attempted_{};
    uint8_t requestKind_{};
    Result result_{None};
};
} // namespace error_recovery
