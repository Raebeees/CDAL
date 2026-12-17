// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "cosave_native.hpp"
#include "cosave.hpp"
#include "loader.hpp"
#include "guarded_read.hpp"
#include "thunk.hpp"
#include <cdal/ids.h>
#include <cdal/cdal.h>
#include <atomic>
#include <cstring>
#include <iterator>
#if defined(CDAL_HAS_HOOKS)
#include <cdal/hooks.hpp>

namespace bsx {
namespace {
using P=std::uintptr_t;
// Checked internal narrow-string/array layouts on the six baseline images;
// these relative members have no individual CDAL offset IDs (see COSAVE.md).
constexpr P root_string_pointer=0x108, name_string_pointer=0x88, array_count=8, array_stride=8;
struct Native {
    Loader* loader{};
    std::atomic<bool> enabled{false};
    std::atomic<bool> trace{false};
    bool legacy{};
    P vtable{}, root{}, name{}, count{}, slot{}, mode{};
    cdal::hooks::FunctionHook<std::uint32_t*(*)(P,std::uint32_t*,std::uint32_t,P,const void*)> catalogue;
    cdal::hooks::FunctionHook<bool(*)(P,P)> write, erase;
    cdal::hooks::FunctionHook<bool(*)(P,P,const char*)> read;
    cdal::hooks::FunctionHook<std::uint32_t*(*)(P,std::uint32_t*,const std::uint64_t*,std::uint32_t)> load;
    cdal::hooks::MidHook published, queued;
};
Native& native() { static auto* n=new Native; return *n; }
thread_local CoSave::Write* transaction{};
thread_local P write_handler{}, write_record{};
struct Load { std::uint64_t token{},key{}; P self{}; std::uint32_t requested_slot{UINT32_MAX}; bool local{}; };
thread_local Load* load_context{};
CoSave& service() { return *native().loader->cosave(); }
void trace_log(const std::string& message) noexcept {
    if(!native().trace.load(std::memory_order_relaxed) || !native().loader) return;
    try { native().loader->log(nullptr,BSX_LOG_INFO,"CoSave trace: "+message); } catch(...) {}
}
template<class F> void observe(F&& f) noexcept {
    if(!native().enabled.load(std::memory_order_acquire)) return;
    try { f(); }
    catch(const std::exception& e) {
        if(transaction) transaction->failed=true;
        try { native().loader->log(nullptr,BSX_LOG_WARN,std::string("CoSave: native observation refused: ")+e.what()); } catch(...) {}
    }
    catch(...) {
        if(transaction) transaction->failed=true;
        try { native().loader->log(nullptr,BSX_LOG_WARN,"CoSave: native observation refused"); } catch(...) {}
    }
}
bool text(P address,std::string& out,std::size_t capacity) {
    out.clear();
    for(std::size_t i=0;i<capacity;++i) {
        char c{}; if(!guarded_member(address,i,c)) return false;
        if(!c) return true; out+=c;
    }
    return false;
}
bool string(P object,P pointer_offset,std::string& out,std::size_t capacity) {
    P external{}; return guarded_member(object,pointer_offset,external) && text(external?external:object,out,capacity);
}
bool root(P handler,std::filesystem::path& path) {
    P vt{}; std::string value;
    if(!guarded_read(handler,vt) || vt!=native().vtable ||
        !string(handler+native().root,root_string_pointer,value,1024)) return false;
    path=std::filesystem::u8path(value); return true;
}
bool identity(P handler,P record,cosave::Target& target) {
    std::filesystem::path path; std::string slot;
    if(!root(handler,path) || !string(record+native().name,name_string_pointer,slot,32)) return false;
    return cosave::target_from_path(path/std::filesystem::u8path(slot),target);
}
std::uint32_t* catalogue(P self,std::uint32_t* result,std::uint32_t slot,P actor,const void* options) {
    CoSave::Write write; write.slot=slot;
    observe([&] { service().begin_write(write); });
    auto* previous=transaction;
    if(previous) { previous->failed=true; write.failed=true; }
    transaction=&write;
    struct Restore { CoSave::Write* prior; ~Restore(){transaction=prior;} } restore{previous};
    // All five inputs (including the opaque options pointer) pass through unchanged.
    auto* value=native().catalogue.original()(self,result,slot,actor,options);
    observe([&] { std::uint32_t code=UINT32_MAX;
        service().finish(write,guarded_read(reinterpret_cast<P>(value),code) && code==0); });
    return value;
}
bool write(P handler,P record) {
    const auto old_handler=write_handler, old_record=write_record;
    write_handler=handler; write_record=record;
    struct Restore { P handler,record; ~Restore(){write_handler=handler;write_record=record;} } restore{old_handler,old_record};
    observe([&] {
        if(!transaction) return;
        std::uint32_t count=0; cosave::Target target;
        if(!guarded_member(record,native().count,count) || count>32 || !identity(handler,record,target)) { transaction->failed=true; return; }
        if(count) service().target(*transaction,target);
    });
    const bool ok=native().write.original()(handler,record);
    if(transaction && !ok) transaction->failed=true;
    return ok;
}
void published(cdal_context& c) {
    observe([&] {
        if(!(c.rax&0xff) || !transaction) return;
        if(c.r13!=write_handler || (native().legacy?c.r15:c.r12)!=write_record) { transaction->failed=true; return; }
        service().publish(*transaction);
    });
}
bool erase(P handler,P record) {
    cosave::Target target; bool valid=false;
    observe([&]{valid=identity(handler,record,target);});
    const bool ok=native().erase.original()(handler,record);
    if(ok && valid) observe([&]{service().deleted(target);});
    return ok;
}
std::uint32_t* load(P self,std::uint32_t* output,const std::uint64_t* key,std::uint32_t slot) {
    Load context; context.self=self; context.requested_slot=slot;
    auto* previous=load_context; load_context=&context;
    struct Restore { Load* prior; ~Restore(){load_context=prior;} } restore{previous};
    observe([&] {
        std::uint8_t mode=0;
        const bool mode_ok=guarded_member(self,native().mode,mode);
        const bool key_ok=guarded_read(reinterpret_cast<P>(key),context.key);
        context.local=mode_ok && mode!=0 && key_ok;
        context.token=service().begin_load(context.local?slot:UINT32_MAX);
        if(native().trace.load(std::memory_order_relaxed)) trace_log("LoadSlot entry requested_slot="+std::to_string(slot)+
                  " mode_ok="+std::to_string(mode_ok?1:0)+" mode="+std::to_string(unsigned(mode))+
                  " key_ok="+std::to_string(key_ok?1:0)+" local="+std::to_string(context.local?1:0)+
                  " nested="+std::to_string(previous?1:0)+" token="+std::to_string(context.token));
    });
    // Reserve the fifth argument stack slot (entry RSP+0x28) for 1.0.0.3999+ builds (PF-039).
    using Load5 = std::uint32_t* (BSX_MSABI *)(P, std::uint32_t*, const std::uint64_t*, std::uint32_t, std::uint64_t);
    auto* result = reinterpret_cast<Load5>(native().load.original())(self, output, key, slot, 0);
    observe([&] { std::uint32_t code=UINT32_MAX;
        const bool result_ok=guarded_read(reinterpret_cast<P>(result),code);
        const bool accepted=context.local && result_ok && code==0;
        if(native().trace.load(std::memory_order_relaxed)) trace_log("LoadSlot return token="+std::to_string(context.token)+
                  " local="+std::to_string(context.local?1:0)+" result_ok="+std::to_string(result_ok?1:0)+
                  " code="+std::to_string(code)+" accepted="+std::to_string(accepted?1:0));
        service().load_return(context.token,accepted); });
    return result;
}
void queued(cdal_context& c) {
    observe([&] {
        auto* ctx=load_context; std::uint32_t slot=UINT32_MAX;
        const bool self_match=ctx && ctx->self==c.rbx;
        const bool slot_ok=guarded_member(c.rbx,native().slot,slot);
        if(!ctx || !ctx->local || !self_match || !slot_ok) {
            if(native().trace.load(std::memory_order_relaxed)) trace_log("LoadSlot queued rejected ctx="+std::to_string(ctx?1:0)+
                      " local="+std::to_string(ctx && ctx->local?1:0)+
                      " self_match="+std::to_string(self_match?1:0)+
                      " slot_ok="+std::to_string(slot_ok?1:0)+
                      " requested_slot="+(ctx?std::to_string(ctx->requested_slot):std::string("unknown"))+
                      " effective_slot="+(slot_ok?std::to_string(slot):std::string("unknown")));
            return;
        }
        if(native().trace.load(std::memory_order_relaxed)) trace_log("LoadSlot queued token="+std::to_string(ctx->token)+
                  " requested_slot="+std::to_string(ctx->requested_slot)+
                  " effective_slot="+std::to_string(slot));
        service().queued_load(ctx->token,slot,ctx->key);
    });
}
bool read(P handler,P array,const char* directory) {
    std::pair<std::uint64_t,std::shared_ptr<cosave::Pair>> witness;
    unsigned mask=0;
    observe([&] {
        if(transaction) return; // writer carry-forward reads are never load evidence
        std::filesystem::path base; std::string path;
        cosave::Target target;
        if(!root(handler,base) || !text(reinterpret_cast<P>(directory),path,1100) ||
            !cosave::target_from_path(std::filesystem::u8path(path),target) || target.directory.parent_path()!=base) return;
        P files{}; std::uint32_t count=0;
        if(!guarded_read(array,files) || !guarded_member(array,array_count,count) || !count || count>32) return;
        for(std::uint32_t i=0;i<count;++i) {
            P file{}; std::string name;
            if(!guarded_member(files,P(i)*array_stride,file) || !string(file,name_string_pointer,name,32)) return;
            if(name=="save") mask|=1; else if(name=="lobby") mask|=2;
        }
        if(mask) witness=service().reading(target);
    });
    const bool ok=native().read.original()(handler,array,directory);
    // Recheck both identities after the native header/payload reads; never hold
    // sharing locks that could prevent the game's next save/delete operation.
    if(witness.first) observe([&]{service().read_result(witness.first,mask,ok);});
    return ok;
}
}
std::string enable_cosave(Loader& loader, bool trace) {
    auto& n=native(); n.loader=&loader; n.trace.store(trace,std::memory_order_release);
    const char* build=cdal_build_name();
    if(!cdal_build_matched())
        return std::string(build)+": co-save contracts not checked";
    char missing[2048]{};
    if(cdal_require(cosave_ids,std::size(cosave_ids),missing,sizeof missing)!=CDAL_OK) return std::string(build)+": "+missing;
    if(const auto* reason=cosave_contract(true,n.legacy)) return std::string(build)+": "+reason;
    n.vtable=cdal_address(CDAL_ID_pa_GamePlaySaveDataFileHandler_Steam_vftable);
    const auto offset=[](std::uint32_t id,P& out) { std::uint64_t v{};
        if(cdal_value(id,&v)!=CDAL_OK || v>0x10000) return false; out=static_cast<P>(v); return true; };
    if(!offset(CDAL_ID_SaveDataFileHandler_RootPath,n.root) || !offset(CDAL_ID_SaveRecord_SlotName,n.name) ||
        !offset(CDAL_ID_SaveRecord_PendingWriteCount,n.count) || !offset(CDAL_ID_SaveGame_EffectiveSlot,n.slot) ||
        !offset(CDAL_ID_SaveGame_LocalMode,n.mode)) return "co-save offset lookup failed";
    std::string error;
    const cdal::hooks::Options owner{"BSX.CoSave",0};
    const auto* fallback=cosave_body_unavailable();
    const auto load_id=fallback ? CDAL_ID_SaveGame_LoadSlot : CDAL_ID_SaveLoad_RequestLoadSlot;
    // When falling back to SaveGame::LoadSlot, sit below default priority-0 detours so
    // mods checking _ReturnAddress() against SaveGame::LoadLatest_LoadSlotCall keep the game caller (PF-167).
    const cdal::hooks::Options load_owner{"BSX.CoSave", fallback ? -1000 : 0};
    if(!n.catalogue.install(CDAL_ID_SaveCatalogue_WriteSlot,catalogue,owner,&error) ||
       !n.write.install(CDAL_ID_SaveDataFileHandler_WriteSlot,write,owner,&error) ||
       !n.erase.install(CDAL_ID_SaveDataFileHandler_DeleteSlot,erase,owner,&error) ||
       !n.read.install(CDAL_ID_SaveDataFileHandler_ReadFiles,read,owner,&error) ||
       !n.load.install(load_id,load,load_owner,&error))
        return std::string(build)+": co-save observer: "+error; // already placed observers remain inert
    n.published=cdal::hooks::MidHook::create(CDAL_ID_SaveDataFileHandler_WriteSlot_AfterPublishMove,published,owner,&error);
    if(!n.published) return std::string(build)+": co-save publish observer: "+error;
    n.queued=cdal::hooks::MidHook::create(CDAL_ID_SaveGame_LoadSlot_AfterQueueCall,queued,owner,&error);
    if(!n.queued) return std::string(build)+": co-save queue observer: "+error;
    if(fallback)
        loader.log(nullptr,BSX_LOG_INFO,std::string("CoSave: observing LoadSlot entry only, ")+fallback);
    else
        loader.log(nullptr,BSX_LOG_INFO,"CoSave: observing verified LoadSlot body (RequestLoadSlot)");
    n.enabled.store(true,std::memory_order_release); return {};
}
}
#else
namespace bsx { std::string enable_cosave(Loader&, bool) { return "co-save needs CDAL hooks"; } }
#endif
