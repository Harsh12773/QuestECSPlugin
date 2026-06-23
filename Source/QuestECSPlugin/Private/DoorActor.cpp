#include "DoorActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/TimelineComponent.h"
#include "Curves/CurveFloat.h"

ADoorActor::ADoorActor()
{
    PrimaryActorTick.bCanEverTick = false;
    RootComp = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    SetRootComponent(RootComp);
    DoorMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DoorMesh"));
    DoorMesh->SetupAttachment(RootComp);

    DoorTimeline = CreateDefaultSubobject<UTimelineComponent>(TEXT("DoorTimeline"));
    OpenCurve = nullptr;
}

void ADoorActor::BeginPlay()
{
    Super::BeginPlay();
    StartRot = DoorMesh->GetRelativeRotation();
    TargetRot = StartRot + FRotator(0.f, OpenAngle, 0.f);

    if (OpenCurve && DoorTimeline)
    {
        FOnTimelineFloat Progress;
        Progress.BindUFunction(this, FName("TimelineUpdate"));
        DoorTimeline->AddInterpFloat(OpenCurve, Progress);

        FOnTimelineEvent Finished;
        Finished.BindUFunction(this, FName("TimelineFinished"));
        DoorTimeline->SetTimelineFinishedFunc(Finished);
    }
}

void ADoorActor::OpenDoor()
{
    if (!DoorTimeline) return;
    if (OpenCurve == nullptr)
    {
        // fallback to instant lerp via SetRelativeRotation (no timeline)
        DoorMesh->SetRelativeRotation(TargetRot);
        return;
    }
    DoorTimeline->PlayFromStart();
}

void ADoorActor::TimelineUpdate(float Alpha)
{
    FRotator New = FMath::Lerp(StartRot, TargetRot, Alpha);
    DoorMesh->SetRelativeRotation(New);
}

void ADoorActor::TimelineFinished()
{
    // no-op for now
}

void ADoorActor::ExecuteQuestStateAction_Implementation(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag)
{
    if (ActionTag.IsValid() && ActionTag == OpenDoorActionTag)
    {
        OpenDoor();
    }
}