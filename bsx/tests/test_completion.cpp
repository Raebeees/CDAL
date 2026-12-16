// Synthetic correlation/state tests. They do not establish that a native game hook fires.
#include "../src/completion_state.hpp"
#include "../src/cosave_native.hpp"
#include <cstdio>

static int failures;
#define CHECK(c) do { if (!(c)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #c); ++failures; } } while (0)
using bsx::CompletionPlayer;
using bsx::CompletionSlot;
using bsx::CompletionState;
constexpr CompletionPlayer player{100, 200, 300};
constexpr CompletionPlayer other{101, 201, 301};
constexpr CompletionSlot absent{true, false, 0, 0, 0};
constexpr CompletionSlot item{true, true, 12, 0x12345678, 1};
constexpr CompletionSlot replacement{true, true, 13, 0x87654321, 2};

static_assert(BSX_API_VERSION >= 3); // completion ABI and behavior remain API 2
static_assert(BSX_EVENT_PLUGINS_LOADED == 1 && BSX_EVENT_FRAME == 2 && BSX_EVENT_SAVE_LOAD == 3 &&
              BSX_EVENT_EQUIP == 4 && BSX_EVENT_UNEQUIP == 5);
static_assert(sizeof(bsx_save_loaded_event) == 32 && sizeof(bsx_equipment_applied_event) == 64);
static_assert(offsetof(bsx_equipment_applied_event, item_word0) == 40);

namespace {
bool old_layout = false, r13_camera_layout = false, stored_layout = true, valid_shape = true, layout_3663 = false;
std::uint64_t bad_terminal = 0;
std::uint32_t missing_layout_id = 0;
cdal_result layout_value(std::uint32_t id, std::uint64_t* out) {
    switch (id) {
    case CDAL_ID_UIGamePlayControl_Phase: *out = old_layout ? 0x26F : 0x281; break;
    case CDAL_ID_UIObject_Script: *out = old_layout ? 0xD8 : 0xE0; break;
    case CDAL_ID_UIObjectData_Parent: *out = old_layout ? 0x58 : 0x70; break;
    case CDAL_ID_ClientInputActorComponent_BlockFlags: *out = old_layout ? 0x168 : 0x178; break;
    case CDAL_ID_ClientInputActorComponent_PlayerInputMode: *out = old_layout ? 5 : 8; break;
    // Moved on 1.0.0.3663; the same before it.
    case CDAL_ID_LoadingManager_Progress: *out = layout_3663 ? 0x24C : 0x15C; break;
    case CDAL_ID_LoadingManager_BlockingActorCount: *out = layout_3663 ? 0x288 : 0x230; break;
    case CDAL_ID_LoadingManager_ActorManager: *out = layout_3663 ? 0x1A8 : 0xB8; break;
    case CDAL_ID_PlayerCameraComponent_Script: *out = layout_3663 ? 0x370 : 0x340; break;
    case CDAL_ID_LoadingManager_TerminalState: *out = bad_terminal ? bad_terminal : layout_3663 ? 0x19 : 0x18; break;
    default: return CDAL_E_UNKNOWN_ID;
    }
    return CDAL_OK;
}
std::uintptr_t layout_address(std::uint32_t) { return 0x1000; }
int layout_supports(std::uint32_t id, int) { return stored_layout && id != missing_layout_id; }
cdal_result layout_original(std::uintptr_t, void* to, size_t n, std::uint32_t*) {
    const unsigned char old_bytes[10]{0x4c,0x89,0x65,0xf0,0x48,0x8d,0x4d,0xf0,0,0};
    const unsigned char new_bytes[10]{0x4c,0x89,0x74,0x24,0x50,0x48,0x8d,0x4c,0x24,0x50};
    const unsigned char r13_bytes[10]{0x4c,0x89,0x6c,0x24,0x50,0x48,0x8d,0x4c,0x24,0x50};
    std::memcpy(to, old_layout ? old_bytes : (r13_camera_layout ? r13_bytes : new_bytes), n);
    if (!valid_shape) static_cast<unsigned char*>(to)[0] = 0;
    return CDAL_OK;
}
cdal_result cosave_original(std::uintptr_t, void* to, size_t n, std::uint32_t*) {
    const unsigned char old_bytes[7]{0,0x4c,0x8b,0xfa,0x4c,0x8b,0xe9};
    const unsigned char new_bytes[7]{0x4c,0x8b,0xe2,0x4c,0x8b,0xe9,0x48};
    std::memcpy(to, old_layout ? old_bytes : new_bytes, n);
    if (!valid_shape) static_cast<unsigned char*>(to)[0] = 0xff;
    return CDAL_OK;
}
}
void test_cosave_entry() {
    // Synthetic entries. A direct jump can go in either direction. A call,
    // wrong destination or unverified lookup cannot supply a second ABI.
    static std::uintptr_t entry=0x2000, body=0x3000;
    static cdal_status status=CDAL_STATUS_RESOLVED;
    static unsigned char opcode=0xe9;
    static int delta=0;
    static bool readable=true, available=true;
    const auto select=[] {
        return bsx::cosave_body_unavailable(layout_supports,
            [](std::uint32_t const* ids,std::uint32_t n,char*,std::size_t) {
                CHECK(n==1 && *ids==CDAL_ID_SaveLoad_RequestLoadSlot);
                return available ? CDAL_OK : CDAL_E_UNKNOWN_ID;
            },
            [](std::uint32_t id,cdal_entry_info* out) {
                CHECK(out->struct_size==sizeof *out);
                out->ok=1; out->status=status; out->kind=CDAL_KIND_FUNCTION;
                out->address=id==CDAL_ID_SaveGame_LoadSlot ? entry : body;
                return CDAL_OK;
            },
            [](std::uintptr_t at,void* to,std::size_t n,std::uint32_t*) {
                CHECK(at==entry && n==5);
                if(!readable || n!=5) return CDAL_E_ARGS;
                auto* bytes=static_cast<unsigned char*>(to);
                bytes[0]=opcode;
                const auto rel=static_cast<std::int32_t>(body-entry-n)+delta;
                std::memcpy(bytes+1,&rel,sizeof rel);
                return CDAL_OK;
            });
    };
    CHECK(!select());
    body=0x1000; status=CDAL_STATUS_VERIFIED; CHECK(!select());
    missing_layout_id=CDAL_ID_SaveLoad_RequestLoadSlot; CHECK(select()); missing_layout_id=0;
    available=false; CHECK(select()); available=true;
    readable=false; CHECK(select()); readable=true;
    opcode=0xe8; CHECK(select()); opcode=0xe9;
    ++delta; CHECK(select()); --delta;
    status=CDAL_STATUS_ADAPTED; CHECK(select());
    status=CDAL_STATUS_SCANNED; CHECK(select());
    status=CDAL_STATUS_RESOLVED;
    body=entry; CHECK(select());
    body=0; CHECK(select());
}
void test_layouts() {
    test_cosave_entry();
    bsx::CompletionLayout layout{};
    const auto load = [&](const char* name, bool matched = true) {
        return bsx::completion_layout(name, matched, layout, layout_value, layout_address, layout_original, layout_supports);
    };
    old_layout = true;
    CHECK(load("1.0.0.2976"));
    CHECK(layout.ui_phase == 0x26F && layout.ui_script == 0xD8 && layout.ui_parent == 0x58 &&
          layout.input_flags == 0x168 && layout.input_mode == 5 && layout.legacy_ui && !layout.camera_on_stack);
    old_layout = false;
    for (const auto* name : {"1.0.0.3392", "1.0.0.3424", "1.0.0.3446", "1.0.0.3460", "1.0.0.3462", "future-data"}) {
        CHECK(load(name));
        CHECK(layout.ui_phase == 0x281 && layout.input_mode == 8 && !layout.legacy_ui && layout.camera_on_stack);
        CHECK(layout.loading_progress == 0x15C && layout.loading_blocks == 0x230 && layout.loading_terminal == 0x18 &&
              layout.loading_actor_manager == 0xB8 && layout.camera_script == 0x340);
        CHECK(!load(name, false));
    }
    // 1.0.0.3663 moved the loading fields and the camera script, and finishes at progress 0x19.
    layout_3663 = true;
    CHECK(load("1.0.0.3663"));
    CHECK(layout.loading_progress == 0x24C && layout.loading_blocks == 0x288 && layout.loading_terminal == 0x19 &&
          layout.loading_actor_manager == 0x1A8 && layout.camera_script == 0x370 && layout.camera_on_stack);
    layout_3663 = false;
    // 1.0.0.3999 stores r13 at [rsp+0x50] in PlayerCameraComponent::AfterApply instead of r14.
    r13_camera_layout = true; layout_3663 = true;
    CHECK(load("1.0.0.3999") && layout.camera_on_stack);
    r13_camera_layout = false; layout_3663 = false;
    bad_terminal = 0x100; CHECK(!load("future-data")); bad_terminal = 0; // a u8 progress value
    stored_layout = false; CHECK(!load("future-data")); stored_layout = true;
    for (auto id : {CDAL_ID_UIGamePlayControl_Phase, CDAL_ID_UIObject_Script, CDAL_ID_UIObjectData_Parent,
                   CDAL_ID_ClientInputActorComponent_BlockFlags, CDAL_ID_ClientInputActorComponent_PlayerInputMode,
                   CDAL_ID_PlayerCameraComponent_AfterApply, CDAL_ID_LoadingManager_Progress,
                   CDAL_ID_LoadingManager_BlockingActorCount, CDAL_ID_LoadingManager_ActorManager,
                   CDAL_ID_PlayerCameraComponent_Script, CDAL_ID_LoadingManager_TerminalState}) {
        missing_layout_id = id; CHECK(!load("future-data"));
    }
    missing_layout_id = 0; valid_shape = false; CHECK(!load("future-data")); valid_shape = true;
    // Co-save uses the same stored-data rule, without inspecting the build label.
    bool legacy = false;
    const auto cosave = [&](bool matched = true) {
        return bsx::cosave_contract(matched, legacy, layout_supports, layout_address, cosave_original);
    };
    old_layout = true; CHECK(!cosave() && legacy);
    old_layout = false; CHECK(!cosave() && !legacy);
    CHECK(std::strcmp(cosave(false), "co-save contracts not checked") == 0);
    for (auto id : bsx::cosave_ids) { missing_layout_id = id; CHECK(cosave()); }
    missing_layout_id = 0; valid_shape = false; CHECK(cosave()); valid_shape = true;
}

void witnesses(CompletionState& s, std::uint64_t frame, CompletionPlayer p = player) {
    s.witness(false, p.actor, frame);
    s.witness(true, p.actor, frame);
}
void ready(CompletionState& s) {
    s.begin(400, 500);
    s.tick(400, true);
    witnesses(s, 10);
    CHECK(!s.frame(player, 600, true, true, 11).saved); // subscribing in an existing world is not a save
}
void test_save() {
    CompletionState s;
    s.begin(400, 500);
    s.save_queued(400, 500, 77, 9);
    s.ui_open(700);
    s.tick(400, true);
    witnesses(s, 10); // input/camera while UI is open are not readiness witnesses
    CHECK(!s.frame(player, 600, true, true, 11).saved);
    s.ui_closed(700);
    s.field_success(600);
    CHECK(!s.frame(player, 600, true, true, 11).saved);
    s.witness(false, player.actor, 11);
    s.witness(true, other.actor, 11);
    CHECK(!s.frame(player, 600, true, true, 12).saved); // wrong camera target
    witnesses(s, 12);
    CHECK(!s.frame(player, 601, true, true, 13).saved); // local actor replaced since field success
    CHECK(!s.frame(player, 600, true, false, 13).saved); // loading control block remains
    CHECK(!s.frame(player, 600, false, true, 13).saved); // native manager no longer terminal
    auto batch = s.frame(player, 600, true, true, 13);
    CHECK(batch.saved && batch.save.key == 77 && batch.save.argument == 9 &&
          batch.save.actor == reinterpret_cast<void*>(player.actor));
    CHECK(!s.frame(player, 600, true, true, 13).saved); // once per generation

    s.begin(400, 501); // retry or travel cancels the old field/input/camera witnesses
    s.save_queued(400, 501, 88, 10);
    s.tick(400, true);
    witnesses(s, 14);
    CHECK(!s.frame(player, 600, true, true, 15).saved); // failed/no field completion
    s.field_success(600);
    CHECK(!s.frame(player, 600, true, true, 17).saved); // stale witnesses
    witnesses(s, 17);
    CHECK(s.frame(player, 600, true, true, 18).saved);

    s.begin(400, 502);
    s.save_queued(400, 501, 99, 0); // wrong invocation, not a save
    s.save_queued(401, 502, 99, 0); // wrong manager
    s.tick(400, true);
    s.field_success(600);
    witnesses(s, 18);
    CHECK(!s.frame(player, 600, true, true, 19).saved);
    s.begin(400, 503);
    s.save_queued(400, 503, 100, 7);
    s.begin(400, 504); // a follow-up request of the same, unfinished load keeps the save
    s.tick(400, false);
    s.tick(400, true);
    s.field_success(600);
    witnesses(s, 20);
    auto carried = s.frame(player, 600, true, true, 21);
    CHECK(carried.saved && carried.save.key == 100 && carried.save.argument == 7);

    s.begin(400, 506);
    s.save_queued(400, 506, 101, 0);
    s.tick(400, true); // one terminal tick with the loading UI still open (3446 trace)
    s.ui_open(900);
    s.begin(400, 507); // the follow-up still belongs to the save
    s.ui_closed(900);
    s.tick(400, true);
    s.field_success(600);
    witnesses(s, 22);
    CHECK(s.frame(player, 600, true, true, 23).saved);

    s.begin(400, 510);
    s.save_queued(400, 510, 103, 0);
    s.begin(400, 511);
    s.begin(400, 512); // only one follow-up carries the save
    s.tick(400, true);
    s.field_success(600);
    witnesses(s, 23);
    CHECK(!s.frame(player, 600, true, true, 24).saved);

    s.begin(400, 508);
    s.save_queued(400, 508, 102, 0);
    s.tick(401, true); // another manager starts over
    s.field_success(600);
    witnesses(s, 24);
    CHECK(!s.frame(player, 600, true, true, 25).saved);
}
void test_equipment() {
    CompletionState s;
    CHECK(!s.capture(player, absent, 7).generation);
    ready(s);
    CHECK(!s.capture(other, absent, 7).generation); // NPC/preview component
    const auto insert = s.capture(player, absent, 7);
    s.applied(insert, player, item, false, true); // native failure
    s.applied(insert, other, item, true, true); // actor switched during original
    s.applied(insert, {100, 200, 301}, item, true, true); // storage replaced
    s.applied(insert, player, {}, true, true); // unreadable after state
    s.applied(insert, player, {true, true, 0xFFFF, 1, 1}, true, true); // invalid record
    CHECK(s.frame(player, 600, true, true, 12).count == 0);
    s.applied(insert, player, item, true, true);
    const auto unchanged = s.capture(player, item, 7);
    s.applied(unchanged, player, item, true, true); // no committed change
    s.applied(unchanged, player, replacement, true, true);
    s.applied(s.capture(player, replacement, 7), player, absent, true, false);
    auto batch = s.frame(player, 600, true, true, 13); // menu input can be blocked after readiness latches
    CHECK(batch.count == 3);
    CHECK(batch.equipment[0].event == BSX_EVENT_EQUIP_APPLIED && batch.equipment[0].data.row == 12);
    CHECK(batch.equipment[1].data.row == 13 && batch.equipment[1].data.count == 2);
    CHECK(batch.equipment[2].event == BSX_EVENT_UNEQUIP_APPLIED && batch.equipment[2].data.item_word0 == replacement.word0);
    CHECK(batch.equipment[2].data.cause == BSX_EQUIPMENT_CAUSE_UNKNOWN && batch.equipment[2].data.reserved == 0);
    CHECK(s.frame(player, 600, true, true, 14).count == 0); // drained once
    s.applied(unchanged, player, item, true, false); // successful result but tag still present
    s.applied(s.capture(player, absent, 8), player, absent, true, false); // empty tag
    CHECK(s.frame(player, 600, true, true, 15).count == 0);

    s.applied(insert, player, item, true, true);
    s.begin(400, 501); // queued event and in-flight captures invalidated together
    s.tick(400, true);
    witnesses(s, 16);
    s.frame(player, 600, true, true, 17);
    s.applied(insert, player, item, true, true);
    CHECK(s.frame(player, 600, true, true, 18).count == 0);
    CHECK(!s.current(batch.equipment[0].data.generation, player)); // callback reentrancy starts a load

    s.applied(s.capture(player, absent, 7), player, item, true, true);
    CHECK(s.frame(other, 600, true, true, 19).count == 0); // actor switched before delivery
    ready(s);
    s.applied(s.capture(player, absent, 7), player, item, true, true);
    CHECK(s.frame(player, 600, false, true, 20).count == 0); // loading resumed before delivery

    // PF-071: EquipAck batch slot reconciliation emits equip/unequip events even when
    // InsertSlot (187) is bypassed, while skipping unchanged and already-handled tags.
    ready(s);
    const auto ack_gen = s.snapshot().generation;
    std::array<CompletionState::TaggedSlot, 64> before{};
    std::array<CompletionState::TaggedSlot, 64> after{};
    std::array<bool, 64> handled{};
    before[0] = {2, item};
    before[1] = {4, item}; // removed
    before[2] = {5, item}; // unchanged
    after[0] = {1, replacement}; // added
    after[1] = {2, replacement}; // replaced
    after[2] = {5, item}; // unchanged
    after[3] = {7, replacement}; // already handled by InsertSlot hook
    handled[7] = true;
    s.apply_slot_diff(ack_gen, player, before, 3, after, 4, handled, true);
    const auto ack_batch = s.frame(player, 600, true, true, 21);
    CHECK(ack_batch.count == 3);
    bool saw_add_1 = false, saw_replace_2 = false, saw_remove_4 = false, saw_7 = false;
    for (std::size_t i = 0; i < ack_batch.count; ++i) {
        const auto& ev = ack_batch.equipment[i];
        if (ev.data.tag == 1 && ev.event == BSX_EVENT_EQUIP_APPLIED && ev.data.row == replacement.row) saw_add_1 = true;
        if (ev.data.tag == 2 && ev.event == BSX_EVENT_EQUIP_APPLIED && ev.data.row == replacement.row) saw_replace_2 = true;
        if (ev.data.tag == 4 && ev.event == BSX_EVENT_UNEQUIP_APPLIED && ev.data.row == item.row) saw_remove_4 = true;
        if (ev.data.tag == 7) saw_7 = true;
    }
    CHECK(saw_add_1 && saw_replace_2 && saw_remove_4 && !saw_7);
    s.apply_slot_diff(ack_gen, player, before, 3, after, 4, handled, false); // failure ignored
    CHECK(s.frame(player, 600, true, true, 22).count == 0);
}
void test_ui_and_capacity() {
    CompletionState s;
    ready(s);
    s.ui_open(700);
    CHECK(!s.capture(player, absent, 7).generation);
    s.begin(400, 501); // an open loading root survives a new request
    s.tick(400, true);
    witnesses(s, 12);
    CHECK(!s.frame(player, 600, true, true, 13).saved);
    CHECK(!s.capture(player, absent, 7).generation);
    s.ui_closed(700);
    witnesses(s, 13);
    s.frame(player, 600, true, true, 14);
    const auto c = s.capture(player, absent, 7);
    for (int i = 0; i < 129; ++i) s.applied(c, player, item, true, true);
    CHECK(s.frame(player, 600, true, true, 15).count == 0); // bounded queue fails closed
    CHECK(s.report_fault() && !s.report_fault()); // one diagnostic
}
void test_split_actor_world_ready() {
    constexpr std::uintptr_t primary = 0xA100, npc = 0xB900;
    constexpr CompletionPlayer damiane{0xA200, 0x2200, 0x3200};
    // Default (verified_split_owner=false) preserves prior behavior and blocks split non-save WORLD_READY.
    {
        CompletionState s;
        s.begin(400, 500, 3);
        s.tick(400, true);
        s.world_tick(true, 10);
        s.field_success(primary);
        witnesses(s, 10, damiane);
        s.frame(damiane, primary, true, true, 11);
        CHECK(std::strcmp(s.world_ready_blocker(damiane, primary, true, true, 11, false, false),
                          "split_actor_disabled") == 0);
        CHECK(std::strcmp(s.world_ready_blocker(damiane, primary, true, true, 11, true, false),
                          "split_owner_unverified") == 0);
        CHECK(!s.world_frame(damiane, primary, true, true, 11, false).struct_size);
        // Once verified split ownership is provided, non-save WORLD_READY fires once for Damiane.
        CHECK(std::strcmp(s.world_ready_blocker(damiane, primary, true, true, 11, true, true), "none") == 0);
        const auto w = s.world_frame(damiane, primary, true, true, 11, true);
        CHECK(w.struct_size == sizeof(bsx_world_ready_event) && w.follows_save == 0 &&
              w.actor == reinterpret_cast<void*>(damiane.actor) && w.requested_stage == 3);
        // Seamless switch without a new request must not synthesize a second WORLD_READY.
        witnesses(s, 12, damiane);
        CHECK(!s.world_frame(damiane, primary, true, true, 12, true).struct_size);
    }
    // Split non-save load where the focused actor itself triggers field_success (character switch).
    {
        CompletionState s;
        s.begin(400, 501, 4);
        s.tick(400, true);
        s.world_tick(true, 20);
        s.field_success(damiane.actor);
        witnesses(s, 20, damiane);
        s.frame(damiane, primary, true, true, 21);
        const auto w = s.world_frame(damiane, primary, true, true, 21, true);
        CHECK(w.struct_size == sizeof(bsx_world_ready_event) && w.follows_save == 0 &&
              w.actor == reinterpret_cast<void*>(damiane.actor));
    }
    // Negative checks: NPC field entry, wrong witness target, stale witness, title stage, open UI, save_pending.
    {
        CompletionState s;
        s.begin(400, 502, 4);
        s.tick(400, true);
        s.world_tick(true, 30);
        s.field_success(npc);
        witnesses(s, 30, damiane);
        s.frame(damiane, primary, true, true, 31);
        CHECK(std::strcmp(s.world_ready_blocker(damiane, primary, true, true, 31, true, true),
                          "split_field_mismatch") == 0);
        CHECK(!s.world_frame(damiane, primary, true, true, 31, true).struct_size);

        // Input/camera witnesses on primary instead of focused actor must not unlock Damiane.
        s.field_success(primary);
        s.witness(false, primary, 31);
        s.witness(true, primary, 31);
        s.frame(damiane, primary, true, true, 32);
        CHECK(!s.world_frame(damiane, primary, true, true, 32, true).struct_size);

        // Title stage 2 stays excluded even with verified split ownership.
        s.begin(400, 503, 2);
        s.tick(400, true);
        s.world_tick(true, 33);
        s.field_success(primary);
        witnesses(s, 33, damiane);
        s.frame(damiane, primary, true, true, 34);
        CHECK(std::strcmp(s.world_ready_blocker(damiane, primary, true, true, 34, true, true),
                          "title_stage") == 0);
        CHECK(!s.world_frame(damiane, primary, true, true, 34, true).struct_size);
    }
}
int main() {
    test_layouts(); test_save(); test_equipment(); test_ui_and_capacity(); test_split_actor_world_ready();
    std::printf("BSX completion layouts (including 3460/3462) and state: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
