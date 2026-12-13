/*
    Plugin-SDK file
    Authors: GTA Community. See more here
    https://github.com/DK22Pac/plugin-sdk
    Do not delete this comment block. Respect others' work!
*/
#pragma once

#include <Base.h>
#include <cstdint>
#include <reversiblebugfixes/Bugs.hpp>

#define INVALID_POOL_SLOT (-1)

// The exe's pool has no checks at all (a double delete just sets the flag again; a stale pointer is a valid index): the run build must not abort on what the exe tolerates
#ifdef NOTSA_STANDALONE_RUN
#include <intrin.h>
#define POOL_ASSERT(...) ((void)0)
namespace notsa::standalone::Fixups { void PoolBadDelete(const void* pool, const void* obj, const void* storage, unsigned capacity, unsigned objSize, const void* caller); }
#else
#define POOL_ASSERT(...) assert(__VA_ARGS__)
#endif

/*
    R* terminology      Our terminology
    JustIndex           Index
    Index               Id
    Ref                 Handle/Ref
    Size                Capacity
*/

namespace notsa::detail {
// The exe's pool shutdown (CPools::ShutDown 0x5519F0, and every other pool owner) only frees the element storage and the slot-state array: no element
// destructor ever runs there. In the run build the NOTSA CPool_DestructOnClear "fix" would run ~CEntity (ResolveReferences, LOD child counts) for every
// entity left in the pools AFTER the systems those destructors write into were shut down and after the earlier pools were freed: dangling reads/writes.
inline bool PoolDestructOnClear() {
#ifdef NOTSA_STANDALONE_RUN
    return false;
#else
    return notsa::bugfixes::CPool_DestructOnClear;
#endif
}
} // namespace notsa::detail

template<class T, class S = T>
class CPool {
    using ReturnType  = T;               //!< Common base of all these objects, this is the value returned from/expected to all functions
    using StorageType = byte[sizeof(S)]; //!< Memory for the widest object

private:
    struct SlotState {
        uint8 Ref : 7 { 0 };        //!< Incremented each time an object is allocated in this slot (Mask: 0x7F)
        bool  IsEmpty : 1 { true }; //!< If this slot is allocated right now (Mask: 0x80)

        auto ToInt() const { return std::bit_cast<uint8>(*this); }
    };

    VALIDATE_SIZE(SlotState, 1);

private:
    /*
    * Debug fill bytes for compatibility with MSVC/C++ debug heap
    * See
    * \Program Files\Microsoft Visual Studio\VC98\CRT\SRC\DBGHEAP.C:
    * static unsigned char _bNoMansLandFill = 0xFD;
    *   // fill no-man's land with this
    * static unsigned char _bDeadLandFill   = 0xDD;
    *   // fill free objects with this
    * static unsigned char _bCleanLandFill  = 0xCD;
    *   // fill new objects with this
    */
    constexpr static auto NOMANSLAND_FILL = 0xFD; //!< Initial fill of the pool's storage (That is, no objects have ever used this space)
    constexpr static auto DEADLAND_FILL   = 0xDD; //!< Delete'd objects are filled with this
    constexpr static auto CLEANLAND_FILL  = 0xCD; //!< New'd objects are filled with this (Expect the constructor to overwrite most of this)

    // Initial fill of a freshly created pool. Upstream: 0xFD (MSVC debug heap "no man's land"). The exe (release, fresh heap pages) hands out ZEROED storage and its constructors leave many members
    // uninitialised on purpose (e.g. CTaskSimpleCarDrive 0x63C340 only rewrites bits 2..5 of its flag byte, CTask::Clone copy ctors, ...), so the run build starts every pool at zero: with 0xFD such a member read
    // as "true" (m_bClosingDoor -> car occupants could never be aborted by an event; police stuck in their cars, killed drivers kept driving).
#ifdef NOTSA_STANDALONE_RUN
    constexpr static auto INITIAL_FILL = 0x00;
#else
    constexpr static auto INITIAL_FILL = NOMANSLAND_FILL;
#endif

public:
    /*!
    * @brief Default constructor, with no memory allocated
    */
    CPool() = default;

    /*!
    * @brief Initializes pool, owning memory
    ****/
    CPool(size_t capacity, const char* name = "Unspecified") :
        m_Storage{ new StorageType[capacity] },
        m_SlotState{ new SlotState[capacity] },
        m_Capacity{ capacity },
        m_OwnsAllocations{ true }
    {
        assert(m_Storage);
        assert(m_SlotState);

        rng::uninitialized_fill(m_SlotState, m_SlotState + capacity, SlotState{});
        DoFill(INITIAL_FILL);
    }

    /*!
    * @brief Initialises a pool with pre-allocated memory (non-owning)
    * @brief To be called one-time-only for statically allocated pools.
    ****/
    CPool(size_t capacity, void* storage, void* states) :
        m_Storage{ static_cast<StorageType*>(storage) },
        m_SlotState{ static_cast<SlotState*>(states) },
        m_Capacity{ capacity },
        m_OwnsAllocations{ false }
    {
        assert(m_Storage);
        assert(m_SlotState);

        rng::uninitialized_fill(m_SlotState, m_SlotState + capacity, SlotState{});
        DoFill(INITIAL_FILL);
    }

    ~CPool() {
        Flush();
    }

    inline friend void swap(CPool<T, S>& a, CPool<T, S>& b) {
        using std::swap;
    
        swap(a.m_Storage, b.m_Storage);
        swap(a.m_SlotState, b.m_SlotState);
        swap(a.m_Capacity, b.m_Capacity);
        swap(a.m_LastFreeSlot, b.m_LastFreeSlot);
        swap(a.m_OwnsAllocations, b.m_OwnsAllocations);
        swap(a.m_DealWithNoMemory, b.m_DealWithNoMemory);
    }

    /* The `Init` function has been replaced by a constructor taking the same args */

    /*!
    * @brief Shut down pool, deallocate
    */
    void Flush() {
        // Perhaps properly destruct all objects in the pool
        if (notsa::detail::PoolDestructOnClear()) {
            Clear();
        }

        // Fill in memory so dangling pointers are more obvious
        DoFill(NOMANSLAND_FILL);

        // Only now free memory
        if (m_OwnsAllocations) {
            delete[] std::exchange(m_Storage, nullptr);
            delete[] std::exchange(m_SlotState, nullptr);
        }

        m_Capacity         = 0;
        m_LastFreeSlot     = -1;
        m_OwnsAllocations  = false;
        m_DealWithNoMemory = false;
    }

    // Clears pool
    void Clear() {
        if (notsa::detail::PoolDestructOnClear()) {
            for (auto& v : GetAllValid()) {
                std::destroy_at(&v);
            }
        }
        for (auto i = 0; i < m_Capacity; i++) {
            m_SlotState[i].IsEmpty = true;
        }
        DoFillDebug(DEADLAND_FILL);
    }

    auto GetSize() {
        return m_Capacity;
    }

    /*!
    * @brief Returns if specified slot is free
    */
    // 0x404940
    bool IsFreeSlotAtIndex(size_t idx) const {
        POOL_ASSERT(IsIndexInBounds(idx));
        return m_SlotState[idx].IsEmpty;
    }

    /*!
    * @brief Returns slot index for this object
    */
    auto GetIndex(const T* obj) const {
        POOL_ASSERT(IsPtrFromPool(obj));
        return (StorageType*)(obj) - (StorageType*)(m_Storage);
    }

    /*!
    * @brief Returns pointer to object by slot index
    */
    T* GetAt(size_t idx) {
        POOL_ASSERT(IsIndexInBounds(idx));
        return !IsFreeSlotAtIndex(idx) ? (T*)&m_Storage[idx] : nullptr;
    }

    /*!
    * @brief Marks slot as free / used (0x404970)
    */
    void SetFreeAt(size_t idx, bool isFree) {
        POOL_ASSERT(IsIndexInBounds(idx));
        m_SlotState[idx].IsEmpty = isFree;
    }

    /*!
    * @brief Set new id for slot (0x54F9F0)
    */
    void SetIdAt(size_t idx, uint8 id) {
        POOL_ASSERT(IsIndexInBounds(idx));
        m_SlotState[idx].Ref = id;
    }

    /*!
    * @brief Get id for slot (0x552200)
    */
    uint8 GetIdAt(size_t idx) {
        POOL_ASSERT(IsIndexInBounds(idx));
        return m_SlotState[idx].Ref;
    }

    /*!
    * @brief Allocates object
    */
    T* New() {
        const auto i = FindFreeSlot(); // also updates `m_LastFreeSlot` like the exe (0x5E45E0)
        if (i == -1) {
#ifndef NOTSA_STANDALONE_RUN // the exe fails silently (returns null)
            if (CanDealWithNoMemory()) {
                NOTSA_LOG_ERR("Allocation failed for type {:?}", typeid(T).name());
            } else {
                NOTSA_DEBUG_BREAK();
            }
#endif
            return nullptr;
        }
        POOL_ASSERT(IsIndexInBounds(i) && "Free slot index is out-of-bounds");
        POOL_ASSERT(IsFreeSlotAtIndex(i) && "Can't allocate an object at a non-free slot");

        auto* const state = &m_SlotState[i];
        const auto isFirstAllocation = state->Ref == 0; // First allocation of this slot?
        state->IsEmpty = false;
        state->Ref++;

        StorageType* ptr = &m_Storage[i];
        // NOTE/TODO: Works, and does find bugs (...that I'm lazy to fix right now)
        //if (!isFirstAllocation) {
        //    CheckFill(DEADLAND_FILL, ptr); // Theoretically `isFirstAllocation ? NOMANSLAND_FILL : DEADLAND_FILL` would work, but we don't have every and all constructor of this class hooked
        //}
        DoFillDebug(CLEANLAND_FILL, ptr);
#ifdef NOTSA_STATEHASH
        std::memset((void*)ptr, 0, sizeof(StorageType)); // RR: a fresh slot is zero, not the previous tenant's bytes (CBike::m_vecAveGroundNormal and others are read before they are written, see .notes/RR_PLAN.md section 9)
#endif
        return (T*)(void*)(ptr);
    }

    /*!
    * @brief Allocates object at a specific index from a SCM handle (ref) (0x59F610)
    */
    void CreateAtRef(int32 ref) {
        const auto idx           = GetIndexFromRef(ref); // GetIndexFromRef asserts if idx out of range
        POOL_ASSERT(IsFreeSlotAtIndex(idx) && "Can't create an object at a non-free slot");

        m_SlotState[idx].IsEmpty = false;
        m_SlotState[idx].Ref     = ref & 0x7F;
        m_LastFreeSlot           = 0;
        while (!m_SlotState[m_LastFreeSlot].IsEmpty) { // Find next free
            ++m_LastFreeSlot;
        }
    }

    /*!
    * @brief Allocate object at ref (0x5A1C00)
    * @returns A ptr to the object at ref
    */
    T* NewAt(int32 ref) {
        const auto idx = GetIndexFromRef(ref);
        POOL_ASSERT(IsFreeSlotAtIndex(idx) && "Can't create an object at a non-free slot");

        StorageType* ptr = &m_Storage[idx];
        CreateAtRef(ref);
        DoFillDebug(CLEANLAND_FILL, ptr);
#ifdef NOTSA_STATEHASH
        std::memset((void*)ptr, 0, sizeof(StorageType)); // RR: a fresh slot is zero, not the previous tenant's bytes (CBike::m_vecAveGroundNormal and others are read before they are written, see .notes/RR_PLAN.md section 9)
#endif
        return (T*)(void*)(ptr);
    }

    /*!
    * @brief Deallocates object
    */
    void Delete(T* obj) {
#ifdef FIX_BUGS // C++ says that `delete nullptr` is well defined, and should do nothing.
        if (!obj) {
            return;
        }
#endif
        POOL_ASSERT(!IsFreeSlotAtIndex(GetIndex(obj)) && "Can't delete an already deleted object");

#ifdef NOTSA_STANDALONE_RUN // diagnostic (NOT in the exe): a delete of a pointer outside the storage would corrupt the heap and the first-free index; log the caller and skip it
        if (!IsPtrFromPool(obj)) {
            notsa::standalone::Fixups::PoolBadDelete(this, obj, m_Storage, (unsigned)m_Capacity, (unsigned)sizeof(StorageType), _ReturnAddress());
            return;
        }
#endif
        const auto idx = GetIndex(obj);
        m_SlotState[idx].IsEmpty = true;
        m_LastFreeSlot          = std::min<int32>(m_LastFreeSlot, idx);
        DoFillDebug(DEADLAND_FILL, (StorageType*)(obj)); // the exe only sets the 0x80 flag (0x5E4784) and lowers the first-free index
    }

    //! BOOTLOG154 (log only, pure reads): raw slot flag byte (bit7 = free, low 7 bits = ref counter) and raw slot address, valid for free slots too
    uint8 DbgSlotByte(size_t idx) const { return m_SlotState[idx].ToInt(); }
    T*    DbgRawAt(size_t idx) { return (T*)&m_Storage[idx]; }
    int32 DbgLastFree() const { return m_LastFreeSlot; } //!< BOOTLOG192 (log only): the exe's "first free" index

    /*!
    * @brief Returns SCM handle (ref) for object (0x424160)
    */
    int32 GetRef(const T* obj) {
        const auto idx = GetIndex(obj);
        return (idx << 8) | m_SlotState[idx].ToInt();
    }

    /*!
    * @brief Returns pointer to object by SCM handle (ref)
    */
    T* GetAtRef(int32 ref) {
        int32 idx = ref >> 8; // It is possible the ref is invalid here, thats why we check for the idx is valid below (And also why GetIndexFromRef isn't used, it would assert)
        return IsIndexInBounds(idx) && m_SlotState[idx].ToInt() == (ref & 0xFF)
            ? reinterpret_cast<T*>(&m_Storage[idx])
            : nullptr;
    }

    T* GetAtRefNoChecks(int32 ref) {
        return GetAt(GetIndexFromRef(ref));
    }

    /*!
    * @addr 0x54F6B0
    * @brief Calculate the number of used slots. CAUTION: Slow, especially for large pools.
    */
    size_t GetNoOfUsedSpaces() {
        return (size_t)std::count_if(m_SlotState, m_SlotState + m_Capacity, [](auto&& v) {
            return !v.IsEmpty;
        });
    }

    auto GetNoOfFreeSpaces() {
        return m_Capacity - GetNoOfUsedSpaces();
    }

    // 0x54F690
    auto GetObjectSize() {
        return sizeof(S);
    }
#ifdef NOTSA_PORTABLE
    static constexpr size_t kSlotSize = sizeof(S); // STAB2: for the compile-time slot-size asserts in Pools.cpp
    // STAB1: the slot is sizeof(S) bytes (the exe's value for its 32-bit layouts); on LP64 a derived class can be wider than S (CPlane 3136 > CHeli 3128: the 8 extra bytes
    // overwrote the vtable pointer of the NEXT vehicle slot). Called from the operator new of the pooled types; reports every distinct oversized size once.
    void NotsaCheckAllocSize(size_t size, const char* what) const {
        if (size > sizeof(StorageType)) {
            static size_t reported[8]{}; static int n = 0;
            for (int i = 0; i < n; i++) { if (reported[i] == size) return; }
            if (n < 8) { reported[n++] = size; }
            std::fprintf(stderr, "[pool] FATAL: %s allocation of %zu bytes does not fit the pool slot of %zu bytes (neighbouring slot overwritten)\n", what, size, sizeof(StorageType));
        }
    }
#endif

    // 0x5A1CD0
    bool IsObjectValid(const T* obj) const {
#ifdef NOTSA_STANDALONE_RUN // the exe: idx = (int)(obj - base) / sizeof (truncating toward 0, so a pointer less than one object below the base maps to slot 0), valid if 0 <= idx < size and the slot is not free
        const int32 idx = ((int32)(uintptr_t)obj - (int32)(uintptr_t)m_Storage) / (int32)sizeof(StorageType);
        return idx >= 0 && idx < (int32)m_Capacity && !m_SlotState[idx].IsEmpty;
#else
        return IsPtrFromPool(obj) && !IsFreeSlotAtIndex(GetIndex(obj));
#endif
    }

    /*!
    * @brief Check if index is in array bounds
    */
    [[nodiscard]] bool IsIndexInBounds(size_t idx) const {
        return idx >= 0 && idx < m_Capacity;
    }

    /*!
    * @brief Check if the pointer is from this pool 
    */
    bool IsPtrFromPool(const T* ptr) const {
        return m_Storage <= (StorageType*)(ptr) && (StorageType*)(ptr) < m_Storage + m_Capacity;
    }

    /*!
    * @brief Get slot index from ref
    */
    int32 GetIndexFromRef(int32 ref) {
        const auto idx = ref >> 8;
        POOL_ASSERT(IsIndexInBounds(idx));
        return idx;
    }

    // notsa
    void SetDealWithNoMemory(bool enabled) { m_DealWithNoMemory = enabled; }
    bool CanDealWithNoMemory() const { return m_DealWithNoMemory; }

    // NOTSA - Get all valid objects with their index - Useful for iteration
    template<typename R = T>
    auto GetAllValidWithIndex() {
        return std::span{ reinterpret_cast<StorageType*>(m_Storage), (size_t)(m_Capacity) }
            | rngv::transform([this](auto&& obj) -> R* { return (R*)(void*)(&obj); })                                 // Convert to object pointer
            | rngv::enumerate                                                                                         // Add index to non-filtered range
            | rngv::filter([this](auto&& p) { return !IsFreeSlotAtIndex(std::get<0>(p)); })                           // Filter out free slots
            | rngv::transform([](auto&& p) -> std::tuple<int32, R&> { return { std::get<0>(p), *std::get<1>(p) }; }); // Convert obj pointer to ref 
    }

    // NOTSA - Get all valid objects - Useful for iteration
    template<typename R = T>
    auto GetAllValid() {
        return GetAllValidWithIndex<R>()
            | rngv::transform([](auto&& p) -> R& { return std::get<1>(p); });
    }

    // Backwards walk over the used slots like the exe's pool loops (`for (i = size - 1; i >= 0; i--) if (slot i is used) ...`): the used flag of a slot is read when the walk ARRIVES at it,
    // so the loop body may delete objects. `GetAllValid() | rngv::reverse` may not: the filter view caches its first valid element, and when the loop deletes it the reverse walk runs
    // past slot 0 (reads pool memory before the flags: crash in CCarCtrl::RemoveDistantCars on a new game, NOTSA-AUDIT regression found by PT-MISSION)
    template<typename R, typename Fn>
    struct ReverseValid {
        CPool* pool;
        struct Sentinel {};
        struct Iterator {
            CPool*  pool;
            int32_t idx;
            Iterator(CPool* p, int32_t i) : pool(p), idx(i) { Settle(); }
            void Settle() { while (idx >= 0 && pool->IsFreeSlotAtIndex((size_t)idx)) { --idx; } }
            decltype(auto) operator*() const { return Fn{}(idx, *(R*)(void*)&pool->m_Storage[idx]); }
            Iterator& operator++() { --idx; Settle(); return *this; }
            bool operator==(Sentinel) const { return idx < 0; }
        };
        Iterator begin() const { return Iterator{ pool, (int32_t)pool->m_Capacity - 1 }; }
        Sentinel end() const { return {}; }
    };
    struct ValidObjFn { template<class U> U& operator()(int32_t, U& o) const { return o; } };
    struct ValidIdxFn { template<class U> std::tuple<int32, U&> operator()(int32_t i, U& o) const { return { i, o }; } };

    template<typename R = T>
    auto GetAllValidReverse() { return ReverseValid<R, ValidObjFn>{ this }; }

    template<typename R = T>
    auto GetAllValidWithIndexReverse() { return ReverseValid<R, ValidIdxFn>{ this }; }

protected:
    // Debug-only poisoning: the exe leaves freed/new object memory untouched, so stale reads (benign there) must stay benign in the run build
    void DoFillDebug(byte fill, StorageType* at = nullptr) {
#ifndef NOTSA_STANDALONE_RUN
        DoFill(fill, at);
#endif
    }

    void DoFill(byte fill, StorageType* at = nullptr) {
        if (at) {
            memset(at, fill, sizeof(StorageType)); /* One object */
        } else {
            memset(m_Storage, fill, sizeof(StorageType) * m_Capacity); /* Whole storage */
        }
    }

    void CheckFill(byte expected, StorageType* at) {
        StorageType fill;
        std::memset(&fill, expected, sizeof(fill));
        if (std::memcmp(at, &fill, sizeof(fill)) != 0) {
            NOTSA_UNREACHABLE("Use-after-free or buffer over/underflow detected at 0x{:x} (Expected fill was 0x{:x})", LOG_PTR(at), expected);
        }
    }

    // 0x5E45E0: the scan starts at the slot AFTER `m_LastFreeSlot`, wraps to 0 once, and leaves `m_LastFreeSlot` on the slot it stopped at
    int32 FindFreeSlot() {
        bool wrapped = false;
        for (;;) {
            if (++m_LastFreeSlot == (int32)m_Capacity) {
                m_LastFreeSlot = 0;
                if (wrapped) {
                    return -1;
                }
                wrapped = true;
            }
            if (m_SlotState[m_LastFreeSlot].IsEmpty) {
                return m_LastFreeSlot;
            }
        }
    }

private:
    StorageType* m_Storage{};           //!< Storage
    SlotState*   m_SlotState{};         //!< States of each slot
    size_t       m_Capacity{};          //!< Max no. of allocated objects (AKA Size)
    int32        m_LastFreeSlot{ -1 };  //!< Last free slot in the storage
    bool         m_OwnsAllocations{};   //!< If the allocated arrays (`m_Storage` and `m_SlotState` is owned by, if so, we need to free them)
    bool         m_DealWithNoMemory{};  //!< If the caller is expected to be able to handle out-of-memory situations (Used for debugging) (AKA m_bIsLocked)
};
VALIDATE_SIZE(CPool<int32>, 0x14);
