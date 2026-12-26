#pragma once
#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "HeroAnim.generated.h"

/** The moves every hero has. Another hero only needs clips with these names. */
UENUM()
enum class EMove : uint8 { Idle, Walk, Run, Jump, Fall, Land, Wave, Hold, Push, Wind, Count };

/** The faces every hero has, clips of one picture (tools/heroes/face.py). Only the lids, brows and the corners of the mouth are taken from them. */
UENUM()
enum class EFace : uint8 { Happy, Worry, Wide, Shut, Count };

/** A turn that is laid on top of the clips: which bone, and how far (in the hero's own directions). */
struct FExtraTurn { FName Bone; FQuat Turn; };

USTRUCT()
struct FHeroAnimProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()
	FHeroAnimProxy() {}
	FHeroAnimProxy(UAnimInstance* In) : FAnimInstanceProxy(In) {}
	virtual bool Evaluate(FPoseContext& Output) override;
	const UAnimSequence* Clip[(int)EMove::Count] = {};
	float Time[(int)EMove::Count] = {}, Weight[(int)EMove::Count] = {}, Legs = 0;
	const UAnimSequence* FaceClip[(int)EFace::Count] = {}; float Face[(int)EFace::Count] = {};
	TArray<FExtraTurn> Extra; float Mouth = 0; bool OwnKey = false; float Key = 0;
};

/** Mixes the hero's moves by speed, air and ground. */
UCLASS(Transient)
class UHeroAnim : public UAnimInstance
{
	GENERATED_BODY()
public:
	/** Folder with the clips, for example /Game/Fox/Anim */
	void SetClips(const FString& Folder);
	void Jumped() { JumpTime = 0; }
	void Landed(float Hard) { LandTime = 0; LandWeight = FMath::Clamp(Hard, .35f, 1.f); Kick.X -= 160 * Hard; if (Hard > .3f) BlinkTime = 0; }
	void Wave() { WaveTime = 0; Feel(EFace::Happy, 2.2f); }
	/** Shows a feeling for some seconds. */
	/** The mouth and the head move with the voice for some seconds. */
	void Talk(float Seconds) { TalkTime = Seconds; }
	void Feel(EFace F, float Seconds) { Mood = F; MoodTime = Seconds; }
	/** What is worth looking at: the friend, and the next thing to do. The eyes choose by themselves. */
	TArray<FVector, TInlineAllocator<2>> Sights;
	/** The tin bear: his face is turned a little to his right, and his ears quiver like tin. */
	bool Tin = false;
	/** The material of the eyes; the iris slides over the eyeball. */
	UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> Eyes;
	/** Both hands up on something, as long as this is true. */
	bool Hold = false;
	/** What the hands do: 0 both up under something, 1 push in front, 2 wind a key. */
	int Hands = 0;
	/** The bear runs by his spring: his key turns only as the mission says. Sleepy, 0 to 1: the head and the lids sink like a toy that runs down. */
	bool Clockwork = false; float Sleepy = 0, KeyTurn = 0; void Pop() { NodSpeed -= 7; BlinkTime = 0; } void Yawn() { NodSpeed -= 3.2f; Feel(EFace::Shut, .8f); }
	/** Carried by the train: the legs stand, the tail and the ears feel the ride. */
	bool Riding = false, Leaps = false; FVector Drift = FVector::ZeroVector;
	/** The speed of something that rolls while it is held: the legs walk under the lifted hands. */
	float Pushing = 0;
	/** How many times a foot came down, for the step sounds. */
	int Steps = 0;
	/** Ground speed (cm/s) at which each clip's feet do not slide. */
	float WalkPace = 43, RunPace = 127;
protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override { return new FHeroAnimProxy(this); }
	virtual void NativeUpdateAnimation(float Dt) override;
	UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Clips;
	UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Faces;
	void Live(float Dt, const class ACharacter* C, float Speed, bool Air);
	float FaceNow[(int)EFace::Count] = {}, MoodTime = 0, TalkTime = 0, BlinkTime = 9, NextBlink = 1.5f, NextLook = 0, AirTime = 0, Twitch = 3, SeenYaw = 0; EFace Mood = EFace::Happy; int Sight = -1, SeenSteps = 0;
	FVector2D Glance = FVector2D::ZeroVector, EyeNow = FVector2D::ZeroVector, HeadNow = FVector2D::ZeroVector; FVector SeenSpeed = FVector::ZeroVector, Push = FVector::ZeroVector, Kick = FVector::ZeroVector;
	/** Four springs, each pulled by the one before it: root of the tail to its tip. X nods, Y turns, Z tips, in degrees. The fifth is stiff: ears of tin. */
	FVector Lag[5] = {}, LagSpeed[5] = {};
	float Weight[(int)EMove::Count] = { 1 }, Time[(int)EMove::Count] = {};
	float Phase = 0, JumpTime = 9, LandTime = 9, LandWeight = 1, WaveTime = 9, HoldNow = 0, LegsNow = 0, HandsNow[3] = { 1, 0, 0 }, Nod = 0, NodSpeed = 0;
};
