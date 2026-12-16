// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
// Private paired-build regression. Use the same handoff, completion state,
// plugin callbacks and cutscene owner-path helper as the installed files.
namespace {
Object stageObject,stageVT,scene,sceneVT,sceneLock,sceneLockVT;
U anchors{},released{},readLocks{},readUnlocks{};
Q inScene{};
void* acquireStage(P actor,P* ref) {
    CHECK(actor==primary && scopeCount==releaseCount+1);
    ++anchors; ref[1]=stageObject; ref[2]=1; return ref;
}
void releaseStage(P*) { ++released; }
P sceneManager(P obj) { CHECK(obj==stageObject); return scene; }
Q* getScene(P mgr,Q* handle) {
    CHECK(mgr==scene && readLocks==readUnlocks+1); *handle=inScene; return handle;
}
void* readLock(P* scope,P p) { CHECK(p==sceneLock); ++readLocks; *scope=p; return scope; }
void readUnlock(P p,B mode) { CHECK(p==sceneLock && mode==1); ++readUnlocks; }
void configureScene() {
    using namespace bsx::cutscene;
    cutscene.path=Path::Owner;
    cutscene.off_components=d.components; cutscene.off_tsync=d.transform;
    cutscene.ref_fn=P(acquireStage); cutscene.ref_release=P(releaseStage);
    cutscene.owner_fn=P(getScene); cutscene.read_lock=P(readLock);
    stageObject.ptr(0,stageVT); stageVT.ptr(kStageManagerSlot*sizeof(P),P(sceneManager));
    scene.ptr(0,sceneVT); sceneVT.ptr(kManagerGetterSlot*sizeof(P),P(getScene));
    scene.ptr(kLockOff,sceneLock); sceneLock.ptr(0,sceneLockVT);
    sceneLockVT.ptr(kLockReleaseOff,P(readUnlock));
}
using Gate=bsx::focus_ready::Gate;
using Result=Gate::Result;
using Signal=bsx::focus_ready::Signal;
void firstReadyChecks() {
    setup(); configureScene(); Signal handoff;
    bridge=&handoff;
    const auto serviceCalls=player.sequence;
    const bsx::CompletionPlayer k{P(primary),101,102}, dam{P(second),201,202};
    for (U scenario=0;scenario<=10;++scenario) {
        deferredTransfer=scenario==10;
        bsx::CompletionState state;
        Gate gate;
        state.begin(loader,100,2);
        state.begin(loader,101,6); state.save_queued(loader,101,9,slot);
        state.begin(loader,102,3);
        state.tick(loader,true); state.world_tick(true,98); state.field_success(primary);
        state.witness(false,primary,99); state.witness(true,primary,99);
        auto batch=state.frame(k,primary,true,true,100);
        CHECK(batch.saved && batch.save.generation==4);
        state.save_dispatched(4,k,100);
        // Replay the real title reset through the plugin, retaining the generation
        // assigned by the completion state machine for this synthetic run.
        load(true,4,slot,3,true,true);
        CHECK(trial.mode==Trial::loaded && handoff.armed==4);
        const auto start=GetTickCount64();
        const auto initial=numSent;
        if (scenario==1) inScene=1;
        if (scenario==2) event(BSX_EVENT_MOVIE,nullptr,nullptr);
        if (scenario==3) observedBattle=true;
        if (scenario==4) refuse=true;
        if (scenario==5) battle=true;
        if (scenario==6) statusA.set<B>(d.dead,1);
        unsigned publicCount=0;
        for(Q f=101;f<=220;++f) {
            Q now=start+(f-101)*20;
            if (scenario!=7 && scenario!=8) {
                state.witness(false,primary,f); state.witness(true,primary,f);
            }
            state.frame(k,primary,true,true,f);
            auto world=state.world_frame(k,primary,true,true,f);
            CHECK(world.struct_size);
            const auto disposition=gate.consider(handoff,world,loader,primary,1,0,
                f,scenario==7?start+f-101:now,state.can_defer_save(f),state.focus_fresh(k,f));
            if (disposition==Result::released) {
                CHECK(scenario && world.actor==primary.data && world.generation==4 && world.follows_save);
                if (scenario==7) CHECK(f==220);
                if (scenario==8) CHECK(f==201);
                event(BSX_EVENT_WORLD_READY,&world,nullptr); ++publicCount; break;
            }
            CHECK(disposition==(f==101?Result::first:Result::hold));
            state.defer_save(f);
            if (scenario==9 && f==102) action(0,2,0,0,0,0,nullptr,nullptr);
            tickTime=now; frame(now,f);
            if (handoff.accepted==4) break;
        }
        inScene=0; refuse=false; battle=false; statusA.set<B>(d.dead,0);
        if (scenario && !deferredTransfer) {
            CHECK(publicCount==1 && trial.mode==Trial::idle);
            CHECK(numSent==initial+(scenario==4?1:0));
            continue;
        }
        if (deferredTransfer) {
            CHECK(!handoff.transfer && handoff.accepted==4);
            bsx_load_request_event transfer{sizeof transfer,loader.data,12,3};
            event(BSX_EVENT_LOAD_REQUEST,&transfer,nullptr);
        }
        CHECK(publicCount==0 && numSent==initial+1 && handoff.transfer==4 && handoff.accepted==4);
        state.begin(loader,103,12);
        state.tick(loader,true); state.world_tick(true,230);
        user.ptr(d.focused,second);
        state.witness(false,second,231); state.witness(true,second,231);
        state.frame(dam,primary,true,true,231);
        CHECK(!state.world_frame(dam,primary,true,true,231,true).struct_size); // no field
        state.field_success(primary);
        CHECK(!state.world_frame(dam,primary,true,true,233,true).struct_size); // stale
        state.witness(false,second,234); state.witness(true,second,234);
        state.frame(dam,primary,true,true,234);
        CHECK(!state.world_frame(dam,primary,true,true,234,false).struct_size); // no split proof
        auto w=state.world_frame(dam,primary,true,true,234,true);
        CHECK(w.struct_size && w.generation==5 && !w.follows_save);
        CHECK(gate.consider(handoff,w,loader,primary,1,3,234,start+800,false,true)==Result::restored);
        CHECK(w.generation==batch.save.generation && w.actor==second.data && w.follows_save && w.requested_stage==12);
        event(BSX_EVENT_WORLD_READY,&w,nullptr); ++publicCount;
        CHECK(trial.mode==Trial::verify && !handoff.armed && publicCount==1);
        frame(trial.since+600);
        CHECK(logged=="Confirmed Damiane after recovery");
        CHECK(!state.world_frame(dam,primary,true,true,235,true).struct_size);
    }
    CHECK(anchors && anchors==released && readLocks==readUnlocks && scopeCount==releaseCount);
    CHECK(player.sequence==serviceCalls);
    bridge=nullptr;
    std::puts("PASS first public ready on Damiane, nested and later transfers, stale witnesses, movie, cutscene, battle, death, refusal, cancellation, frame and wall deadlines");
}
}
