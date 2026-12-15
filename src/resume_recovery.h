#pragma once
#include "error_recovery.h"
#include <cstdint>

namespace resume_recovery {
// An explicit Resume owns one bounded attempt. Observations alone never arm it.
constexpr uint64_t kRecoveryMs = 15000;
constexpr uint64_t kMenuRequestMs = 2000;
constexpr uint64_t kMenuQuietMs = 250;

class Controller {
public:
    using Snapshot = error_recovery::Snapshot;
    using Submit = error_recovery::Controller::Submit;
    using Result = error_recovery::Controller::Result;

    bool Fresh(uint64_t now) const {
        return snapshot_.known && frameTick_ && now >= frameTick_ && now-frameTick_ < error_recovery::kFreshMs;
    }
    int Request(uint64_t now, bool acknowledgmentAvailable, bool menuReady,
                bool saved) {
        Expire(now);
        if (active_) return 1; // duplicates neither rearm nor extend the deadline
        if (!saved) return -3;
        if (!Fresh(now)) return -5;
        // The UI bundle is frame-scoped: IPC only arms from a recent observed
        // frame. The next actual error draw must match this entire snapshot
        // before it may submit the first native response.
        const auto current=snapshot_;
        if (current.visible) {
            if (blocked_) return -7;
            if (!acknowledgmentAvailable) return -4;
            if (!error_recovery::CanDismiss(current)) return -6;
        } else if (!menuReady || current.responsePending) {
            return -2; // a recent menu tick alone cannot arm during gameplay
        }
        active_=true; recovery_=current.visible; blocked_=false;
        armedSnapshot_=current;
        requestTick_=now; timeout_=recovery_?kRecoveryMs:kMenuRequestMs;
        attempts_=0; lastKind_=0; hiddenSinceAck_=false; quietTick_=0;
        result_=recovery_?Result::Queued:Result::None;
        return 1;
    }
    void Expire(uint64_t now) {
        if (active_ && (now < requestTick_ || now-requestTick_ >= timeout_)) Abort(Result::Expired);
    }
    void Cancel() { if(active_) Abort(Result::Changed); }
    void ErrorFrame(const Snapshot& current,uint64_t now,void* context,Submit submit) {
        Frame(current,now,false,context,submit);
    }
    // Must be called only from a native main-menu/Play Selection draw callback.
    // It reads current error state but never acknowledges a dialog itself.
    bool ConsumeMenu(const Snapshot& current,uint64_t now,bool saved,bool flowBusy) {
        Frame(current,now,true,nullptr,nullptr);
        if(!active_ || current.visible || current.responsePending) return false;
        if(!saved){Abort(Result::Failed);return false;}
        if(flowBusy) return false;
        // A sequence that started with17 must finish its known secondary4.
        // A transient clear menu between the two errors is not completion.
        if(recovery_ && attempts_==1) return false;
        if(recovery_ && (!quietTick_ || now<quietTick_ || now-quietTick_<kMenuQuietMs)) return false;
        active_=false; // claim consumption before the native Continue call
        return true;
    }
    bool active() const { return active_; }
    bool recovery() const { return recovery_; }
    uint64_t requestTick() const { return requestTick_; }
    Result result() const { return result_; }
    const Snapshot& snapshot() const { return snapshot_; }
    unsigned attempts() const { return (attempts_&1?1u:0u)+(attempts_&2?1u:0u); }
private:
    static bool Same(const Snapshot&a,const Snapshot&b) {
        return a.known==b.known && a.visible==b.visible && a.kind==b.kind &&
               a.responses==b.responses && a.responsePending==b.responsePending;
    }
    void Abort(Result result) { active_=false; blocked_=true; result_=result; }
    void Frame(const Snapshot& current,uint64_t now,bool menu,void* context,Submit submit) {
        const bool backwards=frameTick_ && now<frameTick_;
        snapshot_=current;frameTick_=now;
        Expire(now);
        if(backwards && active_) Abort(Result::Expired);
        if(!active_) {
            // A separately observed clear menu ends an aborted error episode.
            if(menu && current.known && !current.visible && !current.responsePending) blocked_=false;
            return;
        }
        if(!current.known){Abort(Result::Changed);return;}
        if(recovery_ && !attempts_ && !Same(armedSnapshot_,current)) {
            Abort(Result::Changed);return;
        }
        if(!current.visible) {
            if(recovery_&&!attempts_){Abort(Result::Changed);return;}
            if(attempts_) hiddenSinceAck_=true;
            if(current.responsePending) {
                quietTick_=0;
                if(!attempts_) Abort(Result::Changed);
                return;
            }
            if(!quietTick_) quietTick_=now;
            return;
        }
        quietTick_=0;
        if(!recovery_ || !error_recovery::IsConnectionLost(current.kind) ||
           !(current.responses&(1u<<error_recovery::kOkResponse))) {
            Abort(Result::Changed);return;
        }
        const unsigned bit=current.kind==error_recovery::kConnectionLost?1u:2u;
        if((attempts_&bit)&&hiddenSinceAck_){Abort(Result::Changed);return;}
        if(current.responsePending) {
            // A pending response is only expected after this attempt submitted it.
            if(!(attempts_&bit)) Abort(Result::Changed);
            return;
        }
        if(attempts_&bit) {
            return; // never submit the same kind again while it remains visible
        }
        if(attempts_ && !(lastKind_==error_recovery::kConnectionLost &&
                          current.kind==error_recovery::kConnectionClosed)) {
            Abort(Result::Changed);return;
        }
        if(menu) return; // acknowledgment belongs to a fresh error draw callback
        attempts_|=bit;lastKind_=current.kind;hiddenSinceAck_=false;
        result_=Result::Failed; // claim before submission; uncertain calls cannot retry
        if(!submit || !submit(context)){Abort(Result::Failed);return;}
        result_=Result::Submitted;
    }
    Snapshot snapshot_{},armedSnapshot_{};
    uint64_t frameTick_{},requestTick_{},quietTick_{},timeout_{};
    unsigned attempts_{};
    uint8_t lastKind_{};
    bool active_{},recovery_{},blocked_{},hiddenSinceAck_{};
    Result result_{Result::None};
};
} // namespace resume_recovery
