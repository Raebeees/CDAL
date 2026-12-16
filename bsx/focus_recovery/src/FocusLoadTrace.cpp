// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Experimental automatic recovery for an observed native load reset. No save changes or retries.
#ifndef CDAL_SHARED
#error "Focus recovery requires CDAL_SHARED so Feature::require uses the initialized CDAL runtime"
#endif

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <bsx/bsx.h>
#include <bsx/ui.h>
#include <bsx/world.h>
#include <cdal/cdal.hpp>
#include <cdal/hooks.hpp>
#include <cdal/ids.hpp>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include "trial.hpp"
#include "focus_ready.hpp"
#include "cutscene_handle.hpp"

namespace focus {

using P = std::uintptr_t;
using B = std::uint8_t;
using W = std::uint16_t;
constexpr char owner[] = "Focus Load Trace";
const bsx_interface* host{};
const bsx_overlay_ui_service_v1* ui{};
Q panel{}, label{}, enableButton{}, cancelButton{};
std::atomic<bool> running{}, watch{};
std::atomic<Q> calls{};
std::atomic<U> target{};
std::atomic<bool> fault{};
std::mutex guard;
Trial trial;
Q tickTime{}, epoch{};
bool automatic=true;
Sample last{};
cdal::hooks::FunctionHook<void(*)(P,float)> update;
cdal::hooks::MidHook request, queuedSave;
bool titleObserver{};
bsx::focus_ready::Signal* bridge{};
bsx::cutscene::Reader cutscene;
std::atomic<U> movieDepth{};
std::atomic<bool> observedBattle{};
P saveLoader{};

template<class... A> void note(const char* fmt, A... args) {
    char text[480]{};
    std::snprintf(text,sizeof(text),fmt,args...);
    host->log(host->self,BSX_LOG_INFO,text);
}
void status(const char* message) {
    note("%s",message);
    if (ui && panel && label) ui->set_text(ui->context,panel,label,message);
}
void stop(const char* message) {
    if (bridge) bridge->clear();
    watch = false; ++epoch; trial = {};
    status(message);
}
struct Layout {
    P localMode{}, effectiveSlot{};
    P world, mgrOff, local, focused, token, key, components, status, row, dead;
    P mgrVT, userVT, childVT, normalVT, stage, phase, blocks, terminal, loaderMgr;
    P definitions, defsVT, roster, rosterVT, transform, syncVT, syncOwner, snapshot;
    P find, release, battle, convert, transfer;
} d{};
// Checked game layout members without independent CDAL offset IDs.
namespace layout {
// SaveGame::LoadSlot_AfterQueueCall contract, read only on the checked layout.
constexpr P saveManager=0x58, saveKey=0xC90;
constexpr P userLink=0x58, primaryLink=0xD0, componentOwner=8, active=0x5E, created=0xC2, live=0xCF;
constexpr P desiredRow=0x228, reply=0x2B8, restart=0x2B9, extra=0x2BA, queuedCount=0x2C8;
constexpr P bucketCount=0x58, defCount=0x5C, buckets=0x68, directory=0x70, bucketSize=256;
constexpr P pairs=8, stride=8, index=4, defKey=4, defRow=8;
constexpr P records=0x18, count=0x20, recordRow=0x24, recordNo=0x28;
constexpr P lockLink=8, flags=0xC, unlockSlot=0x20, trySlot=0x28, type=0x88;
constexpr U noLock=0x40000000;
}
template<class T> T get(P address, T missing = {}) noexcept {
    if (!address) return missing;
    __try { return *reinterpret_cast<const volatile T*>(address); }
    __except(EXCEPTION_EXECUTE_HANDLER) { return missing; }
}
P link(P p, P offset=0) { return p ? get<P>(p+offset) : 0; }
struct Actors {
    P mgr{}, user{}, primary{}, controlled{};
    U key{}, focusedKey{}, row{};
    bool operator==(const Actors&) const = default;
};
U rowOf(P actor) {
    P stat=link(link(actor,d.components),d.status);
    if (!stat || link(stat,layout::componentOwner)!=actor) return UINT32_MAX;
    return get<W>(stat+d.row,UINT16_MAX);
}
Actors actors(P loader=0) {
    Actors a;
    a.mgr=link(link(d.world),d.mgrOff);
    if (!a.mgr || link(a.mgr)!=d.mgrVT || (loader && link(loader,d.loaderMgr)!=a.mgr)) return {};
    a.user=link(a.mgr,layout::userLink);
    a.primary=link(a.mgr,d.local);
    a.controlled=link(a.user,d.focused);
    if (link(a.user)!=d.userVT || link(a.primary)!=d.childVT ||
        (link(a.controlled)!=d.childVT && link(a.controlled)!=d.normalVT) ||
        link(a.user,layout::primaryLink)!=a.primary || link(a.primary,d.token)!=a.user ||
        link(a.controlled,d.token)!=a.user || rowOf(a.primary)!=0) return {};
    a.key=get<U>(a.primary+d.key);
    a.focusedKey=get<U>(a.controlled+d.key);
    a.row=rowOf(a.controlled);
    if (!a.key || !a.focusedKey || a.key==UINT32_MAX || a.focusedKey==UINT32_MAX ||
        (a.primary==a.controlled)!=(a.key==a.focusedKey) || a.row>=UINT16_MAX ||
        link(link(d.world),d.mgrOff)!=a.mgr || link(a.mgr,d.local)!=a.primary ||
        link(a.user,d.focused)!=a.controlled || link(a.mgr,layout::userLink)!=a.user) return {};
    return a;
}
Sample inspect(P loader) {
    auto a=actors(loader);
    return {get<B>(loader+d.stage,255),get<B>(loader+d.phase,255),get<U>(loader+d.blocks,UINT32_MAX),
        a.key,a.focusedKey,a.row,get<W>(loader+layout::desiredRow,UINT16_MAX),
        get<B>(loader+layout::reply,255),get<B>(loader+layout::restart,255),
        get<B>(loader+layout::extra,255),get<U>(loader+layout::queuedCount,UINT32_MAX)};
}
void record(const Sample& s, bool entering) {
    const char* side=entering ? "entry" : "exit";
    if (s == last) return;
    if ((s.stage==stageSave || s.stage==4) && (s.phase>=10 || s.phase<last.phase)) {
        note("slot=%u %s stage=%u phase=0x%02X primary=%u focused=%u row=%u target_row=%u reply=%u restart=%u extra=%u pending=%u requests=%llu",
             trial.slot,side,s.stage,s.phase,s.primary,s.focus,s.row,s.target,s.decision,s.repeat,s.extra,s.pending,
             calls.load()-trial.requests);
    }
    last=s;
    auto normalized=s;
    if (trial.gotSaveRequest && s.stage==4) normalized.stage=stageSave; // native 3 -> 4 selector rewrite
    if (trial.gotSaveRequest) trial.sample(normalized,entering);
}
void onUpdate(P loader,float dt) {
    const bool observe=watch.load() && loader;
    Q serial=0;
    if (observe) {
        std::lock_guard lock(guard);
        serial=epoch;
        if (watch && trial.startupManager && loader!=trial.startupManager)
            stop("Title loader changed. Cleared");
        if (watch) record(inspect(loader),true);
    }
    update.original()(loader,dt);
    if (observe && watch) {
        std::lock_guard lock(guard);
        if (serial==epoch && watch) {
            record(inspect(loader),false);
            tickTime=GetTickCount64();
        }
    }
}
void onRequest(cdal_context& c) {
    if (running) { target=get<U>(c.r8,UINT32_MAX); ++calls; }
}

// A manual title selection can reach the save queue without SAVE_LOAD (PF-161).
// Bind only the pending title request. BSX independently matches the exact
// queued request before SAVE_LOADED. No fabricated events or CoSave writes.
void onQueuedSave(cdal_context& c) {
    if (!running) return;
    std::lock_guard lock(guard);
    if (trial.mode!=Trial::loading || !trial.titleThread) return;
    const P sender=c.rbx;
    if (trial.titleQueued || trial.gotSaveRequest || !sender ||
        GetCurrentThreadId()!=trial.titleThread || calls.load()!=trial.requests ||
        trial.timedOut(GetTickCount64()) || !trial.startupManager ||
        link(sender,layout::saveManager)!=trial.startupManager ||
        get<B>(trial.startupManager+d.phase)!=1)
        return stop("Unmatched manual title queue. Cleared");
    const U number=get<U>(sender+d.effectiveSlot,UINT32_MAX);
    const Q key=get<Q>(sender+layout::saveKey,UINT64_MAX);
    if (!get<B>(sender+d.localMode) || number==UINT32_MAX || key==UINT64_MAX ||
        link(sender,layout::saveManager)!=trial.startupManager ||
        get<U>(sender+d.effectiveSlot,UINT32_MAX)!=number ||
        get<Q>(sender+layout::saveKey,UINT64_MAX)!=key)
        return stop("Manual title queue lacks a stable local slot. Cleared");
    trial.slot=number;
    trial.key=key;
    trial.titleQueued=true;
    note("Manual title queue slot=%u. Waiting for save completion",number);
}

// Map the real definition key to the row before consulting the owned records.
// Request repeats its own native check under its own actor lock.
bool matchesDefinition(Choice choice) {
    if (!choice.definition || !choice.row) return false;
    using namespace layout;
    P info=link(d.definitions);
    if (!info || link(info)!=d.defsVT) return false;
    U n=get<U>(info+bucketCount), entries=get<U>(info+defCount);
    P table=link(info,buckets), defs=link(info,directory);
    if (!table || !defs || !n || n>1000000 || !entries || entries>1000000) return false;
    P bucket=table+(choice.definition%n)*bucketSize;
    U size=get<U>(bucket);
    if (!size || size>(bucketSize-pairs)/stride) return false;
    for (U j=0;j<size;++j) {
        P pair=bucket+pairs+stride*j;
        if (get<U>(pair)!=choice.definition) continue;
        U i=get<U>(pair+layout::index,UINT32_MAX);
        if (i>=entries) return false;
        P value=link(defs,i*sizeof(P));
        return value && get<U>(value+defKey)==choice.definition &&
               get<W>(value+defRow,UINT16_MAX)==choice.row && link(d.definitions)==info;
    }
    return false;
}
struct Record {
    P roster{}, item{}, sync{};
    Q number{};
    bool operator==(const Record&) const = default;
};
Record owned(P actor,Choice choice) {
    using namespace layout;
    P table=link(actor,d.components), roster=link(table,d.roster), sync=link(table,d.transform);
    if (!table || link(roster)!=d.rosterVT || link(roster,componentOwner)!=actor ||
        link(sync)!=d.syncVT || link(sync,d.syncOwner)!=actor) return {};
    U n=get<U>(roster+count);
    P list=link(roster,records);
    if (!list || !n || n>4096) return {};
    Record found;
    for (U i=0;i<n;++i) {
        P rec=link(list,i*sizeof(P));
        if (!rec) return {};
        if (get<W>(rec+recordRow,UINT16_MAX)!=choice.row) continue;
        Q uid=get<Q>(rec+recordNo,UINT64_MAX);
        if (found.item || !uid || uid==UINT64_MAX) return {};
        found={roster,rec,sync,uid};
    }
    if (get<U>(roster+count)!=n || link(roster,records)!=list) return {};
    return found;
}
using Find = void*(*)(P,Q*,U);
using Release = void(*)(Q*);
using Shared = B(*)(P,B);
using Unlock = void(*)(P,B);
using Battle = B(*)(P);
using Convert = void*(*)(const void*,void*);
using Transfer = int*(*)(P,int*,const U*,W,const void*,B,B,const Q*);
struct Capture {
    B source[120]{}; B padding[8]{};
    float position[10]{};
    Record record{};
};
const char* capture(const Actors& a, Capture& c,Choice choice) {
    using namespace layout;
    if (actors()!=a || a.primary!=a.controlled || a.row || !matchesDefinition(choice))
        return "Identity or character definition changed";
    P stat=link(link(a.primary,d.components),d.status);
    if (!stat || get<B>(stat+d.dead,1) || get<W>(a.primary+active)!=16 ||
        !get<B>(a.primary+created) || !get<B>(a.primary+live) || !link(a.primary,type))
        return "Primary actor inactive or dead";
    if (reinterpret_cast<Battle>(d.battle)(a.primary)) return "Battle active";
    c.record=owned(a.primary,choice);
    if (!c.record.item) return "No unique owned character record";
    std::memcpy(c.source,reinterpret_cast<const void*>(c.record.sync+d.snapshot),sizeof c.source);
    return nullptr;
}
// Short read section only. Do not send a request while holding the actor lock.
const char* prepare(const Actors& a,Capture& c,Choice choice) {
    using namespace layout;
    P lock=link(a.primary,lockLink), vt=link(lock);
    P enter=link(vt,trySlot), leave=link(vt,unlockSlot);
    if (!lock || !vt || !enter || !leave) return "Read lock unavailable";
    U state=get<U>(lock+flags,UINT32_MAX);
    if (state==UINT32_MAX) return "Read lock unavailable";
    bool held=(state&noLock)==0;
    if (held && !reinterpret_cast<Shared>(enter)(lock,1)) return "Actor busy";
    const char* result=nullptr;
    __try { result=capture(a,c,choice); }
    __finally { if (held) reinterpret_cast<Unlock>(leave)(lock,1); }
    return result;
}
const char* dispatch(const Actors& a, Q expected, int& code,Choice choice) {
    alignas(32) Capture c{}, second{};
    if (auto reason=prepare(a,c,choice)) return reason;
    if (reinterpret_cast<Convert>(d.convert)(c.source,c.position)!=c.position) return "Position conversion failed";
    for (float f:c.position) if (!std::isfinite(f)) return "Invalid transform";
    if (auto reason=prepare(a,second,choice)) return reason;
    if (second.record!=c.record || std::memcmp(c.source,second.source,sizeof c.source) ||
        actors()!=a || calls.load()!=expected) return "Actor, roster or transform changed";
    const Q context=0;
    const U character=choice.definition;
    // The verified scripted caller passes a pointer to a zero qword as argument eight.
    auto result=reinterpret_cast<Transfer>(d.transfer)(a.primary,&code,&character,UINT16_MAX,c.position,1,0,&context);
    if (result!=&code || code) return "Native request refused";
    return nullptr;
}
const char* scoped(const Actors& a,Q expected,int& code,Choice choice) {
    alignas(16) Q scope[4]{};
    const char* message="Local actor scope missing";
    reinterpret_cast<Find>(d.find)(a.mgr,scope,a.key);
    __try {
        if ((scope[2]&255) && scope[1]==a.primary) message=dispatch(a,expected,code,choice);
    } __finally { reinterpret_cast<Release>(d.release)(scope); }
    return message;
}
const char* guarded(const Actors& a,Q expected,int& code,Choice choice) {
    __try { return scoped(a,expected,code,choice); }
    __except(EXCEPTION_EXECUTE_HANDLER) {
        fault=true;
        return "Native exception. Recovery disabled until restart";
    }
}

void action(Q,Q widget,U,B,float,int,const char*,void*) {
    if (!running) return;
    std::lock_guard lock(guard);
    if (widget==cancelButton) {
        automatic=false;
        if (trial.mode==Trial::sent || trial.mode==Trial::verify)
            status("Automatic recovery off. Previous request already sent");
        else stop("Automatic recovery off for this session");
    } else if (widget==enableButton && !fault) {
        automatic=true;
        status("Automatic recovery on for future save loads");
    }
}
void setupPanel() {
    ui=static_cast<const bsx_overlay_ui_service_v1*>(host->get_service(BSX_OVERLAY_UI_SERVICE_V1));
    if (!ui || ui->api_version<1 || ui->struct_size<sizeof(*ui)) { ui=nullptr; return; }
    if (ui->create_panel(ui->context,owner,"Automatic Character Recovery",&panel)!=BSX_OK || !panel ||
        ui->add_text(ui->context,panel,automatic ? "Automatic recovery on" : "Automatic recovery off",&label)!=BSX_OK ||
        ui->add_button(ui->context,panel,"Enable automatic recovery",action,nullptr,&enableButton)!=BSX_OK ||
        ui->add_button(ui->context,panel,"Disable for this session",action,nullptr,&cancelButton)!=BSX_OK) {
        if (panel) ui->remove_panel(ui->context,panel);
        panel=0; ui=nullptr;
        note("F10 panel unavailable. Set Recovery Enabled=0 in plugin INI to disable");
    } else note("F10 panel ready. Automatic=%u",automatic);
}
bool safeWorld(const bsx_world_player_state_v1& p, U key) {
    return p.world_ready && p.has_character_row && p.character_row==0 &&
        p.controlled_key==key && p.has_controlled_dead && !p.controlled_dead &&
        p.has_cutscene && !p.in_cutscene && !p.in_movie && !p.in_battle;
}
// The Lua world service correctly stays closed until public WORLD_READY.
// Check the same cutscene handle directly inside the matched actor scope.
bool checkScene(const Actors& a) {
    alignas(16) Q scope[4]{};
    Q handle{};
    bool ok=false;
    __try {
        reinterpret_cast<Find>(d.find)(a.mgr,scope,a.key);
        __try {
            if ((scope[2]&255) && scope[1]==a.primary)
                ok=bsx::cutscene::seh_cutscene_handle(cutscene,a.primary,handle);
        } __finally { reinterpret_cast<Release>(d.release)(scope); }
    } __except(EXCEPTION_EXECUTE_HANDLER) { fault=true; return false; }
    return ok && !(handle & 0x1FFFFFFFull);
}
bool privateGuard(const Actors& a) {
    const auto stat=link(link(a.primary,d.components),d.status);
    return !fault && !movieDepth && !observedBattle && stat &&
        link(stat,layout::componentOwner)==a.primary && !get<B>(stat+d.dead,1) &&
        checkScene(a) && actors(saveLoader)==a && !movieDepth && !observedBattle;
}
void frame(Q now,Q sequence=0) {
    std::unique_lock lock(guard);
    if (trial.mode==Trial::idle) return;
    if (trial.timedOut(now)) return stop("Timed out. No retry");
    if (trial.mode==Trial::loaded && bridge && bridge->offered==trial.gen &&
        bridge->armed==trial.gen && trial.ready(trial.gen,stageSave,true,now)) {
        trial.beforePublic=true;
        trial.nextCheck=now;
        note("Private readiness generation=%llu. Checking controlled actor before public WORLD_READY",trial.gen);
    }
    if (trial.mode==Trial::verify && now>=trial.nextCheck) {
        auto a=actors();
        note("Verification primary=%u focused=%u row=%u",a.key,a.focusedKey,a.row);
        const bool ok=a.key==trial.primary && a.focusedKey!=a.key && a.row==trial.desired.row &&
                      calls.load()==trial.requests+1 && target.load()==trial.desired.definition;
        return stop(ok ? (a.row==3 ? "Confirmed Damiane after recovery" : "Confirmed Oongka after recovery")
                       : "Unable to confirm recovery. No retry");
    }
    if (trial.mode!=Trial::settling || now<trial.nextCheck) return;
    if (trial.beforePublic) {
        if (!bridge || bridge->offered!=trial.gen || bridge->armed!=trial.gen)
            return stop("Save readiness changed. Skipped");
        if (!sequence || bridge->fresh_frame!=sequence) return;
    }
    if (calls.load()!=trial.requests || !watch || now-tickTime>500)
        return stop("Another request or stale loader. Skipped");
    auto s=last;
    if (trial.gotSaveRequest && s.stage==4) s.stage=stageSave;
    auto a=actors();
    if (!a.key || a.key!=trial.primary || a.primary!=a.controlled || a.row || !s.kliff() ||
        s.phase!=d.terminal || s.stage!=stageSave || s.blocks)
        return stop("Focus changed or loading. Skipped");
    if (trial.beforePublic) {
        if (!privateGuard(a)) return stop("Unsafe private world state. Skipped");
        if (!trial.canSend(now,calls.load(),s,static_cast<U>(d.terminal),sequence)) return;
        if (bridge->fresh_frame!=sequence || bridge->armed!=trial.gen || bridge->offered!=trial.gen)
            return stop("Readiness changed during checks. Skipped");
    } else {
        const auto world=static_cast<const bsx_world_service_v1*>(host->get_service(BSX_WORLD_SERVICE_V1));
        bsx_world_player_state_v1 p{}; p.struct_size=sizeof(p);
        char reason[160]{};
        if (!world || world->api_version<1 || world->struct_size<sizeof(*world) ||
            world->snapshot_player_state(world->context,&p,reason,sizeof(reason))!=BSX_OK ||
            !safeWorld(p,a.key) || p.controlled_actor!=a.primary) {
            note("World guard key=%u row=%u/%u dead=%u/%u cutscene=%u/%u movie=%u battle=%u/%u %s",
                 p.controlled_key,p.has_character_row,p.character_row,p.has_controlled_dead,p.controlled_dead,
                 p.has_cutscene,p.in_cutscene,p.in_movie,p.has_battle,p.in_battle,reason);
            return stop("Unsafe or unavailable world state. Skipped");
        }
        if (!trial.canSend(now,calls.load(),s,static_cast<U>(d.terminal),p.sequence)) return;
    }
    const auto serial=epoch, expected=trial.requests;
    const auto choice=trial.desired;
    note("Automatic recovery slot=%u target=%s row=%u",trial.slot,choice.name,choice.row);
    watch=false;
    lock.unlock(); // the request can send a nested LOAD_REQUEST
    int code=INT32_MIN;
    const char* result=guarded(a,expected,code,choice);
    lock.lock();
    note("One-shot result=%s code=%d calls=%llu",result ? result : "queued",code,calls.load()-expected);
    if (serial!=epoch) return;
    if (result) return stop(result);
    if (trial.beforePublic) {
        if (calls.load()!=expected+1 || target.load()!=choice.definition || bridge->armed!=trial.gen)
            return stop("Unmatched transfer. No retry");
        bridge->accepted=trial.gen;
    }
    status("One transfer requested. Awaiting world readiness");
}
void event(U which,const void* ptr,void*) {
    if (!running) return;
    const Q now=GetTickCount64();
    if (which==BSX_EVENT_PLUGINS_LOADED) { setupPanel(); return; }
    if (which==BSX_EVENT_FRAME) {
        const auto* e=static_cast<const bsx_frame_event*>(ptr);
        frame(now,e && e->struct_size>=sizeof(*e) ? e->frame : 0); return;
    }
    if (which==BSX_EVENT_MOVIE) { ++movieDepth; return; }
    if (which==BSX_EVENT_MOVIE_AFTER) {
        U count=movieDepth.load();
        while (count && !movieDepth.compare_exchange_weak(count,count-1)) {}
        return;
    }
    if (which==BSX_EVENT_BATTLE_STATE || which==BSX_EVENT_BATTLE_STATE_AFTER) {
        if (which==BSX_EVENT_BATTLE_STATE) {
            const auto* e=static_cast<const bsx_battle_state_event*>(ptr);
            observedBattle=!e || e->struct_size<sizeof(*e) || e->in_battle;
        } else {
            const auto* e=static_cast<const bsx_battle_state_after_event*>(ptr);
            observedBattle=!e || e->struct_size<sizeof(*e) || e->in_battle;
        }
        return;
    }
    if (which==BSX_EVENT_SAVE_LOAD || which==BSX_EVENT_TITLE_SCREEN || which==BSX_EVENT_LOAD_REQUEST) {
        movieDepth=0; observedBattle=false;
    }
    std::lock_guard lock(guard);
    if (which==BSX_EVENT_TITLE_SCREEN) {
        if (trial.mode==Trial::loading && ptr) {
            const auto& e=*static_cast<const bsx_title_screen_event*>(ptr);
            if (e.struct_size>=sizeof e && trial.overlapsTitle(reinterpret_cast<P>(e.root),now,calls.load(),last)) {
                if (trial.titleTicks==1) note("Startup title overlap slot=%u. Tracking pending load",trial.slot);
                if (trial.saveStageTicks==1) note("Title still ticking in save stage slot=%u phase=0x%02X",trial.slot,last.phase);
                return;
            }
        }
        if (trial.mode!=Trial::idle) {
            note("Title cancelled tracking stage=%u phase=0x%02X early_ticks=%u save_ticks=%u observed=%u",
                last.stage,last.phase,trial.titleTicks-trial.saveStageTicks,trial.saveStageTicks,trial.observed);
            stop("Title screen. Cleared");
        }
        return;
    }
    if (!ptr) return;
    if (which==BSX_EVENT_SAVE_LOAD) {
        if (bridge) bridge->clear();
        const auto& e=*static_cast<const bsx_save_load_event*>(ptr);
        if (e.struct_size<sizeof e || (e.flags & BSX_EVENT_FLAG_REPLAYED) || e.argument==UINT32_MAX || !automatic || fault) {
            if (trial.mode!=Trial::idle) stop("Different load. Cleared");
            return;
        }
        ++epoch;
        trial.begin(e.argument,now,e.key,calls.load());
        last={}; tickTime=0;
        watch=false; // No actor samples before the save-stage request.
        status("Checking the loaded character");
        return;
    }
    if (trial.mode==Trial::idle && which==BSX_EVENT_LOAD_REQUEST && titleObserver && automatic && !fault) {
        const auto& e=*static_cast<const bsx_load_request_event*>(ptr);
        if (e.struct_size<sizeof e || !e.manager || e.previous_stage!=2 || e.requested_stage!=6) return;
        ++epoch;
        trial.begin(UINT32_MAX,now,0,calls.load());
        trial.titleThread=GetCurrentThreadId();
        last={}; tickTime=0; watch=false;
        note("Manual title request without SAVE_LOAD. Waiting for the native queue");
    }
    if (trial.mode==Trial::idle) return;
    if (which==BSX_EVENT_LOAD_REQUEST) {
        const auto& e=*static_cast<const bsx_load_request_event*>(ptr);
        if (e.struct_size<sizeof e) return stop("Incomplete load event");
        if (trial.mode==Trial::loading) {
            if (!trial.requestStage(e.requested_stage,e.previous_stage,reinterpret_cast<P>(e.manager),now))
                return stop("Different load sequence. Cleared");
            if (trial.gotSaveRequest) {
                saveLoader=reinterpret_cast<P>(e.manager);
                watch=true;
                if (trial.titleThread) note("Manual title save stage slot=%u",trial.slot);
            }
            return;
        }
        if (trial.mode==Trial::sent && !trial.transferStage && e.requested_stage==stageTransfer) {
            if (trial.beforePublic) {
                if (!saveLoader || reinterpret_cast<P>(e.manager)!=saveLoader ||
                    (e.previous_stage!=stageSave && e.previous_stage!=4) || calls.load()!=trial.requests+1 ||
                    target.load()!=trial.desired.definition || bridge->armed!=trial.gen)
                    return stop("Different transfer request. Cleared");
                bridge->transfer=trial.gen;
            }
            trial.transferStage=true;
            return;
        }
        return stop("Another load request. Cleared");
    }
    if (which==BSX_EVENT_SAVE_LOADED) {
        const auto& e=*static_cast<const bsx_save_loaded_event*>(ptr);
        if (e.struct_size<sizeof e) return stop("Incomplete save event");
        if (trial.titleTicks) note("Startup load slot=%u overlapped %u title ticks, %u in save stage",
            trial.slot,trial.titleTicks,trial.saveStageTicks);
        if (trial.titleThread) note("Manual title completion slot_match=%u key_match=%u",
            e.argument==trial.slot,e.key==trial.key);
        auto a=actors();
        note("SAVE_LOADED slot=%u generation=%llu primary=%u row=%u response=%u observed=%u fallback=%u invalid=%u requests=%llu last_target=%u",
            e.argument,e.generation,a.key,a.row,trial.response,trial.observed,trial.fallback,trial.invalid,
            calls.load()-trial.requests,calls.load()!=trial.requests ? target.load() : 0u);
        if (a.primary!=a.controlled || a.controlled!=reinterpret_cast<P>(e.actor) || a.row ||
            !trial.complete(e.argument,e.key,e.generation,a.key,calls.load()))
            return stop("No verified reset. Character left unchanged");
        if (bridge && saveLoader && automatic && !fault && trial.gotSaveRequest)
            bridge->arm(trial.gen,trial.primary,trial.desired.row);
    }
    if (which==BSX_EVENT_WORLD_READY) {
        const auto& e=*static_cast<const bsx_world_ready_event*>(ptr);
        if (trial.beforePublic && e.struct_size>=sizeof e && e.follows_save && e.generation==trial.gen) {
            if (trial.mode!=Trial::sent || !trial.transferStage || e.requested_stage!=stageTransfer)
                return stop("Public readiness released without transfer. No retry");
            auto a=actors(saveLoader);
            if (!a.controlled || a.controlled!=reinterpret_cast<P>(e.actor) || a.key!=trial.primary ||
                a.row!=trial.desired.row || a.focusedKey==a.key || calls.load()!=trial.requests+1)
                return stop("Public readiness on different actor. No retry");
            note("First public WORLD_READY generation=%llu row=%u follows_save=1",e.generation,a.row);
            trial.mode=Trial::verify; trial.since=now; trial.nextCheck=now+500;
            bridge->clear();
            return;
        }
        if (e.struct_size<sizeof e || !trial.ready(e.generation,e.requested_stage,e.follows_save==1,now) ||
            actors().controlled!=reinterpret_cast<P>(e.actor)) return stop("Different world. Cleared");
        note("WORLD_READY generation=%llu stage=%u follows_save=%u",e.generation,e.requested_stage,e.follows_save);
    }
}

constexpr U events[]={BSX_EVENT_PLUGINS_LOADED,BSX_EVENT_FRAME,BSX_EVENT_SAVE_LOAD,BSX_EVENT_LOAD_REQUEST,
                      BSX_EVENT_SAVE_LOADED,BSX_EVENT_WORLD_READY,BSX_EVENT_TITLE_SCREEN};
bool enableTitleObserver() {
    cdal::Feature feature{owner,"Manual title save observation"};
    std::string err;
    auto off=[&](std::string why) {
        feature.off(why);
        note("Manual title observation off on %s: %s",cdal_build_name(),why.c_str());
        return false;
    };
    if (!feature.require({cdal::ids::SaveGame::LoadSlot_AfterQueueCall,
            cdal::ids::SaveGame::LocalMode,cdal::ids::SaveGame::EffectiveSlot,
            cdal::ids::LoadingManager::Progress},&err)) return off(err);
    Q mode{},slot{};
    if (cdal_value(cdal::ids::SaveGame::LocalMode,&mode)!=CDAL_OK || !mode || mode>65535 ||
        cdal_value(cdal::ids::SaveGame::EffectiveSlot,&slot)!=CDAL_OK || !slot || slot>65535)
        return off("Missing local save offsets");
    d.localMode=mode; d.effectiveSlot=slot;
    queuedSave=cdal::hooks::MidHook::create(cdal::ids::SaveGame::LoadSlot_AfterQueueCall,onQueuedSave,{owner,0},&err);
    if (!queuedSave) return off(err);
    return true;
}
bool start() {
    cdal::Feature feature{owner,"Automatic owned character recovery"};
    std::string err;
    auto off=[&](std::string why) {
        running=false; watch=false;
        feature.off(why);
        note("Off on %s: %s",cdal_build_name(),why.c_str());
        request.reset(); update.reset();
        return false;
    };
    if (!feature.require({
            cdal::ids::WorldSystem::sInstance,
            cdal::ids::WorldSystem::ActorManager,
            cdal::ids::ClientActorManager::ControlledActor,
            cdal::ids::ClientUserActor::ControlledActorOffset,
            cdal::ids::Actor::Components,
            cdal::ids::Actor::Key,
            cdal::ids::Actor::ControlToken,
            cdal::ids::ActorComponents::Status,
            cdal::ids::CommonStatusActorComponent::CharacterInfoRow,
            cdal::ids::pa::ClientActorManager::vftable,
            cdal::ids::pa::ClientChildOnlyInGameActor::vftable,
            cdal::ids::pa::ClientUserActor::vftable,
            cdal::ids::pa::ClientNormalInGameActor::vftable,
            cdal::ids::LoadingManager::Update,
            cdal::ids::LoadingManager::Stage,
            cdal::ids::LoadingManager::Progress,
            cdal::ids::LoadingManager::BlockingActorCount,
            cdal::ids::LoadingManager::TerminalState,
            cdal::ids::LoadingManager::ActorManager,
            cdal::ids::CharacterTransfer::Request,
            cdal::ids::Transform::Get,
            cdal::ids::CharacterInfoManager::sInstance,
            cdal::ids::pa::CharacterInfoManager::vftable,
            cdal::ids::ActorComponents::MercenaryClan,
            cdal::ids::pa::ClientMercenaryClanActorComponent::vftable,
            cdal::ids::ActorComponents::TransformSync,
            cdal::ids::pa::ClientTransformSyncActorComponent::vftable,
            cdal::ids::ClientTransformSyncActorComponent::Owner,
            cdal::ids::CommonTransformSyncActorComponent::TransformSnapshot,
            cdal::ids::CommonStatusActorComponent::DeadFlag,
            cdal::ids::ClientActorManager::FindActorScope,
            cdal::ids::ClientActorScope::Release,
            cdal::ids::Actor::IsInBattle
        },&err)) return off(err);
    // This test uses the observed eight-argument ABI and unnumbered layout fields.
    if (!cdal_build_matched() || std::strcmp(cdal_build_name(),"1.0.0.4014")!=0)
        return off("unverified transfer ABI or layout");
    auto offset=[](U symbol) -> P {
        Q value{};
        return cdal_value(symbol,&value)==CDAL_OK && value<=65535 ? value : 0;
    };
    if (!(d.world=cdal_address(cdal::ids::WorldSystem::sInstance))) return off("Missing world");
    if (!(d.mgrOff=offset(cdal::ids::WorldSystem::ActorManager))) return off("Missing mgrOff");
    if (!(d.local=offset(cdal::ids::ClientActorManager::ControlledActor))) return off("Missing local");
    if (!(d.focused=offset(cdal::ids::ClientUserActor::ControlledActorOffset))) return off("Missing focused");
    if (!(d.token=offset(cdal::ids::Actor::ControlToken))) return off("Missing token");
    if (!(d.key=offset(cdal::ids::Actor::Key))) return off("Missing key");
    if (!(d.components=offset(cdal::ids::Actor::Components))) return off("Missing components");
    if (!(d.status=offset(cdal::ids::ActorComponents::Status))) return off("Missing status");
    if (!(d.row=offset(cdal::ids::CommonStatusActorComponent::CharacterInfoRow))) return off("Missing row");
    if (!(d.dead=offset(cdal::ids::CommonStatusActorComponent::DeadFlag))) return off("Missing dead");
    if (!(d.mgrVT=cdal_address(cdal::ids::pa::ClientActorManager::vftable))) return off("Missing mgrVT");
    if (!(d.userVT=cdal_address(cdal::ids::pa::ClientUserActor::vftable))) return off("Missing userVT");
    if (!(d.childVT=cdal_address(cdal::ids::pa::ClientChildOnlyInGameActor::vftable))) return off("Missing childVT");
    if (!(d.normalVT=cdal_address(cdal::ids::pa::ClientNormalInGameActor::vftable))) return off("Missing normalVT");
    if (!(d.stage=offset(cdal::ids::LoadingManager::Stage))) return off("Missing stage");
    if (!(d.phase=offset(cdal::ids::LoadingManager::Progress))) return off("Missing phase");
    if (!(d.blocks=offset(cdal::ids::LoadingManager::BlockingActorCount))) return off("Missing blocks");
    if (!(d.terminal=offset(cdal::ids::LoadingManager::TerminalState))) return off("Missing terminal");
    if (!(d.loaderMgr=offset(cdal::ids::LoadingManager::ActorManager))) return off("Missing loaderMgr");
    if (!(d.definitions=cdal_address(cdal::ids::CharacterInfoManager::sInstance))) return off("Missing definitions");
    if (!(d.defsVT=cdal_address(cdal::ids::pa::CharacterInfoManager::vftable))) return off("Missing defsVT");
    if (!(d.roster=offset(cdal::ids::ActorComponents::MercenaryClan))) return off("Missing roster");
    if (!(d.rosterVT=cdal_address(cdal::ids::pa::ClientMercenaryClanActorComponent::vftable))) return off("Missing rosterVT");
    if (!(d.transform=offset(cdal::ids::ActorComponents::TransformSync))) return off("Missing transform");
    if (!(d.syncVT=cdal_address(cdal::ids::pa::ClientTransformSyncActorComponent::vftable))) return off("Missing syncVT");
    if (!(d.syncOwner=offset(cdal::ids::ClientTransformSyncActorComponent::Owner))) return off("Missing syncOwner");
    if (!(d.snapshot=offset(cdal::ids::CommonTransformSyncActorComponent::TransformSnapshot))) return off("Missing snapshot");
    if (!(d.find=cdal_address(cdal::ids::ClientActorManager::FindActorScope))) return off("Missing find");
    if (!(d.release=cdal_address(cdal::ids::ClientActorScope::Release))) return off("Missing release");
    if (!(d.battle=cdal_address(cdal::ids::Actor::IsInBattle))) return off("Missing battle");
    if (!(d.convert=cdal_address(cdal::ids::Transform::Get))) return off("Missing convert");
    if (!(d.transfer=cdal_address(cdal::ids::CharacterTransfer::Request))) return off("Missing transfer");
    request=cdal::hooks::MidHook::create(cdal::ids::CharacterTransfer::Request,onRequest,{owner,0},&err);
    if (!request) return off(err);
    if (!update.install(cdal::ids::LoadingManager::Update,onUpdate,{owner,0},&err)) return off(err);
    automatic=host->config_int(host->self,"Recovery","Enabled",1)==1;
    for (U which:events) if (host->subscribe(host->self,which,event,nullptr)!=BSX_OK)
        return off("BSX event unavailable "+std::to_string(which));
    titleObserver=enableTitleObserver();
    const auto candidate=static_cast<bsx::focus_ready::Signal*>(host->get_service(bsx::focus_ready::service));
    if (candidate && candidate->size==sizeof(*candidate)) {
        cdal::Feature gate{owner,"First save world checks"};
        if (gate.require({cdal::ids::Actor::CallTransformSyncSlot40,
            cdal::ids::ClientTransformSyncActorComponent::StageRef_Release,
            cdal::ids::ClientSequencerStageManager::GetCutsceneHandle,
            cdal::ids::ReadLockScope::Acquire,cdal::ids::Actor::Components,
            cdal::ids::ActorComponents::TransformSync},&err)) {
            cutscene=bsx::cutscene::resolve();
            bool ok=cutscene.path==bsx::cutscene::Path::Owner;
            constexpr U guards[]={BSX_EVENT_MOVIE,BSX_EVENT_MOVIE_AFTER,BSX_EVENT_BATTLE_STATE,BSX_EVENT_BATTLE_STATE_AFTER};
            for (U which:guards)
                if (ok && host->subscribe(host->self,which,event,nullptr)!=BSX_OK) ok=false;
            if (ok) bridge=candidate;
            else gate.off("Scene or battle observations unavailable");
        } else note("First save world checks unavailable on %s: %s",cdal_build_name(),err.c_str());
    }
    running=true;
    note("1.2.0 ready. Automatic=%u. ManualTitle=%u. FirstReady=%u",automatic,titleObserver,bridge!=nullptr);
    return true;
}
} // namespace focus

extern "C" BSX_EXPORT const bsx_plugin_info* bsx_plugin_query() {
    static const char* const after[]={"BSX.Lua","BSX.Overlay","Character Switcher",nullptr};
    static const bsx_plugin_info info{sizeof(bsx_plugin_info),BSX_API_VERSION,focus::owner,
        "1.2.0","Ratty123",nullptr,0,nullptr,after,0,3};
    return &info;
}
extern "C" BSX_EXPORT int bsx_plugin_load(const bsx_interface* api) {
    if (!api || api->api_version<3 || api->struct_size<sizeof(*api) || !api->get_service) return 0;
    focus::host=api;
    return focus::start() ? 1 : 0;
}
extern "C" BSX_EXPORT void bsx_plugin_unload() {
    using namespace focus;
    running=false; watch=false;
    if (bridge) bridge->clear();
    queuedSave.reset(); request.reset(); update.reset();
    if (ui && panel) ui->remove_panel(ui->context,panel);
}
