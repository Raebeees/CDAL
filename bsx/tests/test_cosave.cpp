// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "../src/cosave.hpp"
#include "../src/focus_ready.hpp"
#include <windows.h>
#include <atomic>
#include <fstream>
#include <thread>
#include <iostream>
#include <stdexcept>
#include <cstring>
#include <winioctl.h>
namespace fs=std::filesystem;
using namespace bsx;
using namespace bsx::cosave;
#define CHECK(x) do { if(!(x)) throw std::runtime_error(std::string("CHECK ")+ #x + " line " + std::to_string(__LINE__)); } while(false)
struct Owner {
    Bytes value{'o','l','d'};
    unsigned saves{},loads{},status{};
    bool overflow{},on{true};
    std::thread::id thread=std::this_thread::get_id();
    bsx_plugin* identity() { return reinterpret_cast<bsx_plugin*>(this); }
    bsx_cosave_callbacks callbacks() {
        return {sizeof(bsx_cosave_callbacks),[](void* p,bsx_cosave_writer* w)->int {
            auto& o=*static_cast<Owner*>(p); CHECK(o.thread==std::this_thread::get_id()); ++o.saves;
            CHECK(w->capacity==BSX_COSAVE_MAX_BYTES);
            if(o.overflow) { w->write(w->context,o.value.data(),BSX_COSAVE_MAX_BYTES+1); return 1; }
            return w->write(w->context,o.value.data(),static_cast<std::uint32_t>(o.value.size()))==BSX_OK;
        },[](void* p,const bsx_cosave_reader* r) {
            auto& o=*static_cast<Owner*>(p); CHECK(o.thread==std::this_thread::get_id()); ++o.loads; o.status=r->status;
            o.value.clear(); if(r->size) o.value.assign(static_cast<const std::uint8_t*>(r->bytes),static_cast<const std::uint8_t*>(r->bytes)+r->size);
        },this};
    }
};
void native_file(const fs::path& path,char value) {
    fs::create_directories(path.parent_path());
    Bytes bytes(160,static_cast<std::uint8_t>(value));
    std::memcpy(bytes.data(),"SAVE",4);bytes[4]=2;bytes[5]=0;bytes[6]=128;bytes[7]=0;
    std::ofstream file(path,std::ios::binary|std::ios::trunc);
    file.write(reinterpret_cast<const char*>(bytes.data()),bytes.size());
    CHECK(file.good());
}
void native_pair(const Target& target,char value) {
    for(const auto* name:{"save.save","lobby.save"}) native_file(target.directory/name,value);
}
void frame(CoSave& service) { bsx_frame_event e{sizeof(e),1};service.event(BSX_EVENT_FRAME,&e); }
void world(CoSave& service,std::uint64_t generation,bool follows=true) {
    bsx_world_ready_event e{};e.struct_size=sizeof(e);e.generation=generation;e.follows_save=follows?1:0;
    service.event(BSX_EVENT_WORLD_READY,&e);
}
void publish(CoSave& service,const Target& t,bool native_ok=true,bool mid=true) {
    CoSave::Write w;w.slot=t.slot;service.target(w,t);
    if(mid)service.publish(w);
    service.finish(w,native_ok);service.wait_idle();
}
void load(CoSave& service,const Target& t,std::uint64_t generation,bool ready=true) {
    const auto token=service.begin_load(t.slot);service.queued_load(token,t.slot,INT64_MAX);service.load_return(token,true);
    auto witness=service.reading(t);CHECK(witness.first==token);service.read_result(token,3,true);witness.second.reset();
    service.wait_idle();frame(service);
    bsx_save_loaded_event saved{sizeof(saved),t.slot,generation,INT64_MAX,nullptr};service.event(BSX_EVENT_SAVE_LOADED,&saved);
    if(ready)world(service,generation);
}
int main(int argc,char** argv) {
    try {
        CHECK(argc==2);
        const auto root=fs::absolute(fs::u8path(argv[1]))/std::to_string(GetCurrentProcessId());fs::create_directories(root);
        Target t{"42",100,root/"native"/"save"/"42"/"slot100"};native_pair(t,'A');
        Target parsed;CHECK(target_from_path(t.directory,parsed));CHECK(!target_from_path(t.directory.parent_path()/"slot0100",parsed));
        CHECK(!target_from_path(t.directory.parent_path()/".."/"slot100",parsed));
        Owner owner,other;std::vector<std::string> logs;
        CoSave::Options options;
        options.root=root/"BSX"/"cosave";
        options.owner=[&](bsx_plugin* p){return p==owner.identity()?"plugin":p==other.identity()?"other":"";};
        options.alive=[](bsx_plugin* p){return reinterpret_cast<Owner*>(p)->on;};
        options.loading=[](bsx_plugin* p){return !reinterpret_cast<Owner*>(p)->on;};
        options.invoke=[](bsx_plugin*,void(*fn)(void*),void* p){fn(p);return true;};
        options.log=[&](const std::string& s){logs.push_back(s);};
        CoSave service(options);Store store(options.root);
        auto callbacks=owner.callbacks();bsx_cosave_handle handle=0,duplicate=0;
        CHECK(service.add(owner.identity(),"test",&callbacks,&handle)==BSX_OK);
        CHECK(service.add(owner.identity(),"test",&callbacks,&duplicate)==BSX_E_ARGS);
        CHECK(service.add(owner.identity(),"../bad",&callbacks,&duplicate)==BSX_E_ARGS);
        CHECK(!service.ready(owner.identity(),handle));
        frame(service);world(service,1,false);CHECK(service.ready(owner.identity(),handle));
        owner.value={'o','l','d'};publish(service,t);
        const auto file=options.root/"42"/"slot100"/"plugin--test.bin";CHECK(fs::exists(file));
        const auto count=owner.saves;publish(service,t,true,false);CHECK(owner.saves==count); // no-op success
        load(service,t,7,false);CHECK(!service.ready(owner.identity(),handle));
        world(service,7);CHECK(owner.value==Bytes({'o','l','d'}));CHECK(service.ready(owner.identity(),handle));
        owner.value={'b','a','d'};publish(service,t,false); // failure AFTER publish retains old
        load(service,t,8);CHECK(owner.value==Bytes({'o','l','d'}));
        owner.value={'n','e','w'};publish(service,t);CHECK(fs::exists(fs::path(file.wstring()+L".prev")));
        auto fp=Pair::open(t)->fingerprint(t);
        // Simulated crash after complete temporary flush, before rename.
        const auto tmp=store.write_temp(t,"plugin--test",fp,Bytes{'x'});CHECK(fs::exists(tmp));
        CHECK(store.load(t,"plugin--test",fp).bytes==Bytes({'n','e','w'}));
        // Real .prev recovery after a corrupt/truncated current envelope.
        store.commit(store.write_temp(t,"recovery",fp,Bytes{'r'}));
        store.commit(store.write_temp(t,"recovery",fp,Bytes{'s'}));
        {std::ofstream f(file.parent_path()/"recovery.bin",std::ios::binary|std::ios::trunc);f<<"broken";}
        CHECK(store.load(t,"recovery",fp).bytes==Bytes({'r'}));
        // Truncated temp after process interruption also cannot displace .bin.
        {std::ofstream f(tmp,std::ios::binary|std::ios::trunc);f<<"partial";}
        CHECK(store.load(t,"plugin--test",fp).bytes==Bytes({'n','e','w'}));
        owner.overflow=true;publish(service,t);owner.overflow=false;
        load(service,t,9);CHECK(owner.value==Bytes({'n','e','w'}));
        auto before=owner.saves;
        std::thread wrong([&]{publish(service,t);});wrong.join();CHECK(owner.saves==before);
        // A save that starts and publishes off the FRAME thread (manual saves on 1.0.0.3576)
        // uses the snapshot the next FRAME takes; the owner's callback still runs on FRAME.
        {
            owner.value={'f'};
            CoSave::Write w;w.slot=t.slot;std::atomic<bool> started{false};
            std::thread saver([&]{service.begin_write(w);service.target(w,t);started=true;service.publish(w);});
            while(!started) std::this_thread::yield();
            frame(service);saver.join();
            CHECK(owner.saves==before+1);CHECK(!w.failed);
            service.finish(w,true);service.wait_idle();
            load(service,t,9);CHECK(owner.value==Bytes({'f'}));
            // Without a FRAME after the save starts, the save is refused and the old data stays.
            owner.value={'g'};before=owner.saves;
            CoSave::Write late;late.slot=t.slot;
            std::thread lone([&]{service.begin_write(late);service.target(late,t);service.publish(late);});
            lone.join();CHECK(owner.saves==before);CHECK(late.failed);
            service.finish(late,true);service.wait_idle();
            load(service,t,9);CHECK(owner.value==Bytes({'f'}));
            // A save that started before a load is refused even when a later save's FRAME snapshot
            // (taken in the newly loaded save) would satisfy it; the old data stays.
            CoSave::Write old;old.slot=t.slot;
            std::thread first([&]{service.begin_write(old);service.target(old,t);});first.join();
            load(service,t,9);owner.value={'h'};
            CoSave::Write next;next.slot=t.slot;
            std::thread second([&]{service.begin_write(next);});second.join();
            frame(service);CHECK(owner.saves>before);
            std::thread stale([&]{service.publish(old);});stale.join();
            CHECK(old.failed);service.finish(old,true);service.wait_idle();
            load(service,t,9);CHECK(owner.value==Bytes({'f'}));
            before=owner.saves;
        }
        native_pair(t,'B');load(service,t,10);CHECK(owner.value.empty());CHECK(owner.status==BSX_COSAVE_MISMATCH);
        CHECK(fs::exists(file)); // mismatch evidence is preserved
        owner.value={'b'};publish(service,t);
        // Replaced load and mismatched WORLD_READY never expose data.
        load(service,t,11,false);world(service,12);CHECK(!service.ready(owner.identity(),handle));
        load(service,t,13);CHECK(owner.value==Bytes({'b'}));
        CoSave::Write stale;stale.slot=t.slot;service.target(stale,t);service.publish(stale);
        service.deleted(t);service.finish(stale,true);service.wait_idle();CHECK(!fs::exists(file.parent_path()));
        CHECK(!service.ready(owner.identity(),handle));
        // Account names isolate identical slot numbers, including recovered generations.
        Target second{"43",100,root/"native"/"save"/"43"/"slot100"};native_pair(second,'B');
        load(service,second,14);CHECK(owner.status==BSX_COSAVE_MISSING);
        owner.value={'c'};publish(service,second);CHECK(fs::exists(options.root/"43"/"slot100"/"plugin--test.bin"));
        // A resave produces different native bytes. The old fingerprint still
        // matches .prev, so using the initial load's digest would restore 'c'.
        native_pair(second,'C');
        owner.value={'d'};publish(service,second);
        owner.value={'x'};publish(service,t); // same slot number on another account
        CHECK(service.remove(other.identity(),handle)==BSX_E_NOT_FOUND);
        CHECK(service.remove(owner.identity(),handle)==BSX_OK);
        before=owner.saves;publish(service,second);CHECK(owner.saves==before);
        // A late registration loads the already active fingerprint on the worker.
        CHECK(service.add(owner.identity(),"test",&callbacks,&handle)==BSX_OK);service.wait_idle();frame(service);
        CHECK(owner.value==Bytes({'d'}));
        // One plugin still loading must not reset a different owner twice.
        auto other_callbacks=other.callbacks();bsx_cosave_handle other_handle=0;
        other.on=false;
        CHECK(service.add(other.identity(),"test",&other_callbacks,&other_handle)==BSX_OK);
        service.wait_idle();
        load(service,second,14);
        CHECK(owner.value==Bytes({'d'}) && service.ready(owner.identity(),handle));
        CHECK(!service.ready(other.identity(),other_handle));
        const auto delivered=owner.loads;
        frame(service);other.on=true;frame(service);
        CHECK(service.ready(other.identity(),other_handle) && other.loads==2);
        CHECK(owner.loads==delivered && owner.status==BSX_COSAVE_PRESENT && owner.value==Bytes({'d'}));
        CHECK(service.remove(other.identity(),other_handle)==BSX_OK);
        owner.value.clear();publish(service,second);load(service,second,15);
        CHECK(owner.status==BSX_COSAVE_PRESENT && owner.value.empty());
        // A title-screen tick right after LoadSlot starts loading must not drop the queued load;
        // returning to the title screen once a world is active invalidates the slot.
        owner.value={'d'};publish(service,second);
        {
            const auto token=service.begin_load(second.slot);
            service.queued_load(token,second.slot,INT64_MAX);
            service.load_return(token,true);
            bsx_title_screen_event title{sizeof(title),nullptr};
            service.event(BSX_EVENT_TITLE_SCREEN,&title);
            auto witness=service.reading(second);CHECK(witness.first==token);
            service.read_result(token,3,true);witness.second.reset();
            service.wait_idle();frame(service);
            bsx_save_loaded_event saved{sizeof(saved),second.slot,16,INT64_MAX,nullptr};
            service.event(BSX_EVENT_SAVE_LOADED,&saved);
            world(service,16);
            CHECK(service.ready(owner.identity(),handle));
            CHECK(owner.status==BSX_COSAVE_PRESENT && owner.value==Bytes({'d'}));
            const auto before_logs=logs.size();
            service.event(BSX_EVENT_TITLE_SCREEN,&title);
            frame(service);
            CHECK(!service.ready(owner.identity(),handle));
            CHECK(logs.size()>before_logs && logs.back()=="CoSave: title screen; no slot active");
        }
        // A held observation never denies a native replacement/in-place write.
        auto observed=Pair::open(second);
        {std::ofstream f(second.directory/"save.save",std::ios::binary|std::ios::app);f<<"changed";CHECK(f.good());}
        CHECK(!observed->stable(second));
        bool refused=false;try{observed->fingerprint(second);}catch(...){refused=true;}CHECK(refused);
        fs::create_directories(options.root/"43"/"slot100"/"unexpected");
        refused=false;try{store.erase(second);}catch(...){refused=true;}CHECK(refused);
        CHECK(fs::exists(options.root/"43"/"slot100"/"plugin--test.bin"));
        // Two-partition save on a brand-new empty slot: Partition 1 publishes before save.save exists;
        // finish() opens both files once Partition 2 completes.
        {
            frame(service); world(service, 17, false); CHECK(service.ready(owner.identity(), handle));
            Target fresh{"44", 101, root/"native"/"save"/"44"/"slot101"};
            native_file(fresh.directory/"lobby.save", 'L');
            owner.value={'e','m','p','t','y'};
            CoSave::Write w; w.slot=fresh.slot;
            service.begin_write(w); service.target(w, fresh); service.publish(w);
            CHECK(!w.failed);
            native_file(fresh.directory/"save.save", 'S');
            service.target(w, fresh); service.publish(w); CHECK(!w.failed);
            service.finish(w, true); service.wait_idle();
            CHECK(fs::exists(options.root/"44"/"slot101"/"plugin--test.bin"));
            // A new game has no source slot until its first successful save.
            CHECK(service.remove(owner.identity(),handle)==BSX_OK);
            owner.value.clear();
            CHECK(service.add(owner.identity(),"test",&callbacks,&handle)==BSX_OK);service.wait_idle();frame(service);
            CHECK(owner.status==BSX_COSAVE_PRESENT && owner.value==Bytes({'e','m','p','t','y'}));
            load(service, fresh, 18);
            CHECK(owner.status==BSX_COSAVE_PRESENT && owner.value==Bytes({'e','m','p','t','y'}));
            // A save finishing after a world reset cannot pick the slot for
            // a new game, even if its own native pair is still unchanged.
            CoSave::Write old_world;old_world.slot=fresh.slot;
            service.begin_write(old_world);service.target(old_world,fresh);service.publish(old_world);
            bsx_title_screen_event title{sizeof(title),nullptr};
            service.event(BSX_EVENT_TITLE_SCREEN,&title);world(service,19,false);
            service.finish(old_world,true);service.wait_idle();
            CHECK(service.remove(owner.identity(),handle)==BSX_OK);
            CHECK(service.add(owner.identity(),"test",&callbacks,&handle)==BSX_OK);service.wait_idle();frame(service);
            CHECK(owner.status==BSX_COSAVE_MISSING && owner.value.empty());
        }
        // Native Windows must reject an IO_REPARSE_TAG_MOUNT_POINT ancestor above BSX/cosave.
        {
            const auto target_dir = root / "mount_target";
            fs::create_directories(target_dir / "BSX" / "cosave");
            const auto mount_dir = root / "mount_ancestor";
            fs::create_directories(mount_dir);
            HANDLE jh = CreateFileW(mount_dir.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
            CHECK(jh != INVALID_HANDLE_VALUE);
            struct MountPoint {
                DWORD tag; WORD bytes, reserved, sub_off, sub_bytes, print_off, print_bytes;
                wchar_t names[2048];
            } buf{};
            const std::wstring sub = L"\\??\\" + fs::absolute(target_dir).wstring();
            const std::wstring prt = fs::absolute(target_dir).wstring();
            buf.tag = IO_REPARSE_TAG_MOUNT_POINT;
            buf.sub_bytes = static_cast<WORD>(sub.size() * 2);
            buf.print_off = static_cast<WORD>((sub.size() + 1) * 2);
            buf.print_bytes = static_cast<WORD>(prt.size() * 2);
            std::copy(sub.begin(), sub.end(), buf.names);
            std::copy(prt.begin(), prt.end(), buf.names + sub.size() + 1);
            buf.bytes = static_cast<WORD>(8 + buf.print_off + buf.print_bytes + 2);
            DWORD ret = 0;
            const bool set_ok = DeviceIoControl(jh, FSCTL_SET_REPARSE_POINT, &buf, buf.bytes + 8, nullptr, 0, &ret, nullptr) != 0;
            CloseHandle(jh);
            CHECK(set_ok);
            Store mounted_store(mount_dir / "BSX" / "cosave");
            bool mount_refused = false;
            try { (void)mounted_store.write_temp(second, "test", Digest{}, Bytes{'x'}); } catch (...) { mount_refused = true; }
            CHECK(RemoveDirectoryW(mount_dir.c_str()));
            CHECK(mount_refused);
        }
        // Witnessed vs unwitnessed slot107 with aligned and split-actor non-save WORLD_READY:
        // a non-save WORLD_READY after an unresolved save load must never turn into an empty
        // new game, select a slot, or authorize publication.
        {
            Target slot107{"999888777", 107, root/"native"/"save"/"999888777"/"slot107"};
            native_pair(slot107, 'D');
            Owner traced_owner;
            std::vector<std::string> trace_logs;
            CoSave::Options traced_opts = options;
            traced_opts.owner = [&](bsx_plugin* p){ return p == traced_owner.identity() ? "finn" : ""; };
            traced_opts.log = [&](const std::string& s){ trace_logs.push_back(s); };
            traced_opts.trace = true;
            CoSave traced(traced_opts);
            auto cb = traced_owner.callbacks();
            bsx_cosave_handle h = 0;
            CHECK(traced.add(traced_owner.identity(), "quest", &cb, &h) == BSX_OK);
            frame(traced);
            bsx_title_screen_event title{sizeof(title), nullptr};
            const auto title_ticks = [&](unsigned expected_traces) {
                const auto before = trace_logs.size();
                for (unsigned i = 0; i < 600; ++i) traced.event(BSX_EVENT_TITLE_SCREEN, &title);
                unsigned traces = 0;
                for (auto i = before; i < trace_logs.size(); ++i)
                    if (trace_logs[i].find("CoSave trace: event TITLE_SCREEN ") == 0) ++traces;
                CHECK(traces == expected_traces);
            };
            title_ticks(0);

            // 1. Witnessed slot107 save load (Damiane split actor), then non-save switch preserves slot107.
            constexpr std::uint64_t secret_key = 0x123456789ABCDEF0ULL;
            const auto tok1 = traced.begin_load(107);
            traced.queued_load(tok1, 107, secret_key);
            traced.load_return(tok1, true);
            // RootTitle ticks can continue during a cold load (PF-068). Travel
            // must neither select an empty world nor consume the queued token.
            title_ticks(0);
            world(traced, 39, false);
            CHECK(!traced.ready(traced_owner.identity(), h));
            auto w1 = traced.reading(slot107); CHECK(w1.first == tok1);
            traced.read_result(tok1, 3, true); w1.second.reset();
            traced.wait_idle(); frame(traced);
            bsx_save_loaded_event saved1{sizeof(saved1), 107, 40, secret_key, reinterpret_cast<void*>(0x2000)};
            traced.event(BSX_EVENT_SAVE_LOADED, &saved1);
            world(traced, 41, false);
            CHECK(!traced.ready(traced_owner.identity(), h));
            bsx_world_ready_event wr_save{sizeof(wr_save), 40, reinterpret_cast<void*>(0x2000), 3, 1};
            traced.event(BSX_EVENT_WORLD_READY, &wr_save);
            CHECK(traced.ready(traced_owner.identity(), h));
            traced_owner.value = {'q','1'};
            publish(traced, slot107);
            CHECK(fs::exists(options.root/"999888777"/"slot107"/"finn--quest.bin"));
            // Split-actor non-save WORLD_READY (character switch) preserves active slot107.
            bsx_world_ready_event wr_switch{sizeof(wr_switch), 41, reinterpret_cast<void*>(0x3000), 3, 0};
            traced.event(BSX_EVENT_WORLD_READY, &wr_switch);
            CHECK(traced.ready(traced_owner.identity(), h));
            traced_owner.value = {'q','2'};
            publish(traced, slot107);

            // 2. Unwitnessed slot107 load (no queued_load, PF-161).
            bsx_save_load_event req_load{sizeof(req_load), secret_key, 107, 0};
            traced.event(BSX_EVENT_SAVE_LOAD, &req_load);
            bsx_save_loaded_event bad_saved{sizeof(bad_saved), 107, 50, secret_key, reinterpret_cast<void*>(0x2000)};
            traced.event(BSX_EVENT_SAVE_LOADED, &bad_saved);
            bsx_world_ready_event bad_wr{sizeof(bad_wr), 50, reinterpret_cast<void*>(0x2000), 3, 1};
            traced.event(BSX_EVENT_WORLD_READY, &bad_wr);
            CHECK(!traced.ready(traced_owner.identity(), h));
            // Subsequent non-save WORLD_READY (character switch) must NOT convert unresolved load into a new game.
            bsx_world_ready_event switch_after_bad{sizeof(switch_after_bad), 51, reinterpret_cast<void*>(0x1000), 3, 0};
            traced.event(BSX_EVENT_WORLD_READY, &switch_after_bad);
            CHECK(!traced.ready(traced_owner.identity(), h));
            // Publication must stay refused and leave stored 'q2' untouched.
            traced_owner.value = {'b','a','d'};
            publish(traced, slot107);
            // Returning to title clears unresolved_save_ so a genuine New Game still initializes cleanly.
            title_ticks(1);
            bsx_world_ready_event new_game{sizeof(new_game), 52, reinterpret_cast<void*>(0x1000), 3, 0};
            traced.event(BSX_EVENT_WORLD_READY, &new_game);
            CHECK(traced.ready(traced_owner.identity(), h) && traced_owner.status == BSX_COSAVE_MISSING);
            // Reload witnessed slot107 and verify 'q2' was never overwritten by the refused write.
            const auto tok2 = traced.begin_load(107);
            traced.queued_load(tok2, 107, secret_key);
            traced.load_return(tok2, true);
            auto w2 = traced.reading(slot107); CHECK(w2.first == tok2);
            traced.read_result(tok2, 3, true); w2.second.reset();
            traced.wait_idle(); frame(traced);
            bsx_save_loaded_event saved2{sizeof(saved2), 107, 53, secret_key, reinterpret_cast<void*>(0x2000)};
            traced.event(BSX_EVENT_SAVE_LOADED, &saved2);
            bsx_world_ready_event wr_save2{sizeof(wr_save2), 53, reinterpret_cast<void*>(0x2000), 3, 1};
            // Hold the original candidate privately. No owner can read data
            // until the controlled actor qualifies and the save matches.
            focus_ready::Signal signal;
            focus_ready::Gate gate;
            signal.arm(53,1,3);
            CHECK(gate.consider(signal,wr_save2,7,0x2000,1,0,10,100,true,true)==focus_ready::Gate::Result::first);
            CHECK(!traced.ready(traced_owner.identity(),h));
            bsx_load_request_event transfer{sizeof(transfer),reinterpret_cast<void*>(7),12,3};
            traced.event(BSX_EVENT_LOAD_REQUEST,&transfer);
            frame(traced);
            CHECK(!traced.ready(traced_owner.identity(),h));
            signal.accepted=53; signal.transfer=53;
            bsx_world_ready_event controlled{sizeof(controlled),54,reinterpret_cast<void*>(0x3000),12,0};
            CHECK(gate.consider(signal,controlled,7,0x2000,1,3,44,800,false,true)==focus_ready::Gate::Result::restored);
            CHECK(controlled.generation==saved2.generation && controlled.actor!=saved2.actor && controlled.follows_save);
            traced.event(BSX_EVENT_WORLD_READY,&controlled);
            CHECK(traced.ready(traced_owner.identity(), h) && traced_owner.value == Bytes({'q','2'}));
            title_ticks(1);
            CHECK(!traced.ready(traced_owner.identity(), h));
            title_ticks(0);

            // A successful call without the same-call queue witness must stay
            // unavailable through title ticks, even before SAVE_LOADED.
            const auto incomplete = traced.begin_load(107);
            traced.load_return(incomplete, true);
            title_ticks(0);
            world(traced, 54, false);
            CHECK(!traced.ready(traced_owner.identity(), h));
            bsx_save_loaded_event missed{sizeof(missed), 107, 55, secret_key, nullptr};
            traced.event(BSX_EVENT_SAVE_LOADED, &missed);
            world(traced, 55);
            CHECK(!traced.ready(traced_owner.identity(), h));
            title_ticks(1);
            world(traced, 56, false);
            CHECK(traced.ready(traced_owner.identity(), h) && traced_owner.status == BSX_COSAVE_MISSING);

            // CoSaveTrace=1 logged bounded trace lines without publishing raw 64-bit keys or account IDs.
            bool saw_trace = false;
            for (const auto& line : trace_logs) {
                if (line.find("CoSave trace:") != std::string::npos) {
                    saw_trace = true;
                    CHECK(line.find("999888777") == std::string::npos);
                    CHECK(line.find(std::to_string(secret_key)) == std::string::npos);
                    CHECK(line.find("123456789ABCDEF0") == std::string::npos);
                }
            }
            CHECK(saw_trace);
        }
        CHECK(!logs.empty());
        for(const auto& line : logs) CHECK(line.find("CoSave trace:") == std::string::npos);
        std::cout<<"PASS co-save publish, no-op, failure-after-publish, delete/tombstone, mismatch, crash recovery, bounds, thread, off-thread FRAME snapshot, save across a load, late registration\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
