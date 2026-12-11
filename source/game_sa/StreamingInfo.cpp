#include "StdInc.h"
#include "portable/statehash.h"

void CStreamingInfo::InjectHooks() {
    RH_ScopedClass(CStreamingInfo);
    RH_ScopedCategoryGlobal();

    RH_ScopedInstall(Init, 0x407460);
    RH_ScopedInstall(AddToList, 0x407480);
    RH_ScopedInstall(GetCdPosn, 0x407570);
    RH_ScopedInstall(SetCdPosnAndSize, 0x4075E0);
    RH_ScopedInstall(GetCdPosnAndSize, 0x4075A0);
    RH_ScopedInstall(InList, 0x407560);
    RH_ScopedInstall(RemoveFromList, 0x4074E0);
}

// 0x407460
void CStreamingInfo::Init() {
    // 0x407460: next / prev / next-on-cd = -1, img id, cd offset, cd size, load state = 0; the flags byte (+6) is NOT written
    m_NextIndex     = -1;
    m_PrevIndex     = -1;
    m_NextIndexOnCd = -1;
    m_ImgID         = 0;
    m_CDOffset      = 0;
    m_CDSize        = 0;
    m_LoadState     = LOADSTATE_NOT_LOADED;
}

// 0x407570
CdStreamPos CStreamingInfo::GetCdPosn() const {
    return CdStreamPos{
        .Offset = m_CDOffset,
        .FileID = CdStreamHandleToFileID(CStreaming::ms_files[m_ImgID].StreamHandle)
    };
}

// 0x4075E0
void CStreamingInfo::SetCdPosnAndSize(uint32 offset, size_t size) {
    m_CDOffset = offset;
    m_CDSize   = size;
}

// 0x4075A0
bool CStreamingInfo::GetCdPosnAndSize(CdStreamPos& pos, size_t& size) {
    if (HasCdPosnAndSize()) {
        pos  = GetCdPosn();
        size = m_CDSize;
        return true;
    }
    return false;
}

// 0x407560
bool CStreamingInfo::InList() const {
    // 0x407F93: `cmp [next], 0; jge yes; cmp [prev], 0; jl no` => EITHER link being >= 0 (signed) counts as "in a list"
    return m_NextIndex >= 0 || m_PrevIndex >= 0;
}

// 0x407480
void CStreamingInfo::AddToList(CStreamingInfo* after) {
    assert(!InList()); // May not be in a list (As that would corrupt the list)

    m_NextIndex = after->m_NextIndex;
    m_PrevIndex = static_cast<int16>(after - ms_pArrayBase);

    after->m_NextIndex = static_cast<int16>(this - ms_pArrayBase);
    ms_pArrayBase[m_NextIndex].m_PrevIndex = after->m_NextIndex;
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog121LlMove("ll.add", this, (int)(after - ms_pArrayBase)); // BOOTLOG121 LLIST (log only)
#endif
}

// 0x4074E0
void CStreamingInfo::RemoveFromList() {
    assert(InList()); // Must be in a list (Otherwise array access is UB)
#ifdef NOTSA_STATEHASH
    notsa::rr::BootLog121LlMove("ll.rm", this, -1); // BOOTLOG121 LLIST (log only)
#endif

    ms_pArrayBase[m_NextIndex].m_PrevIndex = m_PrevIndex;
    ms_pArrayBase[m_PrevIndex].m_NextIndex = m_NextIndex;
    m_NextIndex = -1;
    m_PrevIndex = -1;
}

// Initial values of the globals declared with NOTSA_GLOBAL_DECL in StreamingInfo.h (detached mode; ignored in address mode)
NOTSA_GLOBAL_DEF(CStreamingInfo, ms_pArrayBase, 0x9654B4, (CStreamingInfo*), {});
