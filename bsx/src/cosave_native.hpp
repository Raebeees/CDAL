// SPDX-License-Identifier: LicenseRef-CDAL-BSX-Source-Available-1.0
#pragma once
#include <cdal/ids.h>
#include <cdal/hooks.h>
#include <cstdint>
#include <cstring>
#include <string>
namespace bsx {
class Loader;
inline constexpr std::uint32_t cosave_ids[]{CDAL_ID_SaveCatalogue_WriteSlot,CDAL_ID_SaveDataFileHandler_WriteSlot,
    CDAL_ID_SaveDataFileHandler_DeleteSlot,CDAL_ID_SaveDataFileHandler_WriteSlot_AfterPublishMove,
    CDAL_ID_pa_GamePlaySaveDataFileHandler_Steam_vftable,CDAL_ID_SaveDataFileHandler_RootPath,
    CDAL_ID_SaveRecord_SlotName,CDAL_ID_SaveRecord_PendingWriteCount,CDAL_ID_SaveGame_LoadSlot,
    CDAL_ID_SaveGame_LoadSlot_AfterQueueCall,CDAL_ID_SaveGame_EffectiveSlot,CDAL_ID_SaveGame_LocalMode,
    CDAL_ID_SaveDataFileHandler_ReadFiles};
inline const char* cosave_contract(bool matched, bool& legacy,
    decltype(&cdal_build_supports) supports = cdal_build_supports,
    decltype(&cdal_address) address = cdal_address,
    decltype(&cdal_read_original) original = cdal_read_original) {
    if(!matched) return "co-save contracts not checked";
    for(auto id:cosave_ids) if(!supports(id,0)) return "co-save contracts not checked";
    unsigned char shape[7]{};
    if(original(address(CDAL_ID_SaveDataFileHandler_WriteSlot)+0x24,shape,sizeof shape,nullptr)!=CDAL_OK)
        return "co-save writer register witness unreadable";
    legacy=!std::memcmp(shape,"\x00\x4c\x8b\xfa\x4c\x8b\xe9",7);
    if(!legacy && std::memcmp(shape,"\x4c\x8b\xe2\x4c\x8b\xe9",6))
        return "co-save writer register witness differs";
    return nullptr;
}
// PF-161. Called only after cosave_contract and the normal LoadSlot requirements.
// RequestLoadSlot has no independent ABI contract. Use it only when the original
// LoadSlot entry forwards there unchanged, with both IDs stored as functions.
// Hook one entry so forwarded calls cannot create a second load token.
inline const char* cosave_body_unavailable(
    decltype(&cdal_build_supports) supports = cdal_build_supports,
    decltype(&cdal_require) require_ids = cdal_require,
    decltype(&cdal_lookup) lookup = cdal_lookup,
    decltype(&cdal_read_original) original = cdal_read_original) {
    constexpr std::uint32_t body_id = CDAL_ID_SaveLoad_RequestLoadSlot;
    if(!supports(body_id,0)) return "no stored RequestLoadSlot";
    char missing[256]{};
    if(require_ids(&body_id,1,missing,sizeof missing)!=CDAL_OK) return "RequestLoadSlot unavailable";
    const auto stored = [&](std::uint32_t id) -> std::uintptr_t {
        cdal_entry_info e{};
        e.struct_size=sizeof e;
        if(lookup(id,&e)!=CDAL_OK || !e.ok || e.kind!=CDAL_KIND_FUNCTION ||
           (e.status!=CDAL_STATUS_RESOLVED && e.status!=CDAL_STATUS_VERIFIED)) return 0;
        return e.address;
    };
    const auto entry=stored(CDAL_ID_SaveGame_LoadSlot), body=stored(body_id);
    if(!entry || !body || entry==body) return "no distinct stored LoadSlot functions";
    unsigned char jump[5]{};
    if(original(entry,jump,sizeof jump,nullptr)!=CDAL_OK) return "unreadable LoadSlot entry";
    if(jump[0]!=0xe9) return "LoadSlot is not a direct jump";
    std::int32_t displacement{};
    std::memcpy(&displacement,jump+1,sizeof displacement);
    // Both addresses come from CDAL. Never install a hook at a decoded address.
    if(body-entry-sizeof jump!=static_cast<std::uintptr_t>(displacement))
        return "LoadSlot jump does not target RequestLoadSlot";
    return nullptr;
}
// Installs process-lifetime CDAL observers. Empty result means available.
std::string enable_cosave(Loader&, bool trace = false);
}
