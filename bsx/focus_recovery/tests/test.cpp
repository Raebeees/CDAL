// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// No game process, game DLL execution or call to a game function. All objects below are synthetic.
#include "FocusLoadTrace.cpp"
#include "completion_state.hpp"
#include <cstdlib>
#include <array>
using namespace focus;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"FAILED at %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)
struct Entry { U gen; Sample sample; };
constexpr Entry replay[]={
#include "replay.inc"
};
constexpr U slot=107;
constexpr Sample kliff{3,25,0,1,1,0,0,1,0,1,0}, split{3,16,0,1,2,3,3,0,0,0,0},
    response{3,16,0,1,2,3,0,1,1,1,0}, reset{3,12,0,1,1,0,0,1,0,1,0};
Trial run(U number=slot, U row=3) {
    Trial t;
    t.begin(number,10,9,0);
    auto before=split, reply=response;
    before.target=before.row=reply.row=row;
    t.sample(before,false); t.sample(reply,true); t.sample(reset,false); t.sample(kliff,false);
    return t;
}
void policyChecks() {
    for (const auto* build : {"1.0.0.4014", "1.0.0.4090"}) {
        CHECK(focus::reviewedLayout(true, build));
        CHECK(!focus::reviewedLayout(false, build));
    }
    for (const auto* build : {"", "1.0.0.4084", "1.0.0.4090-test", "1.0.0.4091"})
        CHECK(!focus::reviewedLayout(true, build));
    for (U number:{0u,1u,106u,107u}) for(U row:{3u,5u}) {
        auto t=run(number,row);
        CHECK(t.observed && t.fallback && !t.invalid && t.desired.row==row);
        CHECK(t.complete(number,9,6,1,0));
        CHECK(t.ready(6,3,true,20));
        CHECK(!t.canSend(2019,0,kliff,25,1));
        CHECK(!t.canSend(2020,0,kliff,25,1));
        CHECK(!t.canSend(2240,0,kliff,25,1));
        CHECK(!t.canSend(2240,0,kliff,25,2));
        CHECK(!t.canSend(2460,1,kliff,25,3));
        CHECK(t.canSend(2460,0,kliff,25,3));
        CHECK(!t.canSend(2680,0,kliff,25,4));
        CHECK(!t.ready(7,12,false,2680));
        t.transferStage=true;
        CHECK(t.ready(7,12,false,2680));
    }
    for(U gen:{4u,7u,10u}) {
        Trial t; t.begin(slot,10,9,0);
        // Old phase-only traces lack the native reply. Never guess.
        for(auto r:replay) if(r.gen==gen) t.sample(r.sample,false);
        CHECK(!t.complete(slot,9,gen,1,0));
    }
    CHECK(!run().complete(106,9,6,1,0));
    CHECK(!run().complete(slot,7,6,1,0));
    CHECK(!run().complete(slot,9,6,1,1));
    CHECK(!run().complete(slot,9,6,2,0));
    CHECK(!run(slot,90).complete(slot,9,6,1,0));
    Trial t=run(); CHECK(t.complete(slot,9,6,1,0));
    CHECK(!t.ready(7,3,true,15)); CHECK(!t.ready(6,3,false,15));
    CHECK(t.ready(6,3,true,15)); CHECK(t.timedOut(9016));
    for(auto bad:{Sample{},Sample{3,16,0,7,7,0},Sample{3,16,0,1,2,5},Sample{12,16,0,1,2,3},
                  Sample{3,17,0,1,1,0},Sample{3,16,0,1,2,3,0,1,0,1},Sample{3,16,0,1,2,3,0,1,1,1,2}}) {
        t.begin(slot,10,9,0); t.sample(split,false); t.sample(bad,true); t.sample(reset,false);
        CHECK(!t.complete(slot,9,6,1,0));
    }
    t=run(); t.sample(split,false);
    CHECK(!t.complete(slot,9,6,1,0));
    std::puts("PASS slot and actor coverage, stale loads, missing response, cancellation and timing");
}
struct Object {
    alignas(16) B data[1024]{};
    operator P() const { return reinterpret_cast<P>(data); }
    template<typename T=P> void set(P off,T value) { std::memcpy(data+off,&value,sizeof value); }
    void ptr(P off,P value) { set<P>(off,value); }
};
Object worldRoot,globals,manager,user,primary,second,parts,statusA,statusB,otherParts,roster,list,rec,
    ts,lockObj,lockVT,defsRoot,defs,bucket,dir,node,loader;
bsx_interface api{};
bsx_world_service_v1 worldService{};
bsx_world_player_state_v1 player{};
U numSent{}, releaseCount{}, unlockCount{}, lockCount{}, scopeCount{};
bool refuse{}, battle{}, busy{}, deferredTransfer{};
std::string logged;
void* mockFind(P m,Q* result,U key) {
    CHECK(m==manager && key==1);
    ++scopeCount;
    result[1]=primary; result[2]=1; return result;
}
void mockRelease(Q*) { ++releaseCount; }
B mockLock(P p,B mode) { CHECK(p==lockObj && mode==1); if(busy) return 0; ++lockCount; return 1; }
void mockUnlock(P p,B mode) { CHECK(p==lockObj && mode==1); ++unlockCount; }
B mockBattle(P a) { CHECK(a==primary && lockCount>unlockCount); return battle; }
void* mockConvert(const void*,void* result) { CHECK(lockCount==unlockCount); return result; }
int* mockTransfer(P a,int* code,const U* k,W selector,const void* pos,B flag,B extra,const Q* context) {
    CHECK(lockCount==unlockCount && scopeCount==releaseCount+1);
    CHECK(a==primary && *k==trial.desired.definition && selector==UINT16_MAX && pos && flag==1 && !extra && !*context);
    ++numSent;
    cdal_context ctx{}; ctx.r8=reinterpret_cast<P>(k); onRequest(ctx);
    if (refuse) { *code=-1; return code; }
    bsx_load_request_event req{sizeof req,loader.data,12,3};
    if (!deferredTransfer) event(BSX_EVENT_LOAD_REQUEST,&req,nullptr);
    *code=0; return code;
}
void setup() {
    api.log=[](bsx_plugin*,bsx_log_level,const char* s){ logged=s; };
    api.get_service=[](const char* name)->void*{return !strcmp(name,BSX_WORLD_SERVICE_V1)?&worldService:nullptr;};
    worldService.struct_size=sizeof worldService; worldService.api_version=1;
    worldService.snapshot_player_state=[](void*,bsx_world_player_state_v1* p,char*,size_t)->bsx_result {
        ++player.sequence; *p=player; return BSX_OK;
    };
    player.world_ready=player.has_controlled_dead=player.has_cutscene=player.has_character_row=1;
    player.controlled_key=1; player.controlled_actor=primary;
    host=&api; running=true;
    d.world=worldRoot; d.mgrOff=48; d.local=80; d.focused=216; d.token=160; d.key=96;
    d.components=104; d.status=32; d.row=48; d.dead=659;
    d.mgrVT=1; d.childVT=2; d.userVT=3; d.normalVT=4; d.defsVT=5; d.rosterVT=6; d.syncVT=7;
    d.roster=272; d.transform=416; d.syncOwner=8; d.snapshot=152; d.definitions=defsRoot;
    d.phase=596; d.stage=24; d.terminal=25; d.blocks=656; d.loaderMgr=432;
    d.find=(P)&mockFind; d.release=(P)&mockRelease; d.battle=(P)&mockBattle;
    d.convert=(P)&mockConvert; d.transfer=(P)&mockTransfer;
    worldRoot.ptr(0,globals); globals.ptr(d.mgrOff,manager); manager.ptr(0,d.mgrVT);
    manager.ptr(d.local,primary); manager.ptr(layout::userLink,user); user.ptr(0,d.userVT);
    user.ptr(layout::primaryLink,primary); user.ptr(d.focused,primary);
    primary.ptr(0,d.childVT); primary.ptr(d.token,user); primary.set<U>(d.key,1);
    primary.ptr(d.components,parts); parts.ptr(d.status,statusA); statusA.ptr(8,primary);
    second.ptr(0,d.normalVT); second.ptr(d.token,user); second.set<U>(d.key,2);
    second.ptr(d.components,otherParts); otherParts.ptr(d.status,statusB); statusB.ptr(8,second); statusB.set<W>(d.row,3);
    primary.set<W>(layout::active,16); primary.set<B>(layout::created,1); primary.set<B>(layout::live,1);
    primary.ptr(layout::type,primary); primary.ptr(layout::lockLink,lockObj); lockObj.ptr(0,lockVT);
    lockVT.ptr(layout::trySlot,(P)&mockLock); lockVT.ptr(layout::unlockSlot,(P)&mockUnlock);
    parts.ptr(d.roster,roster); roster.ptr(0,d.rosterVT); roster.ptr(8,primary);
    roster.ptr(layout::records,list); roster.set<U>(layout::count,1); list.ptr(0,rec);
    rec.set<W>(layout::recordRow,3); rec.set<Q>(layout::recordNo,23);
    parts.ptr(d.transform,ts); ts.ptr(0,d.syncVT); ts.ptr(8,primary);
    defsRoot.ptr(0,defs); defs.ptr(0,d.defsVT); defs.set<U>(layout::bucketCount,1); defs.set<U>(layout::defCount,1);
    defs.ptr(layout::buckets,bucket); defs.ptr(layout::directory,dir); dir.ptr(0,node);
    bucket.set<U>(0,1); bucket.set<U>(8,4); node.set<U>(4,4); node.set<W>(8,3);
    loader.ptr(d.loaderMgr,manager); loader.set<B>(d.stage,3);
    enableButton=1; cancelButton=2;
}
struct Point { bool entering; Sample s; };
constexpr Point live[]={
#include "live.inc"
};
// 18:35 manual title load. Milliseconds after the 6 -> 3 request, from the
// title callbacks and completion trace. The first sample was at phase 1,
// then phase 4 lasted through all the remaining callbacks.
constexpr U titleDelays[]={9,19,29,39,50,60,69,79,89,99,110,121,132,143,
                          155,166,176,187,198,209,220,231,242,253,264,275};
void lateTitleChecks() {
    Trial t;
    t.begin(slot,100,9,10);
    CHECK(t.requestStage(6,2,7,100));
    t.titleThread=3; t.titleQueued=true;
    for (U tick=0;tick<1116;++tick) CHECK(t.overlapsTitle(1,117+tick*13,10,{}));
    constexpr Q start=15495;
    CHECK(t.requestStage(3,6,7,start));
    for (U delay:titleDelays) {
        Sample current{3,delay==9?1u:4u,1,1,2,3,3};
        if (!t.overlapsTitle(1,start+delay,10,current)) {
            std::fprintf(stderr,"Unexpected cancellation at +%u ms (phase %u)\n",delay,current.phase);
            std::exit(1);
        }
    }
    CHECK(t.titleTicks==1142 && t.saveStageTicks==26);
    CHECK(!t.overlapsTitle(2,start+280,10,{3,4}));
    CHECK(!t.overlapsTitle(1,start+280,11,{3,4}));
    CHECK(!t.overlapsTitle(1,start+280,10,{2,1}));
    CHECK(!t.overlapsTitle(1,120101,10,{3,4}));
    Trial slow=t;
    for (U delay:{510u,1800u,4400u,9000u}) {
        CHECK(slow.overlapsTitle(1,start+delay,10,{3,6}));
        CHECK(slow.overlapsTitle(1,start+delay,10,{4,6}));
    }
    t.sample(split,false);
    CHECK(!t.overlapsTitle(1,start+4660,10,split));
    // The title trace lacks reply flags. Positive case uses the warm-load
    // flags. An actor change without that evidence is separately refused.
    auto unknown=t;
    unknown.sample(reset,false);
    CHECK(!unknown.complete(slot,9,8,1,10));
    t.sample(response,true); t.sample(reset,false); t.sample(kliff,false);
    CHECK(t.complete(slot,9,8,1,10) && t.ready(8,3,true,start+7990));
    CHECK(!t.overlapsTitle(1,start+8000,10,{}));
    const Q base=t.since;
    CHECK(!t.canSend(base+2000,10,kliff,25,1));
    CHECK(!t.canSend(base+2220,10,kliff,25,2));
    CHECK(t.canSend(base+2440,10,kliff,25,3));
    CHECK(!t.canSend(base+2660,10,kliff,25,4));
    std::puts("PASS 1116 early + 26 late title ticks, long frames, stale identities, control and single attempt");
}
void startupChecks() {
    Trial warm; warm.begin(slot,100,9,10);
    CHECK(!warm.overlapsTitle(1,101,10,{}));
    CHECK(warm.requestStage(8,3,7,102));
    CHECK(!warm.overlapsTitle(1,103,10,{}));
    CHECK(!warm.requestStage(6,2,7,104));
    Trial boot; boot.begin(slot,100,9,10);
    CHECK(boot.requestStage(6,2,7,101));
    CHECK(!boot.overlapsTitle(0,102,10,{}));
    CHECK(!boot.overlapsTitle(1,102,11,{}));
    CHECK(boot.overlapsTitle(1,103,10,{}));
    CHECK(!boot.overlapsTitle(2,104,10,{}));
    CHECK(!boot.overlapsTitle(1,120101,10,{}));
    CHECK(!boot.requestStage(3,6,8,105));
    CHECK(!boot.requestStage(3,8,7,105));
    CHECK(boot.requestStage(3,6,7,6371));
    CHECK(boot.overlapsTitle(1,6374,10,{3,1}));
    CHECK(!boot.overlapsTitle(1,6375,10,{3,16}));
    CHECK(boot.overlapsTitle(1,6550,10,{3,4}));
    boot.sample(split,true);
    CHECK(!boot.overlapsTitle(1,6578,10,{}));
    CHECK(!boot.complete(slot,9,6,1,10));
    boot.begin(0,7000,12,10);
    CHECK(!boot.titleTicks && !boot.overlapsTitle(1,7001,10,{}));
    CHECK(boot.requestStage(6,2,0,7001) && !boot.overlapsTitle(1,7002,10,{}));
    std::puts("PASS startup title overlap, manager, root, generation boundary, timing, requests and late title guards");
}
void queueTitle(U number=slot,Q key=9,B local=1,bool same=true,B phase=1) {
    alignas(16) B sender[4096]{};
    const P current=same ? P(loader) : P(manager);
    std::memcpy(sender+layout::saveManager,&current,sizeof current);
    std::memcpy(sender+layout::saveKey,&key,sizeof key);
    std::memcpy(sender+d.effectiveSlot,&number,sizeof number);
    sender[d.localMode]=local;
    loader.set<B>(d.phase,phase);
    cdal_context ctx{}; ctx.rbx=reinterpret_cast<P>(sender);
    onQueuedSave(ctx);
}
void checkManualTitle() {
    d.localMode=32; d.effectiveSlot=36;
    bsx_load_request_event req{sizeof req,loader.data,6,2}, follow{sizeof follow,loader.data,3,6};
    bsx_title_screen_event menu{sizeof menu,worldRoot.data};
    auto begin=[&]{event(BSX_EVENT_LOAD_REQUEST,&req,nullptr);};
    auto next=[&]{event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr); event(BSX_EVENT_LOAD_REQUEST,&follow,nullptr);};
    auto idle=[] {CHECK(trial.mode==Trial::idle && !watch && !numSent);};
    titleObserver=false; begin(); queueTitle(); next(); idle();
    titleObserver=true; automatic=false; begin(); queueTitle(); next(); idle();
    automatic=true;
    queueTitle(); next(); idle();
    begin(); CHECK(trial.titleThread && !trial.titleQueued); next(); idle();
    begin(); queueTitle(slot,9,0); idle();
    begin(); queueTitle(slot,9,1,false); idle();
    begin(); queueTitle(slot,9,1,true,2); idle();
    begin(); queueTitle(UINT32_MAX); idle();
    begin(); queueTitle(slot,UINT64_MAX); idle();
    begin(); ++trial.titleThread; queueTitle(); idle();
    begin(); ++calls; queueTitle(); idle();
    begin(); queueTitle(); queueTitle(); idle();
    begin(); queueTitle(); event(BSX_EVENT_LOAD_REQUEST,&follow,nullptr); idle();
    begin(); queueTitle(); next(); CHECK(watch);
    event(BSX_EVENT_LOAD_REQUEST,&req,nullptr); idle();
    begin(); queueTitle(); next(); CHECK(watch);
    record(split,false); event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr); idle();
    begin(); queueTitle();
    bsx_save_load_event newLoad{sizeof newLoad,10,106,0};
    event(BSX_EVENT_SAVE_LOAD,&newLoad,nullptr);
    CHECK(!trial.titleThread && trial.slot==106 && !trial.titleQueued);
    event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr); idle();
    std::puts("PASS absent SAVE_LOAD, disabled observer, missing/duplicate queue, wrong mode, manager, thread and cancellation");
}
void load(bool enabled=true,U gen=6,U number=slot, U row=3,bool boot=false,
          bool manual=false,U queuedSlot=slot,Q queuedKey=9,bool unknownReply=false) {
    user.ptr(d.focused,primary);
    if(automatic!=enabled) action(0,enabled?1:2,0,0,0,0,nullptr,nullptr);
    bsx_save_load_event first{sizeof first,9,number,0};
    if(!manual) event(BSX_EVENT_SAVE_LOAD,&first,nullptr);
    const B initial=boot?B(6):B(8);
    bsx_load_request_event req{sizeof req,loader.data,initial,boot?B(2):B(3)};
    event(BSX_EVENT_LOAD_REQUEST,&req,nullptr);
    bsx_title_screen_event menu{sizeof menu,worldRoot.data};
    const U trailing=manual?(gen==18?1116u:2108u):1619u;
    if (manual) {
        CHECK(boot && trial.titleThread && trial.slot==UINT32_MAX && !watch);
        queueTitle(queuedSlot,queuedKey);
        CHECK(trial.titleQueued && trial.slot==queuedSlot && trial.key==queuedKey);
    }
    if (boot) {
        CHECK(!watch);
        for (U tick=0;tick<trailing;++tick) event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr);
        CHECK(trial.titleTicks==trailing && !trial.observed && trial.mode==Trial::loading);
    }
    req.previous_stage=initial;
    req.requested_stage=3; event(BSX_EVENT_LOAD_REQUEST,&req,nullptr);
    if (boot) {
        record({3,1,0,1,1,0,0,0,0,0,0},true);
        event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr);
        CHECK(watch && trial.titleTicks==trailing+1 && !trial.observed);
        if (manual && gen==18) {
            record({3,4,1,1,2,3,3,0,0,0,0},false);
            for(U i=1;i<26;++i) event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr);
            CHECK(watch && trial.titleTicks==1142 && trial.saveStageTicks==26);
        }
    }
    for(auto r:live) {
        auto s=r.s;
        if (unknownReply && s.repeat) continue; // split -> Kliff alone must never suffice
        if(gen==4 && !bridge) {s.focus=1; s.row=s.target=0;}
        if(s.target==3) s.target=row;
        if(s.row==3) s.row=row;
        statusB.set<W>(d.row,static_cast<W>(row));
        loader.set<B>(d.phase,static_cast<B>(s.phase)); loader.set<U>(d.blocks,s.blocks);
        loader.set<W>(layout::desiredRow,static_cast<W>(s.target));
        loader.set<B>(layout::reply,static_cast<B>(s.decision)); loader.set<B>(layout::restart,static_cast<B>(s.repeat));
        loader.set<B>(layout::extra,static_cast<B>(s.extra)); loader.set<U>(layout::queuedCount,s.pending);
        user.ptr(d.focused,s.focus==2 ? P(second) : P(primary));
        if(watch) record(inspect(loader),r.entering);
    }
    bsx_save_loaded_event saved{sizeof saved,number,gen,9,primary.data}; event(BSX_EVENT_SAVE_LOADED,&saved,nullptr);
    if (bridge && bridge->armed==gen) return;
    bsx_world_ready_event ready{sizeof ready,gen,primary.data,3,1}; event(BSX_EVENT_WORLD_READY,&ready,nullptr);
}
void step() {
    const Q start=trial.since;
    for (U ms:{2000u,2220u,2440u}) { tickTime=start+ms; frame(tickTime); }
}
void integrationChecks() {
    setup();
    CHECK(actors().key==1 && inspect(loader).kliff());
    CHECK(automatic);
    checkManualTitle();
    load(true,4,slot,3,true,true); step(); CHECK(!numSent && trial.mode==Trial::idle);
    load(true,6,slot,3,true,true,106); step(); CHECK(!numSent && trial.mode==Trial::idle);
    load(true,6,slot,3,true,true,slot,10); step(); CHECK(!numSent && trial.mode==Trial::idle);
    load(true,6,slot,3,true,true,slot,9,true); step(); CHECK(!numSent && trial.mode==Trial::idle);
    load(true,4,0,3,true); step(); CHECK(!numSent && trial.mode==Trial::idle);
    load(true,6,slot,3,true);
    CHECK(trial.mode==Trial::settling && trial.titleTicks==1620);
    bsx_title_screen_event menu{sizeof menu,worldRoot.data};
    event(BSX_EVENT_TITLE_SCREEN,&menu,nullptr);
    step(); CHECK(!numSent && trial.mode==Trial::idle && !watch);
    load(); CHECK(trial.mode==Trial::settling); action(0,2,0,0,0,0,nullptr,nullptr);
    load(false); step(); CHECK(!numSent);
    load(true,4); step(); CHECK(!numSent);
    load(); action(0,2,0,0,0,0,nullptr,nullptr); step(); CHECK(!numSent);
    load(); event(BSX_EVENT_TITLE_SCREEN,nullptr,nullptr); step(); CHECK(!numSent);
    load(); ++calls; step(); CHECK(!numSent);
    load(); player.in_cutscene=1; step(); player.in_cutscene=0; CHECK(!numSent);
    load(); player.in_movie=1; step(); player.in_movie=0; CHECK(!numSent);
    load(); player.has_cutscene=0; step(); player.has_cutscene=1; CHECK(!numSent);
    load(); player.controlled_dead=1; step(); player.controlled_dead=0; CHECK(!numSent);
    load(); user.ptr(d.focused,second); step(); CHECK(!numSent);
    load(); battle=true; step(); battle=false; CHECK(!numSent);
    load(); busy=true; step(); busy=false; CHECK(!numSent);
    load(); roster.set<U>(layout::count,0); step(); roster.set<U>(layout::count,1); CHECK(!numSent);
    load(); rec.set<Q>(layout::recordNo,UINT64_MAX); step(); rec.set<Q>(layout::recordNo,23); CHECK(!numSent);
    load(); node.set<W>(8,5); step(); node.set<W>(8,3); CHECK(!numSent);
    load(); primary.ptr(d.token,0); step(); primary.ptr(d.token,user); CHECK(!numSent);
    load(); refuse=true; step(); step(); refuse=false; CHECK(numSent==1 && trial.mode==Trial::idle);
    for (U gen:{6u,10u,13u,16u,18u}) {
        U row=gen==13?5:3;
        U definition=gen==13?6:4;
        bucket.set<U>(8,definition); node.set<U>(4,definition);
        node.set<W>(8,static_cast<W>(row)); rec.set<W>(layout::recordRow,static_cast<W>(row));
        U prior=numSent;
        load(true,gen,(gen==6 || gen>=16)?slot:0,row,gen>=16,gen==18); step();
        if (trial.mode!=Trial::sent) std::puts(logged.c_str());
        CHECK(numSent==prior+1 && trial.mode==Trial::sent && trial.transferStage);
        user.ptr(d.focused,second);
        bsx_world_ready_event ready{sizeof ready,gen+1ull,second.data,12,0}; event(BSX_EVENT_WORLD_READY,&ready,nullptr);
        CHECK(trial.mode==Trial::verify);
        frame(trial.since+600);
        CHECK(logged==(row==3 ? "Confirmed Damiane after recovery" : "Confirmed Oongka after recovery") && trial.mode==Trial::idle);
        step(); CHECK(numSent==prior+1);
    }
    CHECK(scopeCount==releaseCount && lockCount==unlockCount && !fault);
    std::puts("PASS simulated F10 + BSX events, scopes, locks, guards, eight arguments, refusal, nested request and verification");
}
#include "first_ready.inc"
int main() { lateTitleChecks(); policyChecks(); startupChecks(); integrationChecks(); firstReadyChecks(); }
