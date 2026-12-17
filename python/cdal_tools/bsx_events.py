"""Offline BSX event requirements for the patch-day report.

Kept in the Python package so SDK tools do not need the native sources at run time.
test_bsx_event_requirements_match_native checks this list against bsx/src and bsx.h.
This is an ID availability check, not a hook installation or gameplay test.
"""

from .sourcedb import SourceDB


COMPLETION_IDS = (
    "Game::Update",
    "WorldSystem::sInstance",
    "LoadingManager::QueueRequest",
    "LoadingManager::Update",
    "SaveGame::LoadSlot_AfterQueueCall",
    "ClientTransformSyncActorComponent::EnterFieldSuccess",
    "UIGamePlayControl::AfterInitPhase",
    "UIGamePlayControl::AfterClosePhase",
    "ClientInputActorComponent::ControlGateBranch",
    "PlayerCameraComponent::AfterApply",
    "ClientUserActor::ControlledActorOffset",
    "CommonEquipSlotActorComponent::StorageOffset",
    "UIGamePlayControl::Phase", "UIObject::Script", "UIObjectData::Parent",
    "ClientInputActorComponent::BlockFlags", "ClientInputActorComponent::PlayerInputMode",
    "LoadingManager::Progress", "LoadingManager::BlockingActorCount",
    "LoadingManager::ActorManager", "LoadingManager::TerminalState", "PlayerCameraComponent::Script",
    "pa::ClientUserActor::vftable",
    "pa::ClientEquipSlotActorComponent::vftable",
    "pa::uiCommonScript::UIGamePlayControlRootLoading::vftable",
    "pa::uiCommonScript::UIGamePlayControlRootDataLoading::vftable",
)

COMBAT_IDS = ("Actor::Key", "ReadLockScope::Acquire", "Game::Update", "SaveGame::LoadSlot",
              "LoadingManager::QueueRequest", "RootTitle::Tick", "LoadingRequest::Stage", "LoadingManager::Stage")
COMBAT_TRANSITION_IDS = ("ClientStatusActorComponent::HandleDeadNotification",) + COMBAT_IDS + (
    "CommonStatusActorComponent::DeadFlag", "ClientStatusActorComponent::Revive")

EVENT_IDS = {
    "PLUGINS_LOADED": (),
    "FRAME": ("Game::Update",),
    "SAVE_LOAD": ("SaveGame::LoadSlot",),
    "EQUIP": ("ClientEquipment::Equip", "pa::ClientEquipSlotActorComponent::vftable"),
    "UNEQUIP": ("ClientEquipment::Unequip", "pa::ClientEquipSlotActorComponent::vftable"),
    "SAVE_LOADED": COMPLETION_IDS,
    "EQUIP_APPLIED": COMPLETION_IDS + ("CommonEquipSlotActorComponent::InsertSlot",),
    "UNEQUIP_APPLIED": COMPLETION_IDS + ("ClientEquipSlotActorComponent::RemoveSlot",),
    "WORLD_READY": COMPLETION_IDS + ("LoadingRequest::Stage", "LoadingManager::CompletionProperty",
                                     "LoadingManager::CompletionPropertyValue"),
    "TITLE_SCREEN": ("RootTitle::Tick",),
    "LOAD_REQUEST": ("LoadingManager::QueueRequest", "LoadingRequest::Stage", "LoadingManager::Stage"),
    "WEAPON_SWAP": ("ClientEquipment::Swap", "pa::ClientEquipSlotActorComponent::vftable"),
    "QUICK_SLOT_USE": ("UsableItem::Use",),
    "MOVIE": ("Movie::Open",),
    "BATTLE_STATE": ("Hud::SetBattleStateClass",),
    "STAT_CHANGE": ("StatusComponent::ApplyStatDelta", "pa::ClientChildOnlyInGameActor::vftable",
                    "pa::ClientUserActor::vftable", "pa::ServerUserActor::vftable",
                    "pa::ServerChildOnlyInGameActor::vftable"),
    "SAVE_LOAD_AFTER": ("SaveGame::LoadSlot",),
    "EQUIP_AFTER": ("ClientEquipment::Equip", "pa::ClientEquipSlotActorComponent::vftable"),
    "UNEQUIP_AFTER": ("ClientEquipment::Unequip", "pa::ClientEquipSlotActorComponent::vftable"),
    "LOAD_REQUEST_AFTER": ("LoadingManager::QueueRequest", "LoadingRequest::Stage", "LoadingManager::Stage"),
    "WEAPON_SWAP_AFTER": ("ClientEquipment::Swap", "pa::ClientEquipSlotActorComponent::vftable"),
    "QUICK_SLOT_USE_AFTER": ("UsableItem::Use",),
    "MOVIE_AFTER": ("Movie::Open",),
    "BATTLE_STATE_AFTER": ("Hud::SetBattleStateClass",),
    "KEY": ("Game::Update",),
    "HIT": ("ClientAttackActorComponent::HandleTargetResult",) + COMBAT_IDS,
    "DEATH": COMBAT_TRANSITION_IDS,
    "REVIVE": COMBAT_TRANSITION_IDS,
}

# Additional requirements only when [BSX] StatChangePlayerOnly=1 is selected.
STAT_PLAYER_IDS = ("WorldSystem::sInstance", "WorldSystem::ActorManager", "ClientActorManager::ControlledActor",
                   "Actor::Components", "ActorComponents::Status", "CommonStatusActorComponent::StatContainer")

# Reserved events this BSX never sends, whatever the IDs say.
RESERVED = set()

# Prototype admission is separate from ordinary ID availability. These are the
# typed entries invoked by the after/combat adapters, including native read scope acquisition.
PROTOTYPE_IDS = ("ClientEquipment::Equip", "ClientEquipment::Unequip", "LoadingManager::QueueRequest",
                 "LoadingManager::QueueRequestOut",
                 "SaveGame::LoadSlot", "Movie::Open", "Hud::SetBattleStateClass", "ClientEquipment::Swap",
                 "UsableItem::Use", "ReadLockScope::Acquire", "ClientAttackActorComponent::HandleTargetResult",
                 "ClientStatusActorComponent::HandleDeadNotification", "ClientStatusActorComponent::Revive")

LAYOUT_IDS = ("UIGamePlayControl::Phase", "UIObject::Script", "UIObjectData::Parent",
              "ClientInputActorComponent::BlockFlags", "ClientInputActorComponent::PlayerInputMode",
              "CommonStatusActorComponent::DeadFlag", "WorldSystem::RenderManager", "RenderManager::WeatherState",
              "ClientRequest::EquipPacketKind", "ClientRequest::UnequipPacketKind", "ClientRequest::UseItemPacketKind",
              "ClientRequest::StatInputPacketKind", "TrocTrVaryStatCheatReq::Descriptor",
              "TrocTrUseItemReserveSlotReq::Descriptor", "ClientRequest::UseByInfoPacketKind",
              "TimeWrap::CooldownSeconds", "TimeWrap::RequesterReturn", "TimeWrap::ReceiverReturn",
              "LoadingManager::ActorManager", "LoadingManager::TerminalState", "PlayerCameraComponent::Script")


FEATURE_IDS = {
    'Co-save': (
        'SaveCatalogue::WriteSlot',
        'SaveDataFileHandler::DeleteSlot',
        'SaveDataFileHandler::ReadFiles',
        'SaveDataFileHandler::RootPath',
        'SaveDataFileHandler::WriteSlot',
        'SaveDataFileHandler::WriteSlot_AfterPublishMove',
        'SaveGame::EffectiveSlot',
        'SaveGame::LoadSlot',
        'SaveGame::LoadSlot_AfterQueueCall',
        'SaveGame::LocalMode',
        'SaveRecord::PendingWriteCount',
        'SaveRecord::SlotName',
        'pa::GamePlaySaveDataFileHandler_Steam::vftable',
    ),
    'Lua reads, requests and precipitation': (
        'Actor::Components',
        'Actor::Key',
        'ActorComponents::Equipment',
        'ActorComponents::Inventory',
        'ActorComponents::Status',
        'ActorComponents::TransformSync',
        'ActorEquipment::RequestEquipItem',
        'ActorEquipment::RequestUnequipItem',
        'ClientActor::GetCutsceneHandle',
        'ClientActorManager::ControlledActor',
        'ClientActorManager::FindActorScope',
        'ClientActorScope::Release',
        'ClientRequest::EquipPacketKind',
        'ClientRequest::SendPacket',
        'ClientRequest::UnequipPacketKind',
        'ClientRequest::UseItemPacketKind',
        'ClientTransformSyncActorComponent::Owner',
        'Climate::RainBase',
        'Climate::SnowBase',
        'CommonEquipSlotActorComponent::StorageOffset',
        'CommonStatusActorComponent::StatContainer',
        'CommonTransformSyncActorComponent::TransformSnapshot',
        'DefinitionRow::InternalName',
        'DefinitionRow::Key',
        'DefinitionTable::CachedRows',
        'DefinitionTable::Capacity',
        'EquipmentSlotRecord::SlotTag',
        'EquipmentSlotRecord::Stride',
        'FieldTime::sClientTime',
        'Inventory::GetBucketForItemRow',
        'Inventory::GetHolder',
        'Inventory::GetItem',
        'InventoryBucket::SlotCount',
        'InventoryBucket::Tag',
        'InventoryHolder::BucketCount',
        'InventoryHolder::Buckets',
        'InventoryItem::Amount',
        'InventoryItem::ItemNo',
        'InventoryItem::Row',
        'InventoryItem::Stride',
        'ItemInfo::CategoryRow',
        'ItemInfo::ItemType',
        'ItemInfo::MaxDurability',
        'ItemInfo::MaxStackCount',
        'ItemInfoManager::sEmptyRow',
        'ItemInfoManager::sInstance',
        'ReadLockScope::Acquire',
        'RenderManager::WeatherState',
        'StatusInfo::sTable',
        'TransformSnapshot::RelativeFrame',
        'UsableItem::Construct',
        'UsableItem::Copy',
        'UsableItem::Destroy',
        'UsableItem::Use',
        'ViewRenderer::ActiveCameraReference',
        'ViewRenderer::CameraPosition',
        'ViewRenderer::sInstance',
        'Weather::GetRainIntensity',
        'Weather::GetSnowIntensity',
        'WeatherResource::Climate',
        'WeatherState::Resource',
        'WorldSystem::ActorManager',
        'WorldSystem::RenderManager',
        'WorldSystem::sInstance',
        'pa::ClientActorManager::vftable',
        'pa::ClientChildOnlyInGameActor::vftable',
        'pa::ClientEquipSlotActorComponent::vftable',
        'pa::ClientInventoryActorComponent::vftable',
        'pa::ClientNormalInGameActor::vftable',
        'pa::ClientTransformSyncActorComponent::vftable',
        'pa::ItemInfoManager::vftable',
    ),
    'Overlay frame generation': (
        'FrameGeneration::Configure_Call',
    ),
    'Self-test traces': (
        'Actor::Key',
        'ClientRequest::SendPacket',
        'ClientRequest::SendVaryStatByAccInput',
        'ClientRequest::StatInputPacketKind',
        'ClientRequest::UseByInfoPacketKind',
        'ClientRequest::UseItemPacketKind',
        'LoadingManager::AfterCompletionBroadcast',
        'LoadingManager::BlockingActorCount',
        'LoadingManager::CompletionProperty',
        'LoadingManager::CompletionPropertyValue',
        'LoadingManager::Finish',
        'LoadingManager::Progress',
        'LoadingManager::QueueRequest',
        'LoadingManager::Stage',
        'LoadingManager::TerminalState',
        'LoadingManager::Update',
        'LoadingRequest::Stage',
        'ServerRequest::DispatchPacket',
        'StatusComponent::ApplyStatDelta',
        'TimeWrap::CheckCanTimeWrapCore',
        'TimeWrap::ConditionCheckReturn',
        'TimeWrap::CooldownDecision',
        'TimeWrap::CooldownSeconds',
        'TimeWrap::ReceiverReturn',
        'TimeWrap::RequesterReturn',
        'TrocTrUseItemReserveSlotReq::Descriptor',
        'TrocTrVaryStatByAccInputReq::Receive',
        'TrocTrVaryStatCheatReq::Descriptor',
        'TrocTrVaryStatCheatReq::Receive',
        'UsableItem::Use',
    ),
}


def required_names() -> set[str]:
    required = set(LAYOUT_IDS) | set(STAT_PLAYER_IDS) | set(PROTOTYPE_IDS)
    required.update(n for ids in EVENT_IDS.values() for n in ids)
    required.update(n for ids in FEATURE_IDS.values() for n in ids)
    return required


def held_names(db: SourceDB, build) -> list[str]:
    """BSX-required IDs the maintainer held off on purpose for this build (its `bsx_held` list).

    BSX fails closed on them like on any missing ID; the list only records that it is known."""
    by_id = db.by_id()
    return sorted(by_id[i].name for i in build.meta.get("bsx_held", []) if i in by_id)


# BSX Lua reads definition tables in three shapes (bsx/lua/read_helpers.inc, RowShape):
# flat row array (<=3576), 0x18-byte entries (2.05), or 0x30-byte entries with
# DefinitionEntry::InternalName on the entry (2.06+).
DEFINITION_ROWS = "DefinitionTable::CachedRows"
DEFINITION_ROWS_205 = ("DefinitionTable::RowEntries", "DefinitionEntry::Row")
DEFINITION_NAME = "DefinitionRow::InternalName"
DEFINITION_NAME_206 = "DefinitionEntry::InternalName"
QUEUE_REQUEST = "LoadingManager::QueueRequest"
QUEUE_REQUEST_OUT = "LoadingManager::QueueRequestOut"
# From 1.0.0.3999 ClientActor::GetCutsceneHandle (334) is changed-meaning; BSX Lua and
# bsx_selftest follow the stage-reference path (bsx/lua/cutscene_handle.hpp, host.cpp).
CUTSCENE_HANDLE = "ClientActor::GetCutsceneHandle"
CUTSCENE_OWNER_PATH = (
    "ClientSequencerStageManager::GetCutsceneHandle",
    "ReadLockScope::Acquire",
    "Actor::CallTransformSyncSlot40",
    "ClientTransformSyncActorComponent::StageRef_Release",
)
# From 1.0.0.3999 LoadingManager::AfterCompletionBroadcast (247) moved into LoadingManager::Finish
# (6431), and world_ready_trace.h skips the 247 hook when absent.
AFTER_COMPLETION_BROADCAST = "LoadingManager::AfterCompletionBroadcast"
FINISH_AFTER_COMPLETION_BROADCAST = "LoadingManager::Finish_AfterCompletionBroadcast"


def missing_required(db: SourceDB, values) -> list[str]:
    symbols = db.by_name()
    required = required_names()

    def has(n):
        return n in symbols and not symbols[n].retired and symbols[n].id in values
    missing = sorted(n for n in required if not has(n))
    if DEFINITION_ROWS in missing and all(has(n) for n in DEFINITION_ROWS_205):
        missing.remove(DEFINITION_ROWS)
    if DEFINITION_NAME in missing and has(DEFINITION_NAME_206):
        missing.remove(DEFINITION_NAME)
    if QUEUE_REQUEST in missing and has(QUEUE_REQUEST_OUT):
        missing.remove(QUEUE_REQUEST)
    if QUEUE_REQUEST_OUT in missing and has(QUEUE_REQUEST):
        missing.remove(QUEUE_REQUEST_OUT)
    if CUTSCENE_HANDLE in missing and all(has(n) for n in CUTSCENE_OWNER_PATH):
        missing.remove(CUTSCENE_HANDLE)
    if AFTER_COMPLETION_BROADCAST in missing and has(FINISH_AFTER_COMPLETION_BROADCAST):
        missing.remove(AFTER_COMPLETION_BROADCAST)
    return missing


def checked_after_audit(db: SourceDB, values, previous, result) -> list[int]:
    """Carry checked contracts forward only after comparison without per-ID findings.

    Changed bodies are also held for review even though the general audit treats
    them as informational; a protector-only rewrite (audit.py `rewritten`, see
    protector.py) is not a change. A missing reference, incomplete audit or security change grants nothing.
    """
    if not previous or not result.compared or result.incomplete or result.security_changes:
        return []
    # a finding the second opinion backs up (audit.corroborate()) is still a change for a checked contract
    groups = (result.findings, result.changed_code, result.relaxed, result.strong_doubts, result.layout)
    blocked = {item.id for group in groups for item in group}
    known = set(previous.meta.get("checked_ids", []))
    names = db.by_name()
    return sorted(names[n].id for n in PROTOTYPE_IDS if n in names and not names[n].retired
                  and names[n].id in values and names[n].id in previous.values
                  and names[n].id in known and names[n].id not in blocked)


OFFLINE_BSX_CHECKED_PREFIX = "offline clean comparison against "


def _raw_val(entry) -> int:
    return entry.value if hasattr(entry, "value") else int(entry)


def active_required_ids(db: SourceDB, values) -> set[int]:
    """Stored IDs actively satisfying BSX's events, layouts, features and versioned stand-ins."""
    names = db.by_name()
    all_names = (
        set(required_names())
        | set(DEFINITION_ROWS_205)
        | {DEFINITION_NAME_206, QUEUE_REQUEST_OUT, FINISH_AFTER_COMPLETION_BROADCAST}
        | set(CUTSCENE_OWNER_PATH)
    )
    return {names[n].id for n in all_names if n in names and not names[n].retired and names[n].id in values}


def _layout_modes(db: SourceDB, values) -> tuple[bool, ...]:
    """Which versioned stand-in shapes a build uses, so a layout/shape transition forces an in-game check."""
    names = db.by_name()

    def has(n: str) -> bool:
        return n in names and not names[n].retired and names[n].id in values

    return (
        not has(DEFINITION_ROWS) and all(has(n) for n in DEFINITION_ROWS_205),
        not has(DEFINITION_NAME) and has(DEFINITION_NAME_206),
        not has(QUEUE_REQUEST) and has(QUEUE_REQUEST_OUT),
        not has(CUTSCENE_HANDLE) and all(has(n) for n in CUTSCENE_OWNER_PATH),
        not has(AFTER_COMPLETION_BROADCAST) and has(FINISH_AFTER_COMPLETION_BROADCAST),
    )


def _is_vtable_slots_only(finding) -> bool:
    """True when a vtable finding only notes contiguous pointer count (`slots: ...`) with same section/class.
    RTTI-stripped builds pack adjacent vtables in .rdata, so slot count can change when link order shifts
    while BSX only uses vtable addresses for pointer-identity checks."""
    return getattr(finding, "kind", None) == "vtable" and bool(getattr(finding, "why", None)) and all(
        str(w).startswith("slots: ") for w in finding.why
    )


def offline_bsx_checked(db: SourceDB, values, previous, result, *,
                        checked_ids: list[int] | None = None,
                        held: set[int] | None = None) -> tuple[str | None, list[str]]:
    """Decide whether a minor build qualifies for automatic offline `bsx_checked` admission.

    Returns `(reason, [])` only when:
      1. `previous` already has `bsx_checked` and non-empty `checked_ids`;
      2. `result` is a complete compared audit with zero security changes;
      3. every required BSX ID has a stored value (`missing_required == []`) and none is `bsx_held`;
      4. BSX's stand-in layout shapes match `previous` (no 2.05/2.06/3999-style layout switch);
      5. 100% of `previous`'s `checked_ids` carried forward cleanly;
      6. every active required BSX `offset` ID kept the exact same value as `previous`;
      7. no active required BSX ID has a layout drift, strong matcher doubt, non-protector code change,
         or non-`slots`-only audit finding.

    Otherwise returns `(None, blockers)` so BSX fails closed until an in-game check signs off."""
    blockers: list[str] = []
    if not previous:
        return None, ["no previous build to compare against"]
    if not previous.meta.get("bsx_checked"):
        blockers.append(f"previous build {previous.build} is not bsx_checked")
    if not result or not result.compared:
        blockers.append("audit did not compare against the previous image")
    if result and result.incomplete:
        blockers.append("audit was incomplete")
    if result and result.security_changes:
        blockers.append("executable security flags changed")
    missing = missing_required(db, values)
    if missing:
        sample = ", ".join(missing[:5]) + (f" (+{len(missing) - 5} more)" if len(missing) > 5 else "")
        blockers.append(f"{len(missing)} required BSX ID(s) missing: {sample}")
    if held:
        blockers.append(f"{len(held)} BSX ID(s) held in bsx_held")
    if not missing and _layout_modes(db, values) != _layout_modes(db, previous.values):
        blockers.append(f"BSX layout/stand-in shape changed from {previous.build}")
    prev_checked = list(previous.meta.get("checked_ids") or [])
    new_checked = checked_ids if checked_ids is not None else (
        checked_after_audit(db, values, previous, result) if result else []
    )
    if not prev_checked:
        blockers.append(f"previous build {previous.build} has no checked_ids baseline")
    else:
        dropped = sorted(set(prev_checked) - set(new_checked))
        if dropped:
            blockers.append(f"checked_ids lost {len(dropped)} contract(s): {', '.join(map(str, dropped[:6]))}")
    active = active_required_ids(db, values)
    by_id = db.by_id()
    moved_offsets = []
    for sid in sorted(active):
        sym = by_id.get(sid)
        if not sym or sym.kind != "offset":
            continue
        if sid not in previous.values or _raw_val(values[sid]) != previous.values[sid].value:
            moved_offsets.append(f"{sid} {sym.name}")
    if moved_offsets:
        sample = ", ".join(moved_offsets[:5]) + (f" (+{len(moved_offsets) - 5} more)" if len(moved_offsets) > 5 else "")
        blockers.append(f"{len(moved_offsets)} BSX offset(s) changed: {sample}")
    if result:
        bad_findings = [
            f"{f.id} {f.name} ({'; '.join(f.why)})"
            for f in (*result.findings, *result.relaxed)
            if f.id in active and not _is_vtable_slots_only(f)
        ]
        if bad_findings:
            sample = ", ".join(bad_findings[:4]) + (f" (+{len(bad_findings) - 4} more)" if len(bad_findings) > 4 else "")
            blockers.append(f"{len(bad_findings)} BSX audit finding(s): {sample}")
        bad_layout = [
            f"{d.id} {d.name}"
            for d in (*result.layout, *getattr(result, "layout_warnings", ()))
            if d.id in active
        ]
        if bad_layout:
            blockers.append(f"{len(bad_layout)} BSX layout drift(s): {', '.join(bad_layout[:4])}")
        bad_doubts = [f"{d.id} {d.name}" for d in result.strong_doubts if d.id in active]
        if bad_doubts:
            blockers.append(f"{len(bad_doubts)} BSX high-confidence doubt(s): {', '.join(bad_doubts[:4])}")
        bad_code = [f"{f.id} {f.name}" for f in result.changed_code if f.id in active]
        if bad_code:
            sample = ", ".join(bad_code[:4]) + (f" (+{len(bad_code) - 4} more)" if len(bad_code) > 4 else "")
            blockers.append(f"{len(bad_code)} BSX function(s) changed code: {sample}")
    if blockers:
        return None, blockers
    reason = (
        f"{OFFLINE_BSX_CHECKED_PREFIX}{previous.build} "
        f"(audit --write-bsx-checks: {len(new_checked)}/{len(prev_checked)} checked_ids, "
        "0 BSX offsets/layouts/contracts changed)"
    )
    return reason, []


def apply_offline_bsx_checked(doc: dict, reason: str | None) -> bool:
    """Update `doc['bsx_checked']` from an offline check without overwriting a manual/in-game sign-off.
    Clears a stale auto-generated offline `bsx_checked` when `reason` is None so a re-audit fails closed."""
    existing = doc.get("bsx_checked")
    is_auto = isinstance(existing, str) and existing.startswith(OFFLINE_BSX_CHECKED_PREFIX)
    if existing and not is_auto:
        return False
    if not reason:
        if is_auto:
            doc.pop("bsx_checked", None)
        return False
    # Place `bsx_checked` cleanly near the top metadata (right after `source` when present).
    ordered: dict = {}
    placed = False
    for k, v in doc.items():
        if k == "bsx_checked":
            continue
        if k == "values" and not placed:
            ordered["bsx_checked"] = reason
            placed = True
        ordered[k] = v
        if k == "source" and not placed:
            ordered["bsx_checked"] = reason
            placed = True
    if not placed:
        ordered["bsx_checked"] = reason
    doc.clear()
    doc.update(ordered)
    return True


def audit_lines(db: SourceDB, checked: list[int]) -> list[str]:
    names = db.by_name()
    pending = [n for n in PROTOTYPE_IDS if n not in names or names[n].id not in checked]
    return ["### BSX checked contracts", "",
            "The build's `checked_ids` list enables typed after/combat adapters only with an exact database and stored requirements. "
            "This is an offline comparison, not a gameplay test.", "",
            "Checked IDs: " + (", ".join(str(i) for i in checked) or "none") + ".", "",
            "Held for review: " + (", ".join(f"`{n}`" for n in pending) or "none") + ".", ""]


def report_lines(db: SourceDB, values) -> list[str]:
    """Report against this resolve's values, never a previous build's stored values."""
    symbols = db.by_name()

    def _has_direct(name: str) -> bool:
        return name in symbols and not symbols[name].retired and symbols[name].id in values

    def _satisfied(name: str) -> bool:
        if _has_direct(name):
            return True
        if name == DEFINITION_ROWS:
            return all(_has_direct(n) for n in DEFINITION_ROWS_205)
        if name == DEFINITION_NAME:
            return _has_direct(DEFINITION_NAME_206)
        if name == QUEUE_REQUEST:
            return _has_direct(QUEUE_REQUEST_OUT)
        if name == CUTSCENE_HANDLE:
            return all(_has_direct(n) for n in CUTSCENE_OWNER_PATH)
        if name == AFTER_COMPLETION_BROADCAST:
            return _has_direct(FINISH_AFTER_COMPLETION_BROADCAST)
        return False

    out = ["### BSX events (offline IDs)", "",
           "`event on` means every required CDAL ID resolved in this report; all other IDs in an off row "
           "resolved too. This does not test hook installation or event timing in game. Completion events "
           "also require an exact database with stored layout IDs and matching instruction witnesses; a scan-only "
           "layout stays unavailable even when its IDs resolve. PLUGINS_LOADED needs no game IDs. WORLD_READY, STAT_CHANGE "
           "and the combat events turn on when a plugin asks for them unless bsx.ini switches them off "
           "(WorldReady=0, StatChange=0, CombatEvents=0); the WORLD_READY result is not a live readiness check. "
           "StatChangePlayerOnly=1 additionally requires "
           + ", ".join(f"`{n}`" for n in STAT_PLAYER_IDS) + ".", "",
           "API-3 after-call and combat events also require their typed entries in the build's `checked_ids` audit list; "
           "resolved IDs alone do not enable them on a new build. "
           "KEY also requires [BSX] Keys=1 (default) and a process window; its ID result does not prove window attachment.", "",
           "| BSX event | Required CDAL IDs | Offline result |", "|---|---|---|"]
    for event, needed in EVENT_IDS.items():
        if event in RESERVED:
            out.append(f"| `{event}` | none | reserved: off in this BSX |")
            continue
        missing = [name for name in needed if not _satisfied(name)]
        status = "event off: needs " + ", ".join(f"`{n}`" for n in missing) if missing else "event on"
        if event == "STAT_CHANGE":
            status += "; runtime switch: StatChange (default on)"
        if event == "WORLD_READY":
            status += "; runtime switch: WorldReady (default on)"
        if event in {"HIT", "DEATH", "REVIVE"}:
            status += "; runtime switch: CombatEvents (default on)"
        if event == "KEY":
            status += "; runtime gate: Keys=1 (default on) and window attachment required"
        ids = ", ".join(f"`{n}`" for n in needed) or "none"
        out.append(f"| `{event}` | {ids} | {status} |")
    out += ["", "### BSX layouts and auxiliary features", "",
            "Every listed ID is required in stored build data; offset zero counts as available. "
            "Patch day refuses automatic merge if any required ID is absent, including an ID absent from the previous build.", "",
            "| Feature | Required CDAL IDs | Offline result |", "|---|---|---|"]
    for feature, needed in {"Layout values and trace sites": LAYOUT_IDS, **FEATURE_IDS}.items():
        missing = [n for n in needed if not _satisfied(n)]
        out.append(f"| {feature} | " + ", ".join(f"`{n}`" for n in needed) + " | " +
                   ("missing: " + ", ".join(f"`{n}`" for n in missing) if missing else "IDs available") + " |")
    return out + [""]
