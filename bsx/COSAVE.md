# Co-save preview

BSX API 3 provides `BSX.CoSave/1` on Windows. It is **off by default**.
Set `CoSave=1` in `[BSX]` in `BSX/bsx.ini` (with `WorldReady` on, the default) to enable it in game. The service is unavailable if either gate or a required native observation fails. Existing events and native results keep their meanings.

## Storage and recovery

Files live at `bin64/BSX/cosave/<account>/slot<number>/<owner>--<name>.bin`.
`account` is the decimal component copied from that invocation's guarded Steam
save-handler root; it is not assumed to be a SteamID64. The host derives `owner`
from the lowercase plugin DLL filename, encoded as `p` followed by hexadecimal
UTF-8 bytes. Registration names use lowercase ASCII letters, digits, `_` or `-`.
Lua registration names are the SHA-256 of a versioned, framed script-folder
identity, independent of the script's source or approval hash. Renaming the DLL
or script folder creates a new namespace. Neither plugin nor script chooses a
native account, slot or output path.

Each owner has a current `.bin`, a previous `.bin.prev` and possibly an abandoned
`.bin.tmp`. The temporary file is completely written, `FlushFileBuffers` succeeds,
and its handle closes before `ReplaceFileW` (with the previous generation as
backup), or `MoveFileExW` for the first generation. A temporary file is never read
as committed data. Recovery accepts the current file or previous file only when
its fingerprint and full envelope checksum match. Mismatches/corruption log
`no data` and leave the files in place. A missing file also initializes defaults.
Replacing a game save and replacing co-saves are separate transactions; there
is no claim of atomicity across the game and plugins, or guaranteed power-loss
survival. Quit can interrupt queued work; the previous generation remains usable
only with its matching game save.

To back up: quit the game, copy the **whole `BSX/cosave` tree**, and separately
back up the matching native game saves. Retain `.prev` files. Restore both copies
while the game is closed. Do not rename an account/slot/owner directory to attach
data to a different save: those identities are also inside the file. Co-saves are
never written inside the game's save folder, and Steam Cloud synchronization is
not supplied or assumed.

The version-1 envelope is little-endian: 8 bytes `BSXCS001`, 32 bytes native
fingerprint, u32 identity length, u32 blob length, identity bytes
`<account>/slotN/<owner>--<name>`, blob bytes, then SHA-256 of every preceding
envelope byte. The identity and lengths must match exactly, including no trailing
bytes. Unknown magic/version is no data. Plugin blob schemas belong to their
authors. Lua's blob starts `BSXLUA01`, then u32 key count; each entry is a u32 key
length/key bytes, type byte `s` or `n`, and either a u32 string length/string bytes
or the 8-byte IEEE double representation. No Lua object graph is serialized.

## Native pipeline and refusals

The native adapter requires IDs 365, 368, 370, 372-377, 379, 41, 181 and 440 on an
exact database match with every requirement stored as resolved/verified. The
writer's original prologue bytes select the checked R15/R13 or R12/R13
record/handler register pair; unrecognized bytes refuse. Scan-only resolution
never admits this layout. It uses CDAL hooks with owner `BSX.CoSave`, priority
0. It observes the game's calls; no Lua binding calls these functions.

1. The enclosing five-argument `SaveCatalogue::WriteSlot` establishes the numeric
   target. A matching handler invocation supplies the bounded account/root/slot
   identity. A zero pending count and a true return alone create nothing.
2. Successful AL at 379 uses each ready owner's plugin data captured on the
   observed FRAME thread. Manual saves can publish on a worker thread. In
   that case the start of the slot write
   (`WriteSlot`) asks for a snapshot, the next FRAME calls each ready owner's
   `save` there, and publication uses that snapshot, so plugin data can be one
   frame newer than the moment the save started, never older.
   The saving thread waits at most 250 ms for that FRAME; the FRAME thread never
   waits for it. With no FRAME in that time, or no save start seen, the save is
   refused and the previous co-save stays. A save whose start came before a save
   load, the title screen or another reset is refused too, even when a later save's
   snapshot is ready: that snapshot belongs to the newly loaded save. Plugin and Lua
   callbacks still run only on the FRAME thread. Later partitions reuse the
   snapshot. Nested or ambiguous writes refuse.
3. After the enclosing write succeeds, BSX opens both native files read-only.
   Handles allow native writes/deletes. File IDs, sizes and last-write metadata
   must still agree with the named pair after native reads, around worker hashing,
   and before publication. The worker hashes the complete encoded `lobby.save`
   and `save.save`, using SHA-256 and explicit 64-bit little-endian framing of the
   versioned domain, account, slot, filenames, lengths and bytes. Header/mtime/size
   alone never select co-save data. A replacement or sharing/read error refuses
   rather than blocking the game's writer or retrying against a newer generation.
4. A lower writer failure or nonzero outer result **after publication** discards
   new blobs and preserves existing co-saves. The changed native save may then
   mismatch those files on the next load. This preview does not reconcile a
   partially completed native transaction or roll back the game save.
5. LoadSlot suspends access. Manual title loads can enter the shared
   `SaveLoad::RequestLoadSlot` implementation directly. BSX observes this body
   only if both functions are stored in the matched database and the original
   `SaveGame::LoadSlot` entry jumps directly to that body. Otherwise it observes
   only the original entry. Forwarded calls create just one load token.
   Its same-call 181 witness supplies effective slot and
   local-mode/key correlation (Continue's key is not the slot). Successful ID 440
   reads must witness both named partitions from the guarded handler root during
   that pending load. Reads nested inside a write are excluded. Cached, missing,
   failed, timed-out or unobserved reads cannot establish a fingerprint. Work and
   callback delivery are rejected when a newer load replaces the token.
6. Matching `SAVE_LOADED` records its generation. Only its corresponding
   `WORLD_READY` activates the slot; if worker results arrive later, delivery is
   on a subsequent FRAME. With no complete read witness the callbacks receive no
   data. A non-save readiness event preserves an established slot (travel), or
   initializes defaults for a new game with no pending or unresolved save load.
   Travel or a character change cannot turn a failed save load into an active slot. Returning to title (`BSX_EVENT_TITLE_SCREEN`) invalidates
   established access (active slot, loaded world or completed save generation); title ticks firing immediately after a cold `SaveGame::LoadSlot` preserve the queued load ([PF-068](../docs/pitfalls/README.md#pf-068-co-save-load-slot-wiped-when-roottitletick-ran-after-savegameloadslot)). No previous load is replayed as current data.
7. A true handler delete result immediately advances that account/slot's epoch,
   invalidates current data if applicable, and queues directory removal. Old
   workers cannot recreate it. Failed native deletion does not remove companions.

Limits: 64 KiB per owner blob, 128 registrations, 8 queued data jobs, 256 target
epochs, 128 MiB per native file, 32 native pending filenames and a 30-second
uncompleted read-witness timeout. Deletions coalesce separately so a full data
queue cannot drop a tombstone. Reparse paths, noncanonical slots and unexpected
co-save subdirectories are refused (under Wine/Proton only, Wine's drive root
and Linux host mount points with `IO_REPARSE_TAG_MOUNT_POINT` strictly above
`BSX/cosave` or the save slot directory are accepted; the store root, slot
directory, and everything below them keep strict reparse rejection, and native
Windows behavior is unchanged). File payload I/O runs on the worker;
bounded native identity reads, handle/metadata capture and plugin snapshots run
at observation points. No worker invokes plugin or Lua callbacks.

**Limitations:** CoSave defaults off because it has no filesystem/cloud watcher or cross-process transaction with the game, and file metadata checks cannot detect an external in-place edit that restores identical metadata. Always back up both game saves and `BSX/cosave` together while the game is closed.

For a missing slot, enable `[BSX] CoSaveTrace=1` for one run and compare the queue, accepted return, matching key and slot, native reads, then the save generation at `WORLD_READY`. The trace omits raw save keys and account IDs. A Lua read that succeeds with no value means the script key is absent. A waiting error means access is still pending.

## C service

Declare `api_version = 3`, `min_api_version = 3`. Retrieve the service in the
plugin load callback and tolerate NULL. Register a stable name with two callbacks:

```c
static bsx_cosave_handle handle;
static int value;
static int save_data(void* user, bsx_cosave_writer* writer) {
    unsigned char bytes[4]; /* own schema: little-endian signed value */
    uint32_t n = (uint32_t)value;
    unsigned i;
    (void)user;
    for (i = 0; i < 4; ++i) bytes[i] = (unsigned char)(n >> (8 * i));
    return writer->write(writer->context, bytes, 4) == BSX_OK;
}
static void load_data(void* user, const bsx_cosave_reader* reader) {
    const unsigned char* bytes = (const unsigned char*)reader->bytes;
    (void)user;
    value = 0; /* also clear state on PENDING, MISSING or MISMATCH */
    if (reader->status == BSX_COSAVE_PRESENT && reader->size == 4)
        value = (int)((uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
                      (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24);
}
/* In bsx_plugin_load, outside DllMain: */
/* const bsx_cosave_service_v1* co = bsx->get_service(BSX_COSAVE_SERVICE);
 * bsx_cosave_callbacks cb = {sizeof(cb), save_data, load_data, NULL};
 * if (co && co->version == 1 && co->struct_size >= sizeof(*co))
 *     co->register_data(bsx->self, "state", &cb, &handle);
 */
```

`write` copies one complete blob and rejects a second write or overflow. Returning
zero discards only that registration. Empty PRESENT blobs differ from missing
data. The loader's callback fault guard applies; a plugin fault disables that
plugin and its pending writes. Do not retain reader/writer pointers, invoke native
save operations from callbacks, or assume a snapshot means persistence succeeded.
Use `ready(self, handle)` before accessing state during a slot switch. A PENDING
reset is delivered on FRAME after invalidation, so `ready` may become false before
that callback. Each registration gets at most one reset per load token. A plugin
that finishes loading later cannot reset another plugin's restored data.

Call `unregister_data(self, handle)` before releasing callback user data or hot
reloading. It cancels queued work and drains callbacks. Registration after
readiness receives matching data asynchronously on FRAME. A committed co-save
updates the fingerprint for the active account, slot and native folder. Saving
elsewhere leaves that selection unchanged. In a new game, the first committed
co-save establishes the selection.
