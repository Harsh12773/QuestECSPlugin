#pragma once
#include "CoreMinimal.h"
#include "QuestStructs.h"

// Data-oriented Quest ECS (improved):
// - Hot/cold split (SoA): hot arrays for fields iterated per-frame
// - Event -> objective index mapping (TMultiMap-like with TArray per tag)
// - Chunking basics (fixed chunk size) for scalable iteration

// Forward declarations (used by other modules)
struct FQuestWorld;

// Compact entity id: 24-bit index + 8-bit generation
struct FQuestEntityID
{
    uint32 Packed = 0xFFFFFFFFu;
    static FQuestEntityID Invalid() { FQuestEntityID x; x.Packed = 0xFFFFFFFFu; return x; }
    bool IsValid() const { return Packed != 0xFFFFFFFFu; }
    uint32 Index() const { return Packed & 0x00FFFFFFu; }
    uint32 Generation() const { return Packed >> 24; }
};

// Return type for chunk iteration
struct FChunkRange
{
    uint32 Start;
    uint32 Count;
};

// Hot data (frequently read/updated) stored in separate arrays for cache locality
struct FQuestHotData
{
    // parallel arrays
    TArray<uint8> Status;         // (EQuestStatus stored as uint8)
    TArray<uint32> DefinitionIndex;
    TArray<float> StartTime;
    TArray<float> EndTime;

    // helper to ensure capacity
    void Reserve(int32 Count) { Status.Reserve(Count); DefinitionIndex.Reserve(Count); StartTime.Reserve(Count); EndTime.Reserve(Count); }
};

// Cold data (rarely accessed, large structures) stored separately
struct FQuestColdData
{
    TArray<FName> DebugName;
    // Add bigger fields here (texts, arrays, refs to UAssets) to avoid polluting hot cache
    void Reserve(int32 Count) { DebugName.Reserve(Count); }
};

// Per-objective hot data
struct FObjectiveHotData
{
    TArray<uint32> QuestEntityIndex; // backref: which quest index this objective belongs to (UINT32_MAX if none)
    TArray<float> Progress;
    TArray<float> RequiredAmount;

    void Reserve(int32 Count) { QuestEntityIndex.Reserve(Count); Progress.Reserve(Count); RequiredAmount.Reserve(Count); }
};

// Per-objective cold data
struct FObjectiveColdData
{
    TArray<uint32> TypeAndFlags;
    void Reserve(int32 Count) { TypeAndFlags.Reserve(Count); }
};

// Event tag type (could be gameplay tag or simple FName)
using FEventTag = FName;

// A simple event->objective index map for fast lookup
struct FEventObjectiveIndex
{
    // Map tag -> list of objective indices (contiguous TArray for cache)
    TMap<FEventTag, TArray<uint32>> Index;

    void Add(FEventTag Tag, uint32 ObjectiveIndex)
    {
        TArray<uint32>& Arr = Index.FindOrAdd(Tag);
        Arr.Add(ObjectiveIndex);
    }

    const TArray<uint32>* Find(FEventTag Tag) const
    {
        return Index.Find(Tag);
    }

    void Reserve(int32 EstimatedTags, int32 EstimatedEntriesPerTag = 4)
    {
        Index.Reserve(EstimatedTags);
        // can't reserve inner arrays generically here without knowing counts
    }
};

// Small helper chunking constants
static const uint32 QUEST_CHUNK_SIZE = 256;
static const uint32 OBJ_CHUNK_SIZE = 512;

// The runtime quest world implementing the above
struct FQuestWorld
{
    // Hot/Cold split
    FQuestHotData QuestHot;
    FQuestColdData QuestCold;

    FObjectiveHotData ObjHot;
    FObjectiveColdData ObjCold;

    // Active counts (number of valid slots used)
    int32 QuestCount = 0;
    int32 ObjectiveCount = 0;

    // Free-lists for reuse
    TArray<uint32> FreeQuestIndices;
    TArray<uint32> FreeObjectiveIndices;

    // Generations to validate entity handles
    TArray<uint8> Generations;

    // Event index (map EventTag -> list of objective indices)
    FEventObjectiveIndex EventIndex;

    // Queue of quest indices that became completed since last update
    TArray<uint32> CompletedQuestIndices;

    FQuestWorld() = default;
    ~FQuestWorld() = default;

    //-------------------------
    // Reservation helpers
    void ReserveForSizes(int32 ExpectedQuests, int32 ExpectedObjectives)
    {
        QuestHot.Reserve(ExpectedQuests);
        QuestCold.Reserve(ExpectedQuests);
        ObjHot.Reserve(ExpectedObjectives);
        ObjCold.Reserve(ExpectedObjectives);
        Generations.Reserve(ExpectedQuests);
        EventIndex.Reserve(FMath::Max(1, ExpectedObjectives / 4));
        CompletedQuestIndices.Reserve(FMath::Max(8, ExpectedQuests / 8));
    }

    //-------------------------
    // Objective allocation helper
    // Allocates `Count` objective slots and returns start index (by reference).
    // Newly allocated ObjHot.QuestEntityIndex are initialized to UINT32_MAX.
    uint32 AllocateObjectiveSlots(uint32 Count)
    {
        if (Count == 0) return 0;

        uint32 StartIndex = (uint32)ObjHot.QuestEntityIndex.Num();

        // If we have recycled slots, try to reuse them first (simple approach: we use new slots for now)
        for (uint32 i = 0; i < Count; ++i)
        {
            ObjHot.QuestEntityIndex.Add(UINT32_MAX);
            ObjHot.Progress.Add(0.f);
            ObjHot.RequiredAmount.Add(1.f);
            ObjCold.TypeAndFlags.Add(0);
        }

        ObjectiveCount = FMath::Max<int32>(ObjectiveCount, (int)ObjHot.QuestEntityIndex.Num());
        return StartIndex;
    }

    //-------------------------
    // Create a simple touch quest: returns entity id and objective index via out param
    // (kept for compatibility with earlier code)
    FQuestEntityID CreateSimpleTouchQuest(uint32 DefinitionIndex, FName DebugName, uint32& OutObjectiveIndex)
    {
        uint32 QuestIndex;
        uint8 Gen = 0;
        if (FreeQuestIndices.Num())
        {
            QuestIndex = FreeQuestIndices.Pop();
            Gen = Generations[QuestIndex];
        }
        else
        {
            QuestIndex = QuestHot.Status.Add( (uint8)EQuestStatus::Inactive );
            QuestHot.DefinitionIndex.Add( UINT32_MAX );
            QuestHot.StartTime.Add( 0.f );
            QuestHot.EndTime.Add( 0.f );
            QuestCold.DebugName.Add( FName() );
            Generations.Add(0);
        }

        // Initialize hot/cold fields
        QuestHot.Status[QuestIndex] = (uint8)EQuestStatus::Active;
        QuestHot.DefinitionIndex[QuestIndex] = DefinitionIndex;
        QuestHot.StartTime[QuestIndex] = FPlatformTime::Seconds();
        QuestHot.EndTime[QuestIndex] = 0.f;
        QuestCold.DebugName[QuestIndex] = DebugName;

        // Create a single objective for "touch"
        uint32 ObjIndex;
        if (FreeObjectiveIndices.Num())
        {
            ObjIndex = FreeObjectiveIndices.Pop();
            // make sure arrays have slots for this index (rare because we pop from free list that was from these arrays)
            if (ObjIndex >= (uint32)ObjHot.QuestEntityIndex.Num())
            {
                ObjHot.QuestEntityIndex.Add(UINT32_MAX);
                ObjHot.Progress.Add(0.f);
                ObjHot.RequiredAmount.Add(1.f);
                ObjCold.TypeAndFlags.Add(0);
            }
        }
        else
        {
            ObjIndex = ObjHot.QuestEntityIndex.Add( UINT32_MAX );
            ObjHot.Progress.Add( 0.f );
            ObjHot.RequiredAmount.Add( 1.f );
            ObjCold.TypeAndFlags.Add( 0 );
        }

        ObjHot.QuestEntityIndex[ObjIndex] = QuestIndex;
        ObjHot.Progress[ObjIndex] = 0.f;
        ObjHot.RequiredAmount[ObjIndex] = 1.f;

        // Register event index for 'OnTouched' tag
        EventIndex.Add(FName("OnTouched"), ObjIndex);

        // Update counts
        QuestCount = FMath::Max<int32>(QuestCount, QuestIndex + 1);
        ObjectiveCount = FMath::Max<int32>(ObjectiveCount, (int)ObjHot.QuestEntityIndex.Num());

        // Pack entity id
        FQuestEntityID EID;
        uint8 ActualGen = Generations.IsValidIndex(QuestIndex) ? Generations[QuestIndex] : 0;
        EID.Packed = (uint32(ActualGen) << 24) | (QuestIndex & 0x00FFFFFFu);

        OutObjectiveIndex = ObjIndex;
        return EID;
    }

    //-------------------------
    // Create a quest instance from a definition that already has objectives allocated.
    // Caller must have allocated N objective slots for this definition and knows Start & Count.
    // We link those objective slots to the new quest instance.
    FQuestEntityID CreateQuestFromDefinition(uint32 DefinitionIndex, FName DebugName, uint32 ObjStartIndex, uint32 ObjCount, uint32& OutQuestIndex)
    {
        // allocate quest slot
        uint32 QuestIndex;
        if (FreeQuestIndices.Num())
        {
            QuestIndex = FreeQuestIndices.Pop();
            // reuse generation as-is
        }
        else
        {
            QuestIndex = QuestHot.Status.Add((uint8)EQuestStatus::Inactive);
            QuestHot.DefinitionIndex.Add(UINT32_MAX);
            QuestHot.StartTime.Add(0.f);
            QuestHot.EndTime.Add(0.f);
            QuestCold.DebugName.Add(FName());
            Generations.Add(0);
        }

        // init
        QuestHot.Status[QuestIndex] = (uint8)EQuestStatus::Active;
        QuestHot.DefinitionIndex[QuestIndex] = DefinitionIndex;
        QuestHot.StartTime[QuestIndex] = FPlatformTime::Seconds();
        QuestHot.EndTime[QuestIndex] = 0.f;
        QuestCold.DebugName[QuestIndex] = DebugName;

        // link objectives -> quest index
        for (uint32 i = 0; i < ObjCount; ++i)
        {
            uint32 ObjIdx = ObjStartIndex + i;
            if (ObjIdx < (uint32)ObjHot.QuestEntityIndex.Num())
            {
                ObjHot.QuestEntityIndex[ObjIdx] = QuestIndex;
                // ensure progress/required amount already set up by definition allocation
            }
        }

        // Update counts
        QuestCount = FMath::Max<int32>(QuestCount, (int)QuestIndex + 1);
        ObjectiveCount = FMath::Max<int32>(ObjectiveCount, (int)ObjHot.QuestEntityIndex.Num());

        // Pack entity id
        FQuestEntityID EID;
        uint8 ActualGen = Generations.IsValidIndex(QuestIndex) ? Generations[QuestIndex] : 0;
        EID.Packed = (uint32(ActualGen) << 24) | (QuestIndex & 0x00FFFFFFu);

        OutQuestIndex = QuestIndex;
        return EID;
    }

    //-------------------------
    // Called when an event occurs: applies progress to all objectives indexed by tag
    // This is already very cheap: we only iterate objective indices registered for this tag.
    void PublishEvent(FEventTag Tag, float Amount = 1.0f)
    {
        const TArray<uint32>* ObjArray = EventIndex.Find(Tag);
        if (!ObjArray) return;
        // iterate and update progress (hot-cache friendly)
        for (uint32 ObjIdx : *ObjArray)
        {
            if (ObjIdx >= (uint32)ObjHot.Progress.Num()) continue;
            ObjHot.Progress[ObjIdx] += Amount;
            // clamp
            if (ObjHot.Progress[ObjIdx] > ObjHot.RequiredAmount[ObjIdx])
            {
                ObjHot.Progress[ObjIdx] = ObjHot.RequiredAmount[ObjIdx];
            }
        }
    }

    //-------------------------
    // Efficient completion check using hot arrays; chunked iteration recommended for very large arrays
    // This now pushes completed quest indices into CompletedQuestIndices for the subsystem to handle.
    void UpdateCompletionChecks()
    {
        int32 Total = ObjHot.Progress.Num();
        for (int32 i = 0; i < Total; ++i)
        {
            uint32 OwnerQuest = ObjHot.QuestEntityIndex[i];
            if (OwnerQuest == UINT32_MAX) continue;

            // skip if objective hasn't reached required amount
            if (ObjHot.Progress[i] < ObjHot.RequiredAmount[i]) continue;

            // objective reached target -> mark quest completed
            if (int32(OwnerQuest) < QuestHot.Status.Num())
            {
                if (QuestHot.Status[OwnerQuest] != (uint8)EQuestStatus::Completed)
                {
                    QuestHot.Status[OwnerQuest] = (uint8)EQuestStatus::Completed;
                    // push to completed queue (avoid duplicates using AddUnique to be safe)
                    CompletedQuestIndices.AddUnique(OwnerQuest);
                }
            }
        }
    }

    //-------------------------
    // Completed queue accessors (subsystem should drain this)
    const TArray<uint32>& GetCompletedQueue() const { return CompletedQuestIndices; }
    void ClearCompletedQueue() { CompletedQuestIndices.Reset(); }

    //-------------------------
    // Helpers to query quest status by entity id
    EQuestStatus GetQuestStatus(FQuestEntityID EID) const
    {
        if (!EID.IsValid()) return EQuestStatus::Inactive;
        uint32 idx = EID.Index();
        if (idx >= static_cast<uint32>(QuestHot.Status.Num())) return EQuestStatus::Inactive;
        return (EQuestStatus)QuestHot.Status[idx];
    }

    // Utility: get objective count currently allocated
    int32 GetObjectiveCount() const { return ObjHot.QuestEntityIndex.Num(); }
    // Utility: get quest count currently allocated
    int32 GetQuestCount() const { return QuestHot.Status.Num(); }
};
