// Native error acknowledgment, only for ConnectionLost with an enabled OK
// response. No mouse, keyboard, focus, player UI command, or direct state writes.
#include <windows.h>
#include <mutex>
#include "error_window.h"
#include "error_recovery.h"
#include "resume_recovery.h"
#include "layout_table.h"
#include "scan.h"
#include "log.h"
#include "common/greeneye.h"

namespace error_window {
namespace {
using cont_layout::C; // offsets from the game's own code (layout_table.cpp)
using Draw = void (*)(void* error);
using Respond = void (*)(void* uiBundle, uint8_t response);
Draw g_original{};
Respond g_respond{};
void** g_bundleSlot{};
bool g_enabled{true};
error_recovery::Controller g_control;
resume_recovery::Controller g_resume;
// The bridge pump and error/menu draw callbacks are not guaranteed to run on
// the same native thread. Protect the observation and request as one operation;
// in particular, sample the request clock only after taking this lock.
std::recursive_mutex g_stateMutex;
DWORD g_frameThread{};
void* g_frameBundle{};
void* g_frameError{};
uint64_t g_frameTick{};
unsigned g_diagnosticLines{};
uint64_t g_diagnosticTick{};

void LogState(const char* operation, int result, uint64_t now,
              const error_recovery::Snapshot& current) {
    if (g_diagnosticLines >= 8 ||
        (g_diagnosticTick && now >= g_diagnosticTick && now-g_diagnosticTick < 1000)) return;
    ++g_diagnosticLines;g_diagnosticTick=now;
    const auto& frame=g_resume.snapshot();
    const auto* host=greeneye::Host();
    Log("resume state %s rc=%d generation=%u thread=%lu frameThread=%lu now=%llu frameTick=%llu fresh=%u "
        "frame=%u/%u/%u/%u/%u current=%u/%u/%u/%u/%u frameBundle=%p frameError=%p bundleSlot=%p",
        operation,result,host?host->generation:0,GetCurrentThreadId(),g_frameThread,
        static_cast<unsigned long long>(now),static_cast<unsigned long long>(g_frameTick),unsigned(g_resume.Fresh(now)),
        unsigned(frame.known),unsigned(frame.visible),unsigned(frame.kind),unsigned(frame.responses),unsigned(frame.responsePending),
        unsigned(current.known),unsigned(current.visible),unsigned(current.kind),unsigned(current.responses),unsigned(current.responsePending),
        g_frameBundle,g_frameError,static_cast<void*>(g_bundleSlot));
}

bool Read(void* bundle, void* error, error_recovery::Snapshot* snapshot) {
    __try {
        if (!bundle || !error) return false;
        auto* state = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(bundle) + C.errState);
        if (!state || error != state + C.errDesc) return false;
        auto* desc = static_cast<uint8_t*>(error);
        if (desc[C.errVisible] > 1 || state[C.errPending] > 1) return false;
        snapshot->known = true;
        snapshot->visible = desc[C.errVisible] != 0;
        snapshot->kind = desc[0x0c];
        snapshot->responses = *reinterpret_cast<uint16_t*>(desc + 0x1c);
        snapshot->responsePending = state[C.errPending] != 0;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool Submit(void* bundle) {
    __try {
        if (!g_respond || !bundle) return false;
        g_respond(bundle, error_recovery::kOkResponse);
        auto* state = *reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(bundle) + C.errState);
        return state && state[C.errPending] == 1 && state[C.errResponse] == error_recovery::kOkResponse;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ReadCurrent(error_recovery::Snapshot* snapshot) {
    __try {
        void* bundle=g_bundleSlot?*g_bundleSlot:nullptr;
        if(!bundle)return false;
        auto* state=*reinterpret_cast<uint8_t**>(static_cast<uint8_t*>(bundle)+C.errState);
        return state&&Read(bundle,state+C.errDesc,snapshot);
    } __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}

void ObserveFrame(void* error) {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    error_recovery::Snapshot snapshot{};
    void* bundle = g_bundleSlot ? *g_bundleSlot : nullptr;
    Read(bundle, error, &snapshot);
    const auto now=GetTickCount64();
    g_frameThread=GetCurrentThreadId();g_frameBundle=bundle;g_frameError=error;g_frameTick=now;
    // The two explicit actions cannot submit competing native responses.
    if(g_resume.active())g_resume.ErrorFrame(snapshot,now,bundle,Submit);
    else {
        g_control.Frame(snapshot,now,bundle,Submit);
        g_resume.ErrorFrame(snapshot,now,nullptr,nullptr); // observe; never arms
    }
}

void DrawHook(void* error) {
    greeneye::Lease lease;
    g_original(error);
    if (lease && g_enabled) ObserveFrame(error);
}
} // namespace

bool Init(void** uiBundleSlot) {
    g_bundleSlot = uiBundleSlot;
    auto* draw = C.errorDraw;
    g_respond = reinterpret_cast<Respond>(C.errorRespond);
    if (!C.recovery || !draw || !g_respond || !g_bundleSlot) {
        Log("error recovery: off in this game version");
        return false;
    }
    // mov rax,rsp; push rbp; push rsi; lea rbp,[rax-0x6b8]: 12 bytes,
    // complete position-independent instructions, before the stack allocation.
    g_original = reinterpret_cast<Draw>(InstallHook(draw, reinterpret_cast<void*>(&DrawHook), 12));
    Log("error recovery: %s", g_original ? "native ConnectionLost acknowledgment ready" : "hook unavailable");
    return g_original != nullptr;
}

void SetEnabled(bool enabled) {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    g_enabled=enabled;
    if(!enabled){g_resume.Cancel();g_control.Cancel();}
}

void Status(ContinueControlStatus* status) {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    const uint64_t now = GetTickCount64();
    g_control.Expire(now);
    g_resume.Expire(now);
    const auto& s = g_resume.snapshot();
    error_recovery::Snapshot current{};ReadCurrent(&current);
    if(s.known && (!current.known || s.visible!=current.visible || s.kind!=current.kind ||
       s.responses!=current.responses || s.responsePending!=current.responsePending))
        LogState("status-current-mismatch",-5,now,current);
    status->errorKnown = g_resume.Fresh(now);
    status->errorVisible = status->errorKnown && s.visible;
    status->errorKind = status->errorKnown ? s.kind : 0;
    status->errorResponses = status->errorKnown ? s.responses : 0;
    status->errorResponsePending = status->errorKnown && s.responsePending;
    status->recoveryAvailable = g_enabled && g_original && g_respond;
    status->dismissQueued = g_control.queued();
    status->dismissResult = g_control.result();
    status->dismissRequestTick = g_control.requestTick();
    status->queued=g_resume.active();
    status->requestTick=g_resume.requestTick();
    if(g_resume.recovery()&&g_resume.requestTick()>=g_control.requestTick()) {
        status->dismissQueued=g_resume.active();
        status->dismissResult=g_resume.result();
        status->dismissRequestTick=g_resume.requestTick();
    }
}

int RequestDismissConnectionLost() {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    g_resume.Expire(GetTickCount64());
    if(g_resume.active())return 1;
    return g_control.Request(GetTickCount64(), g_enabled && g_original && g_respond);
}
int RequestResume(bool currentMenuReady,bool saved) {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    const auto now=GetTickCount64();g_resume.Expire(now);g_control.Expire(now);
    if(g_resume.active())return 1;
    // The bridge runs outside the error draw's UI bundle lifetime. A direct
    // ReadCurrent here can be unknown even on the same thread one frame later.
    // Arming uses the fresh draw/menu observation only; no native response is
    // issued until the next draw revalidates the complete armed snapshot.
    const auto observed=g_resume.snapshot();
    if(g_control.queued()||(g_control.attempted()&&observed.visible&&
       observed.kind==g_control.snapshot().kind))return -7;
    const int result=g_resume.Request(now,g_enabled&&g_original&&g_respond,currentMenuReady,saved);
    if(result<0)LogState("request",result,now,observed);
    return result;
}
bool ConsumeResume(bool saved,bool flowBusy) {
    const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);
    error_recovery::Snapshot current{};ReadCurrent(&current);
    const auto now=GetTickCount64();
    // A clear menu is also the end of a legacy single-dismiss episode. This
    // observation cannot acknowledge anything; a stale legacy queue is canceled.
    if(current.known&&!current.visible)g_control.Frame(current,now,nullptr,nullptr);
    return g_resume.ConsumeMenu(current,now,saved,flowBusy);
}
bool ResumeBusy(){const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);g_resume.Expire(GetTickCount64());return g_resume.active();}
void CancelResume(){const std::lock_guard<std::recursive_mutex> lock(g_stateMutex);g_resume.Cancel();}
} // namespace error_window
