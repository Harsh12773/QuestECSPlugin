#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "QuestGameplayInterface.h"
#include "DoorActor.generated.h"

class UTimelineComponent;
class UCurveFloat;

UCLASS()
class ADoorActor : public AActor, public IQuestGameplayInterface
{
    GENERATED_BODY()
public:
    ADoorActor();

    UFUNCTION(BlueprintCallable, Category="Door")
    void OpenDoor();

    // IQuestGameplayInterface implementation
    virtual void ExecuteQuestStateAction_Implementation(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag) override;
    virtual void ExecuteQuestRewardAction_Implementation(FGameplayTag ActionTag, FGameplayTag QuestTag, FGameplayTag StateTag) override {}

protected:
    virtual void BeginPlay() override;

    // Timeline & curve
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Door")
    UTimelineComponent* DoorTimeline;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Door")
    UCurveFloat* OpenCurve;

    UFUNCTION()
    void TimelineUpdate(float Alpha);

    UFUNCTION()
    void TimelineFinished();

    UPROPERTY(VisibleAnywhere)
    USceneComponent* RootComp;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* DoorMesh;

    UPROPERTY(EditAnywhere, Category="Door")
    float OpenAngle = 90.f;

    UPROPERTY(EditAnywhere, Category="Door")
    FGameplayTag OpenDoorActionTag;

private:
    FRotator StartRot;
    FRotator TargetRot;
};