// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "../src/cosave.hpp"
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
        CHECK(!logs.empty());
        std::cout<<"PASS co-save publish, no-op, failure-after-publish, delete/tombstone, mismatch, crash recovery, bounds, thread, off-thread FRAME snapshot, save across a load, late registration\n";
        return 0;
    } catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
