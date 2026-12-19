#include "AshenRelayProbeTarget.h"
#include "AshenRelayAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "TimerManager.h"

AAshenRelayProbeTarget::AAshenRelayProbeTarget()
{
	bReplicates = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	auto* Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("ProbeCapsule"));
	SetRootComponent(Capsule);
	Capsule->InitCapsuleSize(32.f, 80.f);
	Capsule->SetCollisionProfileName(TEXT("Pawn"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TargetBody"));
	Body->SetupAttachment(Capsule);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder"));
	Body->SetStaticMesh(Cylinder.Object);
	Body->SetRelativeScale3D(FVector(0.64, 0.64, 1.6));
	Tags.Add(TEXT("Lockable"));
	Tags.Add(TEXT("MeleeTarget"));
	ASC = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("ASC"));
	ASC->SetIsReplicated(true);
	ASC->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
	Attributes = CreateDefaultSubobject<UAshenRelayAttributeSet>(TEXT("Attributes"));
	ASC->AddAttributeSetSubobject(Attributes.Get());
}

void AAshenRelayProbeTarget::BeginPlay()
{
	Super::BeginPlay();
	ASC->InitAbilityActorInfo(this, this);
	ASC->GetGameplayAttributeValueChangeDelegate(UAshenRelayAttributeSet::GetHealthAttribute())
		.AddUObject(this, &AAshenRelayProbeTarget::OnHealthChanged);
}

void AAshenRelayProbeTarget::OnHealthChanged(const FOnAttributeChangeData& Change)
{
	if (Change.NewValue >= Change.OldValue || GetNetMode() == NM_DedicatedServer) return;
	++Reactions;
	Body->SetRelativeRotation(FRotator(-16.f, 0.f, 0.f));
	GetWorldTimerManager().SetTimer(ResetPulse, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		Body->SetRelativeRotation(FRotator::ZeroRotator);
	}), 0.16f, false);
}

UAbilitySystemComponent* AAshenRelayProbeTarget::GetAbilitySystemComponent() const
{
	return ASC.Get();
}

float AAshenRelayProbeTarget::GetProbeHealth() const
{
	return Attributes->GetHealth();
}
