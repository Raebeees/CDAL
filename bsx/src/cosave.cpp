// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#include "cosave.hpp"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace bsx {
struct CoSave::Registration {
    bsx_plugin* plugin{};
    bsx_cosave_callbacks callbacks{};
    std::string name;
    std::uint64_t handle{}, delivered{}, requested{}, reset_token{};
    bool active{true};
};
CoSave* CoSave::instance_{};
namespace {
constexpr std::size_t registration_limit=128, queue_limit=8;
std::string component(const char* text, std::size_t limit) {
    std::string result;
    if(!text) return result;
    for(std::size_t i=0;i<=limit;++i) {
        const char c=text[i];
        if(!c) return result;
        if(i==limit || !((c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='-' || c=='_')) return {};
        result+=c;
    }
    return {};
}
struct Writer {
    cosave::Bytes bytes;
    bool written{}, invalid{};
    static bsx_result write(void* context, const void* data, std::uint32_t size) {
        auto& w=*static_cast<Writer*>(context);
        if(w.written || size>BSX_COSAVE_MAX_BYTES || (size && !data)) { w.invalid=true; return BSX_E_ARGS; }
        w.written=true;
        if(size) w.bytes.assign(static_cast<const std::uint8_t*>(data),static_cast<const std::uint8_t*>(data)+size);
        return BSX_OK;
    }
};
}
CoSave::CoSave(Options options) : options_(std::move(options)), store_(options_.root) {
    instance_=this;
    service_={sizeof(service_),1,
        [](bsx_plugin* p,const char* n,const bsx_cosave_callbacks* c,bsx_cosave_handle* h) {
            try { return instance_ ? instance_->add(p,n,c,h) : BSX_E_UNAVAILABLE; } catch(...) { return BSX_E_UNAVAILABLE; }
        },
        [](bsx_plugin* p,bsx_cosave_handle h) {
            try { return instance_ ? instance_->remove(p,h) : BSX_E_UNAVAILABLE; } catch(...) { return BSX_E_UNAVAILABLE; }
        },
        [](bsx_plugin* p,bsx_cosave_handle h)->int {
            try { return instance_ && instance_->ready(p,h); } catch(...) { return 0; }
        }};
    worker_=std::thread([this]{worker();});
}
CoSave::~CoSave() {
    { std::lock_guard<std::recursive_mutex> lock(gate_); stopping_=true; jobs_.clear(); wake_.notify_all(); }
    worker_.join();
    if(instance_==this) instance_=nullptr;
}
void CoSave::log(const std::string& message) noexcept { try { options_.log("CoSave: "+message); } catch(...) {} }
void CoSave::trace_log(const std::string& message) noexcept {
    if(!options_.trace) return;
    try { options_.log("CoSave trace: "+message); } catch(...) {}
}
bool CoSave::on_thread() const { return game_thread_!=std::thread::id{} && game_thread_==std::this_thread::get_id(); }
void CoSave::bind_thread() {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(game_thread_==std::thread::id{}) game_thread_=std::this_thread::get_id();
}
bsx_result CoSave::add(bsx_plugin* plugin,const char* name,const bsx_cosave_callbacks* cb,bsx_cosave_handle* out) {
    if(out) *out=0;
    const auto suffix=component(name,64);
    if(!plugin || !out || !cb || cb->struct_size<sizeof(*cb) || !cb->save || !cb->load || suffix.empty()) return BSX_E_ARGS;
    std::lock_guard<std::recursive_mutex> lock(gate_);
    const auto owner=options_.owner(plugin);
    if(owner.empty() || registrations_.size()>=registration_limit) return BSX_E_UNAVAILABLE;
    const auto full=owner+"--"+suffix;
    for(const auto& [id,r]:registrations_) if(r->name==full) return BSX_E_ARGS;
    auto r=std::make_shared<Registration>();
    r->plugin=plugin; r->callbacks=*cb; r->name=full; r->handle=++next_handle_;
    registrations_[r->handle]=r; *out=r->handle;
    if(active_) request_late(r);
    return BSX_OK;
}
void CoSave::request_late(const std::shared_ptr<Registration>& r) {
    r->requested=token_;
    if(!fingerprint_valid_ && !busy_ && jobs_.empty()) {
        deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}});
        return;
    }
    Job job{Job::late}; job.target=active_target_; job.token=token_;
    job.registrations.push_back(r);
    enqueue(std::move(job));
}
bsx_result CoSave::remove(bsx_plugin* p,bsx_cosave_handle h) {
    std::lock_guard<std::recursive_mutex> lock(gate_); // also drains any callback on another thread
    const auto it=registrations_.find(h);
    if(it==registrations_.end() || it->second->plugin!=p) return BSX_E_NOT_FOUND;
    it->second->active=false; registrations_.erase(it); return BSX_OK;
}
bool CoSave::ready(bsx_plugin* p,bsx_cosave_handle h) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    const auto it=registrations_.find(h);
    return active_ && it!=registrations_.end() && it->second->plugin==p && it->second->delivered==token_;
}
void CoSave::target(Write& w,const cosave::Target& t) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    w.pair.reset(); // the next native partition needs a fresh pair witness
    if(t.slot!=w.slot || (w.epoch && (w.target.key()!=t.key() || w.target.directory!=t.directory)) ||
       (!epochs_.count(t.key()) && epochs_.size()>=256)) {
        w.failed=true; return;
    }
    if(!w.epoch) { w.target=t; w.epoch=++epochs_[t.key()]; }
}
void CoSave::begin_write(Write& w) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    w.seq=++save_seq_; w.token=token_;
    // On the FRAME thread publish() snapshots directly. From another thread (manual saves on
    // 1.0.0.3576) the next FRAME takes the snapshot that publish() then uses.
    if(!on_thread()) snapshot_wanted_=true;
}
void CoSave::snapshot(std::vector<Blob>& out) {
    // Caller holds gate_ on the FRAME thread with in_callback_ set.
    out.clear();
    std::vector<std::shared_ptr<Registration>> owners;
    for(const auto& [id,r]:registrations_) owners.push_back(r);
    for(const auto& r:owners) {
        if(!r->active || r->delivered!=token_ || !options_.alive(r->plugin)) continue;
        Writer writer;
        bsx_cosave_writer api{sizeof(api),BSX_COSAVE_MAX_BYTES,&writer,Writer::write};
        struct Call { Registration* r; bsx_cosave_writer* w; int result{}; } call{r.get(),&api};
        const bool ok=options_.invoke(r->plugin,[](void* p) {
            auto& c=*static_cast<Call*>(p); c.result=c.r->callbacks.save(c.r->callbacks.user,c.w);
        },&call);
        if(ok && call.result && writer.written && !writer.invalid && r->active)
            out.push_back({r,std::move(writer.bytes)});
        else log("snapshot discarded for "+r->name);
    }
}
void CoSave::publish(Write& w) {
    std::unique_lock<std::recursive_mutex> lock(gate_);
    const bool already_published = w.published;
    w.published = true;
    const bool frame_thread = on_thread();
    if (!frame_thread || !already_published) w.blobs.clear();
    // Off the FRAME thread, wait briefly for the snapshot the next FRAME takes. Only this save
    // thread waits; the FRAME thread never waits for it.
    if (!frame_thread && w.seq && !w.failed && w.epoch && active_ && snapshot_seq_ < w.seq)
        snapshot_ready_.wait_for(lock, std::chrono::milliseconds(snapshot_wait_ms),
                                 [&] { return snapshot_seq_ >= w.seq || !active_; });
    // A save that started before a load must not publish the newly loaded save's state (for
    // example the snapshot a later save asked for) into the slot it started on.
    if(!w.token) w.token=token_; // FRAME publication without an observed save start
    const bool reloaded = w.token != token_;
    const bool have_snapshot = frame_thread || (w.seq && snapshot_seq_ >= w.seq && snapshot_token_ == token_);
    if (w.failed || !w.epoch || !active_ || (frame_thread && in_callback_) || !have_snapshot || reloaded) {
        w.blobs.clear();
        // Name each failed condition: the in-game log is the only witness of which one it was.
        std::string why;
        const auto add = [&why](const std::string& reason) { why += why.empty() ? "" : ", "; why += reason; };
        if (w.refused) add("an earlier partition of this save was refused");
        else if (w.failed) add("native write did not match the save slot");
        if (reloaded) add("a save load or reset happened after this save started");
        if (!w.epoch) add("no native slot write seen");
        if (!active_) add("no co-save slot active (the loaded save was not witnessed)");
        if (frame_thread && in_callback_) add("nested callback");
        if (!have_snapshot)
            add(w.seq ? "no FRAME snapshot within " + std::to_string(snapshot_wait_ms) + " ms of an off-thread save starting"
                      : "off the FRAME thread with no save start seen");
        w.failed = w.refused = true;
        log("publication refused: " + why + "; slot" + std::to_string(w.slot));
        return;
    }
    // Defer opening the native save pair until finish(), after both partitions
    // of a brand-new slot exist and no native write handles stay open in between.
    if (!frame_thread) {
        w.blobs = snapshot_; // copies; a later partition of the same save reuses the same snapshot
        log("snapshot slot" + std::to_string(w.slot) + " from the FRAME before an off-thread save, owners=" +
            std::to_string(w.blobs.size()));
        return;
    }
    if (already_published && !w.blobs.empty()) {
        log("snapshot slot" + std::to_string(w.slot) + " reused on FRAME thread, owners=" +
            std::to_string(w.blobs.size()));
        return;
    }
    in_callback_ = true;
    struct Reset { bool& flag; ~Reset() { flag = false; } } reset{in_callback_};
    snapshot(w.blobs);
    log("snapshot slot" + std::to_string(w.slot) + " on FRAME thread, owners=" + std::to_string(w.blobs.size()));
}
void CoSave::finish(Write& w,bool success) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(!w.published) return; // empty true is not a save
    if(!success || w.failed || !w.epoch || epochs_[w.target.key()]!=w.epoch) {
        log("publication not committed: native failure/ambiguous transaction; previous co-save retained"); return;
    }
    if(w.blobs.empty()) { log("nothing to commit for slot"+std::to_string(w.slot)+": no plugin wrote co-save data"); return; }
    try {
        w.pair=cosave::Pair::open(w.target);
        if(!w.pair || !w.pair->stable(w.target)) {
            log("publication not committed: native failure/ambiguous transaction; previous co-save retained"); return;
        }
        Job job{Job::save}; job.target=w.target; job.epoch=w.epoch; job.token=w.token;
        job.pair=std::move(w.pair); job.blobs=std::move(w.blobs); enqueue(std::move(job));
    } catch(const std::exception& e) {
        log(std::string("publication not committed: ")+e.what()+"; previous co-save retained");
    }
}
void CoSave::invalidate() {
    ++token_; active_=false; queued_=accepted_=load_job_=loaded_=world_=false;
    fingerprint_valid_=false; read_mask_=0; slot_=UINT32_MAX; saved_generation_=0;
    pending_pair_.reset(); pending_target_={}; active_target_={}; deliveries_.clear(); reset_pending_=true;
    snapshot_.clear(); snapshot_wanted_=false; snapshot_ready_.notify_all();
    load_started_=std::chrono::steady_clock::now();
}
std::uint64_t CoSave::begin_load(std::uint32_t slot) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(queued_ || accepted_)
        log("a new load call ("+(slot==UINT32_MAX?std::string("not a local load"):"slot"+std::to_string(slot))+
            ") replaced the queued load of slot"+std::to_string(slot_));
    invalidate(); unresolved_save_=true; slot_=slot;
    if(options_.trace) trace_log("begin_load token="+std::to_string(token_)+" requested_slot="+
              (slot==UINT32_MAX?std::string("none"):std::to_string(slot)));
    return token_;
}
void CoSave::queued_load(std::uint64_t token,std::uint32_t slot,std::uint64_t key) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(token!=token_ || !cosave::valid_slot(slot) || (slot_!=UINT32_MAX && slot_!=slot)) {
        if(options_.trace) trace_log("queued_load rejected token_match="+std::to_string(token==token_?1:0)+
                  " valid_slot="+std::to_string(cosave::valid_slot(slot)?1:0)+
                  " requested_slot="+(slot_==UINT32_MAX?std::string("none"):std::to_string(slot_))+
                  " effective_slot="+std::to_string(slot));
        return;
    }
    queued_=true; slot_=slot; key_=key; queue_load();
    if(options_.trace) trace_log("queued_load accepted token="+std::to_string(token)+" slot="+std::to_string(slot)+
              " read_mask="+std::to_string(read_mask_)+" load_job="+std::to_string(load_job_?1:0));
    log("queued local load slot"+std::to_string(slot));
}
void CoSave::load_return(std::uint64_t token,bool ok) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(options_.trace) trace_log("load_return token="+std::to_string(token)+" current_token="+std::to_string(token_)+
              " ok="+std::to_string(ok?1:0)+" queued="+std::to_string(queued_?1:0)+
              " slot="+(slot_==UINT32_MAX?std::string("none"):std::to_string(slot_)));
    if(token!=token_) {
        log("load call returned after its load was reset during the call; no slot active");
        return;
    }
    if(!ok) { invalidate(); unresolved_save_=true; log("load call failed or was not a local load; no slot active"); return; }
    accepted_=true; queue_load();
}
std::pair<std::uint64_t,std::shared_ptr<cosave::Pair>> CoSave::reading(const cosave::Target& t) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(active_ || !queued_ || t.slot!=slot_ || load_job_ || saved_generation_) {
        if(options_.trace) trace_log("reading skipped slot="+std::to_string(t.slot)+
                  " expected_slot="+(slot_==UINT32_MAX?std::string("none"):std::to_string(slot_))+
                  " active="+std::to_string(active_?1:0)+" queued="+std::to_string(queued_?1:0)+
                  " load_job="+std::to_string(load_job_?1:0)+" saved_gen="+std::to_string(saved_generation_));
        return {};
    }
    if(!pending_pair_) { pending_target_=t; pending_pair_=cosave::Pair::open(t); }
    if(pending_target_.directory!=t.directory || pending_target_.key()!=t.key()) {
        const auto text=[](const std::filesystem::path& p) {
            const auto u=p.u8string(); return std::string(reinterpret_cast<const char*>(u.c_str()),u.size()); };
        log("native read of slot"+std::to_string(t.slot)+" names another save folder ("+text(pending_target_.directory)+
            " then "+text(t.directory)+"); no slot active");
        invalidate(); unresolved_save_=true; return {};
    }
    if(options_.trace) trace_log("reading accepted token="+std::to_string(token_)+" slot="+std::to_string(t.slot));
    return {token_,pending_pair_};
}
void CoSave::read_result(std::uint64_t token,unsigned mask,bool ok) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(!token || token!=token_) {
        if(options_.trace) trace_log("read_result ignored token_match="+std::to_string(token && token==token_?1:0)+" mask="+std::to_string(mask));
        return;
    }
    const bool stable = ok && pending_pair_ && pending_pair_->stable(pending_target_);
    if(!stable) {
        if(options_.trace) trace_log("read_result failed token="+std::to_string(token)+" mask="+std::to_string(mask)+" ok="+std::to_string(ok?1:0));
        invalidate(); unresolved_save_=true; log("native read failed or its files changed; no slot active"); return;
    }
    read_mask_|=mask; queue_load();
    if(options_.trace) trace_log("read_result ok token="+std::to_string(token)+" mask="+std::to_string(mask)+
              " read_mask="+std::to_string(read_mask_)+" load_job="+std::to_string(load_job_?1:0));
}
void CoSave::queue_load() {
    if(!queued_ || !accepted_ || read_mask_!=3 || !pending_pair_ || load_job_) return;
    Job job{Job::load}; job.target=pending_target_; job.token=token_; job.pair=std::move(pending_pair_);
    for(const auto& [id,r]:registrations_) { r->requested=token_; job.registrations.push_back(r); }
    load_job_=true; enqueue(std::move(job));
}
void CoSave::deleted(const cosave::Target& t) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(!epochs_.count(t.key()) && epochs_.size()>=256) { log("delete refused: target capacity"); return; }
    Job job{Job::erase}; job.target=t; job.epoch=++epochs_[t.key()];
    if(t.key()==pending_target_.key() || (active_ && t.key()==active_target_.key())) {
        log("slot"+std::to_string(t.slot)+" deleted by the game; no slot active"); invalidate();
    }
    enqueue(std::move(job));
}
void CoSave::event(std::uint32_t event,const void* data) {
    std::lock_guard<std::recursive_mutex> lock(gate_);
    if(event==BSX_EVENT_FRAME) { bind_thread(); frame(); }
    else if(event==BSX_EVENT_SAVE_LOAD && data) {
        const auto& e=*static_cast<const bsx_save_load_event*>(data);
        if(e.struct_size>=sizeof(e) && !(e.flags&BSX_EVENT_FLAG_REPLAYED)) {
            if(options_.trace) trace_log("event SAVE_LOAD slot="+std::to_string(e.argument)+
                      " queued="+std::to_string(queued_?1:0)+" accepted="+std::to_string(accepted_?1:0));
            if(queued_) log("SAVE_LOAD event after the queued load of slot"+std::to_string(slot_)+"; that load is dropped");
            invalidate(); unresolved_save_=true;
        }
    }
    else if(event==BSX_EVENT_TITLE_SCREEN) {
        // RootTitle ticks every frame, including after a cold LoadSlot (PF-068).
        // Leave the pending load and its unresolved flag intact until completion.
        const bool established = active_ || world_ || saved_generation_;
        if(!established && (queued_ || accepted_ || !unresolved_save_)) return;
        if(options_.trace) trace_log("event TITLE_SCREEN active="+std::to_string(active_?1:0)+
                      " world="+std::to_string(world_?1:0)+" saved_gen="+std::to_string(saved_generation_)+
                      " unresolved_save="+std::to_string(unresolved_save_?1:0));
        if(established) {
            log("title screen; no slot active");
            invalidate();
        }
        unresolved_save_=false;
    }
    else if(event==BSX_EVENT_SAVE_LOADED && data) {
        const auto& e=*static_cast<const bsx_save_loaded_event*>(data);
        const bool same_key = (e.struct_size>=sizeof(e)) && (e.key==key_);
        if(options_.trace && e.struct_size>=sizeof(e))
            trace_log("event SAVE_LOADED gen="+std::to_string(e.generation)+" slot="+std::to_string(e.argument)+
                      " expected_slot="+(slot_==UINT32_MAX?std::string("none"):std::to_string(slot_))+
                      " queued="+std::to_string(queued_?1:0)+" accepted="+std::to_string(accepted_?1:0)+
                      " same_key="+std::to_string(same_key?1:0)+" read_mask="+std::to_string(read_mask_)+
                      " load_job="+std::to_string(load_job_?1:0));
        if(e.struct_size>=sizeof(e) && queued_ && accepted_ && e.argument==slot_ && same_key) saved_generation_=e.generation;
        else {
            if(e.struct_size>=sizeof(e))
                log("SAVE_LOADED slot"+std::to_string(e.argument)+" does not match the witnessed load ("+
                    (queued_?"queued slot"+std::to_string(slot_):std::string("no queued load"))+
                    (accepted_?"":", load call not accepted")+(same_key?"":", key differs")+"); no slot active");
            invalidate(); unresolved_save_=true;
        }
    } else if(event==BSX_EVENT_WORLD_READY && data) {
        const auto& e=*static_cast<const bsx_world_ready_event*>(data);
        if(e.struct_size<sizeof(e)) return;
        if(options_.trace) trace_log("event WORLD_READY gen="+std::to_string(e.generation)+" follows_save="+std::to_string(e.follows_save?1:0)+
                  " saved_gen="+std::to_string(saved_generation_)+" active="+std::to_string(active_?1:0)+
                  " unresolved_save="+std::to_string(unresolved_save_?1:0)+" queued="+std::to_string(queued_?1:0)+
                  " load_job="+std::to_string(load_job_?1:0));
        if(e.follows_save) {
            if(!saved_generation_ || saved_generation_!=e.generation) {
                log("WORLD_READY generation "+std::to_string(e.generation)+" does not follow a witnessed SAVE_LOADED; no slot active");
                invalidate(); unresolved_save_=true; return;
            }
            unresolved_save_=false;
            world_=true;
            if(!load_job_) { // No witnessed pair: initialize defaults, never expose old data.
                loaded_=true; active_target_=pending_target_; fingerprint_valid_=false;
                log("loaded slot has no complete native read witness; no data");
                for(const auto& [id,r]:registrations_) { r->requested=token_; deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}}); }
                pending_pair_.reset();
            }
        } else {
            // Travel and character switches preserve both established slots
            // and pending save loads, including a worker still preparing delivery.
            if(active_ || world_ || queued_ || accepted_ || saved_generation_) return;
            if(unresolved_save_) {
                log("WORLD_READY without a save load after an unresolved save load; no slot active");
                invalidate(); unresolved_save_=true; return;
            }
            invalidate(); world_=loaded_=true;
            for(const auto& [id,r]:registrations_) { r->requested=token_; deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}}); }
        }
        frame();
    }
}
void CoSave::frame() {
    if(!on_thread() || in_callback_) return;
    in_callback_=true;
    struct Reset { bool& flag; ~Reset(){flag=false;} } reset{in_callback_};
    if(pending_pair_ && std::chrono::steady_clock::now()-load_started_>std::chrono::seconds(30)) {
        invalidate(); unresolved_save_=true; log("native read witness expired");
    }
    if(reset_pending_) {
        reset_pending_=false;
        const auto token=token_;
        std::vector<std::shared_ptr<Registration>> owners;
        for(const auto& [id,r]:registrations_) owners.push_back(r);
        for(const auto& r:owners) {
            if(token!=token_) break;
            // Retry only owners that were still loading. Another PENDING
            // would clear data already delivered to a ready registration.
            if(!r->active || r->reset_token==token || r->delivered==token) continue;
            if(!options_.alive(r->plugin)) {
                if(options_.loading && options_.loading(r->plugin)) reset_pending_=true;
                continue;
            }
            bsx_cosave_reader reader{sizeof(reader),BSX_COSAVE_PENDING,nullptr,0};
            struct Call { Registration* r; bsx_cosave_reader* reader; } call{r.get(),&reader};
            r->reset_token=token;
            options_.invoke(r->plugin,[](void* p) { auto& c=*static_cast<Call*>(p); c.r->callbacks.load(c.r->callbacks.user,c.reader); },&call);
        }
        if(token!=token_) return;
    }
    if(!world_ || !loaded_) return;
    active_=true;
    for(const auto& [id,r]:registrations_) if(r->requested!=token_) request_late(r);
    auto work=std::move(deliveries_); deliveries_.clear();
    const auto token=token_;
    for(std::size_t idx = 0; idx < work.size(); ++idx) {
        auto& d = work[idx];
        auto& r=*d.owner;
        if(token!=token_) break;
        if(!r.active) continue;
        if(!options_.alive(r.plugin)) {
            if(options_.loading && options_.loading(r.plugin)) deliveries_.push_back(std::move(d));
            continue;
        }
        bsx_cosave_reader reader{sizeof(reader),d.data.status,d.data.bytes.data(),static_cast<std::uint32_t>(d.data.bytes.size())};
        struct Call { Registration* r; bsx_cosave_reader* reader; } call{&r,&reader};
        if(options_.invoke(r.plugin,[](void* p) { auto& c=*static_cast<Call*>(p); c.r->callbacks.load(c.r->callbacks.user,c.reader); },&call) && token==token_)
            r.delivered=token;
    }
    if(snapshot_wanted_ && active_ && token==token_) {
        snapshot_wanted_=false;
        snapshot(snapshot_);
        snapshot_seq_=save_seq_; snapshot_token_=token_;
        snapshot_ready_.notify_all();
    }
}
void CoSave::enqueue(Job job) {
    if(job.kind==Job::erase) {
        // Tombstones cannot be dropped by a full data queue. At most one erase
        // per bounded target remains, and it cancels that target's queued writes.
        jobs_.erase(std::remove_if(jobs_.begin(),jobs_.end(),[&](const auto& old) {
            return old.target.key()==job.target.key(); }),jobs_.end());
        jobs_.push_front(std::move(job)); wake_.notify_one(); return;
    }
    if(jobs_.size()>=queue_limit) {
        log("worker queue full; operation refused");
        if(job.kind==Job::load) { loaded_=true; fingerprint_valid_=false; active_target_={};
            for(auto& r:job.registrations) deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}}); }
        else if(job.kind==Job::late) {
            for(auto& r:job.registrations) deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}}); }
        return;
    }
    jobs_.push_back(std::move(job)); wake_.notify_one();
}
void CoSave::worker() {
    for(;;) {
        Job job{Job::save};
        {
            std::unique_lock<std::recursive_mutex> lock(gate_);
            wake_.wait(lock,[this]{return stopping_ || !jobs_.empty();});
            if(stopping_) return;
            job=std::move(jobs_.front()); jobs_.pop_front(); busy_=true;
        }
        try { run(job); }
        catch(const std::exception& e) {
            log(e.what());
            std::lock_guard<std::recursive_mutex> lock(gate_);
            if(job.kind==Job::load && job.token==token_) {
                loaded_=true; fingerprint_valid_=false; active_target_={};
                for(auto& r:job.registrations) deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}});
            } else if(job.kind==Job::late && job.token==token_) {
                for(auto& r:job.registrations) deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}});
            }
        }
        job.pair.reset(); // idle includes releasing native read handles
        { std::lock_guard<std::recursive_mutex> lock(gate_); busy_=false; idle_.notify_all(); }
    }
}
void CoSave::run(Job& job) {
    if(job.kind==Job::erase) {
        std::lock_guard<std::recursive_mutex> lock(gate_);
        if(epochs_[job.target.key()]==job.epoch) store_.erase(job.target);
        return;
    }
    if(job.kind==Job::late) {
        // A save already in the worker queue can change the matching digest.
        // Resolve it in queue order, without ever restoring a stale active slot.
        std::lock_guard<std::recursive_mutex> lock(gate_);
        if(job.token!=token_) return;
        if(!fingerprint_valid_) {
            for(auto& r:job.registrations) deliveries_.push_back({r,{BSX_COSAVE_MISSING,{}}});
            return;
        }
        job.target=active_target_;
        job.fingerprint=active_fingerprint_;
    }
    if(job.pair) job.fingerprint=job.pair->fingerprint(job.target);
    if(job.kind==Job::save) {
        std::vector<std::pair<Blob*,std::filesystem::path>> temporary_files;
        unsigned committed=0;
        for(auto& blob:job.blobs) {
            { std::lock_guard<std::recursive_mutex> lock(gate_);
              if(epochs_[job.target.key()]!=job.epoch) return;
              if(!blob.owner->active || !options_.alive(blob.owner->plugin)) continue; }
            const auto temporary=store_.write_temp(job.target,blob.owner->name,job.fingerprint,blob.bytes);
            temporary_files.emplace_back(&blob,temporary);
        }
        // Rehash after every temporary is flushed/closed, before publishing any
        // owner. Metadata alone is not a fingerprint.
        if(job.pair->fingerprint(job.target)!=job.fingerprint) {
            log("native fingerprint changed before commit; temporary files ignored"); return;
        }
        for(const auto& [blob,temporary]:temporary_files) {
            std::lock_guard<std::recursive_mutex> lock(gate_);
            if(epochs_[job.target.key()]!=job.epoch || !blob->owner->active || !options_.alive(blob->owner->plugin) ||
               !job.pair->stable(job.target)) {
                std::error_code ec; std::filesystem::remove(temporary,ec); continue;
            }
            store_.commit(temporary);
            // Only a committed save for this world and its own native folder
            // advances late reads. A new game acquires its first slot here.
            if(!committed && active_ && job.token==token_ &&
               ((!saved_generation_ && active_target_.account.empty()) ||
                (job.target.key()==active_target_.key() && job.target.directory==active_target_.directory))) {
                active_target_=job.target; active_fingerprint_=job.fingerprint; fingerprint_valid_=true;
            }
            ++committed;
        }
        if(committed) log("committed slot"+std::to_string(job.target.slot)+", owners="+std::to_string(committed));
        else log("write cancelled or native files replaced; no co-save committed");
    } else {
        std::vector<Delivery> result;
        for(auto& r:job.registrations) {
            auto data=store_.load(job.target,r->name,job.fingerprint);
            if(data.status==BSX_COSAVE_MISMATCH) log("fingerprint/corruption mismatch for "+r->name+"; no data");
            result.push_back({r,std::move(data)});
        }
        std::lock_guard<std::recursive_mutex> lock(gate_);
        if(job.token!=token_) { log("read of slot"+std::to_string(job.target.slot)+" finished after a newer load; dropped"); return; }
        log("read slot"+std::to_string(job.target.slot)+", owners="+std::to_string(result.size()));
        if(job.kind==Job::load) {
            active_target_=job.target; active_fingerprint_=job.fingerprint; fingerprint_valid_=true; loaded_=true;
        }
        for(auto& delivery:result) deliveries_.push_back(std::move(delivery));
    }
}
void CoSave::wait_idle() {
    std::unique_lock<std::recursive_mutex> lock(gate_);
    idle_.wait(lock,[this]{return jobs_.empty()&&!busy_;});
}
}
