#include "HeroAnim.h"
#include "AnimationRuntime.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

bool FHeroAnimProxy::Evaluate(FPoseContext& Output)
{
	Output.ResetToRefPose();
	float Total = 0;
	for (int i = 0; i < (int)EMove::Count; i++)
	{
		if (!Clip[i] || Weight[i] < .003f) continue;
		FPoseContext One(Output);
		One.ResetToRefPose();
		FAnimationPoseData Data(One);
		Clip[i]->GetAnimationPose(Data, FAnimExtractContext((double)Time[i], false));
		Total += Weight[i];
		const float A = Weight[i] / Total;
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex()) Output.Pose[Bone].BlendWith(One.Pose[Bone], A);
	}
	if (Legs > .003f && Clip[(int)EMove::Walk])
	{	// pushing: the feet of the walk under the hands of the hold
		FPoseContext One(Output); One.ResetToRefPose(); FAnimationPoseData Data(One);
		Clip[(int)EMove::Walk]->GetAnimationPose(Data, FAnimExtractContext((double)Time[(int)EMove::Walk], false));
		const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const FString N = Bones.GetReferenceSkeleton().GetBoneName(Bones.MakeMeshPoseIndex(Bone).GetInt()).ToString();
			if (N.StartsWith(TEXT("leg")) || N.StartsWith(TEXT("shin")) || N.StartsWith(TEXT("foot")) || N.StartsWith(TEXT("hips"))) Output.Pose[Bone].BlendWith(One.Pose[Bone], Legs);
		}
	}
	const FBoneContainer& All = Output.Pose.GetBoneContainer();
	for (int i = 0; i < (int)EFace::Count; i++)
	{	// the face lies over every move; Shut is the last, so a blink closes any face
		if (!FaceClip[i] || Face[i] < .003f) continue;
		FPoseContext One(Output); One.ResetToRefPose(); FAnimationPoseData Data(One);
		FaceClip[i]->GetAnimationPose(Data, FAnimExtractContext(0., false));
		for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		{
			const FString N = All.GetReferenceSkeleton().GetBoneName(All.MakeMeshPoseIndex(Bone).GetInt()).ToString();
			if (N.StartsWith(TEXT("lid")) || (i != (int)EFace::Shut && (N.StartsWith(TEXT("brow")) || N.StartsWith(TEXT("mouth"))))) Output.Pose[Bone].BlendWith(One.Pose[Bone], FMath::Min(1.f, Face[i]));
		}
	}
	if (FMath::Abs(Mouth) > .01f) for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
		if (All.GetReferenceSkeleton().GetBoneName(All.MakeMeshPoseIndex(Bone).GetInt()).ToString().StartsWith(TEXT("mouth")))
		{ FQuat Up = FQuat::Identity; for (FCompactPoseBoneIndex P = All.GetParentBoneIndex(Bone); P.IsValid(); P = All.GetParentBoneIndex(P)) Up = Output.Pose[P].GetRotation() * Up; Output.Pose[Bone].AddToTranslation(Up.UnrotateVector(FVector(0, 0, 1.1f * Mouth))); }
	Output.Pose.NormalizeRotations();
	if (OwnKey)
	{	// the clips turn the key all the time; here it turns only as far as it was wound
		const int32 I = All.GetPoseBoneIndexForBoneName(TEXT("key")); const FCompactPoseBoneIndex Bone = I == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : All.MakeCompactPoseIndex(FMeshPoseBoneIndex(I));
		if (Bone.IsValid()) Output.Pose[Bone].SetRotation(All.GetRefPoseTransform(Bone).GetRotation() * FQuat(FVector(0, 1, 0), FMath::DegreesToRadians(Key)));
	}
	for (const FExtraTurn& E : Extra)
	{	// a turn in the hero's own directions, brought into the bone's parent
		const int32 I = All.GetPoseBoneIndexForBoneName(E.Bone); if (I == INDEX_NONE) continue;
		const FCompactPoseBoneIndex Bone = All.MakeCompactPoseIndex(FMeshPoseBoneIndex(I)); if (!Bone.IsValid()) continue;
		FQuat Up = FQuat::Identity; for (FCompactPoseBoneIndex P = All.GetParentBoneIndex(Bone); P.IsValid(); P = All.GetParentBoneIndex(P)) Up = Output.Pose[P].GetRotation() * Up;
		Output.Pose[Bone].SetRotation((Up.Inverse() * E.Turn * Up * Output.Pose[Bone].GetRotation()).GetNormalized());
	}
	return true;
}

void UHeroAnim::SetClips(const FString& Folder)
{
	Clips.Reset();
	const UEnum* E = StaticEnum<EMove>();
	for (int i = 0; i < (int)EMove::Count; i++)
	{
		const FString N = E->GetNameStringByIndex(i);
		Clips.Add(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, *N, *N)));
		if (!Clips.Last()) UE_LOG(LogTemp, Warning, TEXT("HERO clip missing: %s/%s"), *Folder, *N);
	}
	Faces.Reset(); const UEnum* F = StaticEnum<EFace>();
	for (int i = 0; i < (int)EFace::Count; i++)
	{
		const FString N = F->GetNameStringByIndex(i);
		Faces.Add(LoadObject<UAnimSequence>(nullptr, *FString::Printf(TEXT("%s/%s.%s"), *Folder, *N, *N)));
		if (!Faces.Last()) UE_LOG(LogTemp, Warning, TEXT("HERO face missing: %s/%s"), *Folder, *N);
	}
}

void UHeroAnim::Live(float Dt, const ACharacter* C, float Speed, bool Air)
{
	USkeletalMeshComponent* Body = GetSkelMeshComponent(); if (!Body || Dt <= 0) return;
	Dt = FMath::Min(Dt, .05f); MoodTime -= Dt; TalkTime -= Dt; BlinkTime += Dt; NextBlink -= Dt; NextLook -= Dt; Twitch -= Dt; AirTime = Air ? AirTime + Dt : 0;
	// ---- the feeling
	float Want[(int)EFace::Count] = {}; for (int n = 0; n < 4; n++) { const float H = Dt / 4; NodSpeed += (Sleepy - Nod) * 62 * H; NodSpeed *= FMath::Exp(-6.5f * H); Nod = FMath::Clamp(Nod + NodSpeed * H, -.6f, 1.25f); }      // the head sinks and pops up on a soft spring
	if (MoodTime > 0) Want[(int)Mood] = 1;
	else if (AirTime > .12f) Want[(int)EFace::Wide] = AirTime > .5f ? 1.f : .6f;
	else if (Sleepy > .5f) Want[(int)EFace::Happy] = .55f;      // sleepy and content, never sad
	else if (Hold) Want[(int)EFace::Worry] = Hands ? .25f : Tin ? .8f : .3f;
	else if (Sight == 0 && Speed < 20) Want[(int)EFace::Happy] = .45f;  // a small smile for the friend
	for (int i = 0; i < (int)EFace::Shut; i++) FaceNow[i] = FMath::FInterpTo(FaceNow[i], Want[i], Dt, 9);
	// ---- blinking: fast down, a little slower up, sometimes twice
	if (NextBlink < 0) { BlinkTime = 0; NextBlink = FMath::FRand() < .2f ? .32f : FMath::FRandRange(1.8f, 4.6f); }
	const float Down = .075f, Stay = Tin ? .06f : .035f, Rise = Tin ? .20f : .14f;
	FaceNow[(int)EFace::Shut] = BlinkTime < Down ? BlinkTime / Down : BlinkTime < Down + Stay ? 1.f : FMath::Square(1 - FMath::Clamp((BlinkTime - Down - Stay) / Rise, 0.f, 1.f));
	FaceNow[(int)EFace::Shut] = FMath::Max(FaceNow[(int)EFace::Shut], .52f * FMath::Clamp(Nod, 0.f, 1.f)); if (Mood == EFace::Shut && MoodTime > 0) FaceNow[(int)EFace::Shut] = FMath::Max(FaceNow[(int)EFace::Shut], FMath::Min(1.f, MoodTime * 4));
	// ---- where the eyes look, in degrees to the right and up; they jump, and the head follows slowly
	const FTransform Me = C->GetActorTransform(); const FVector From = Body->GetBoneLocation(TEXT("head")) + FVector(0, 0, Tin ? 26 : 14);
	auto Way = [&](int i, FVector2D& Out) { if (!Sights.IsValidIndex(i)) return false; const FVector D = Me.InverseTransformVectorNoScale(Sights[i] - From); Out = FVector2D(FMath::RadiansToDegrees(FMath::Atan2(D.Y, D.X)), FMath::RadiansToDegrees(FMath::Atan2(D.Z, D.Size2D()))); return D.Size() > 40 && FMath::Abs(Out.X) < 85; };
	FVector2D To(0, 0);
	if (NextLook < 0)
	{
		const float R = FMath::FRand(); const int Was = Sight; Sight = R < .45f ? 0 : R < .7f ? 1 : -1; if (Speed > 120 && Sight == 0) Sight = -1;
		Glance = FVector2D(FMath::FRandRange(-24.f, 24.f), FMath::FRandRange(-9.f, 11.f)); NextLook = Sight < 0 ? FMath::FRandRange(.5f, 1.6f) : FMath::FRandRange(1.2f, 3.f);
		if (Was != Sight && FMath::FRand() < .4f) NextBlink = FMath::Min(NextBlink, .02f);      // people blink when they look away
	}
	if (Sight >= 0 && !Way(Sight, To)) Sight = -1;
	if (Sight < 0) To = Glance;
	const FVector2D Face(Tin ? 10 : 2, Tin ? -7 : 4);                     // where the face looks when nothing turns it
	const FVector2D Off(FMath::Clamp(To.X - Face.X, -70., 70.), FMath::Clamp(To.Y - Face.Y, -45., 45.));
	const float Still = 1 - FMath::SmoothStep(60.f, 180.f, Speed) * .6f;
	HeadNow = FMath::Vector2DInterpTo(HeadNow, FVector2D(FMath::Clamp(Off.X * .42, -19., 19.), FMath::Clamp(Off.Y * .45, -14., 16.)) * Still * (Hold ? .4f : 1.f), Dt, Tin ? 3.2f : 4.6f);
	const FVector2D Rest = Off - HeadNow, Slide(FMath::Clamp(-Rest.X / 62, -.40, .40), FMath::Clamp(Rest.Y / 58, -.26, .24));
	EyeNow = FMath::Vector2DInterpTo(EyeNow, Slide, Dt, 26);
	for (UMaterialInstanceDynamic* E : Eyes) if (E) { E->SetScalarParameterValue(TEXT("LookX"), EyeNow.X); E->SetScalarParameterValue(TEXT("LookY"), EyeNow.Y); }
	// ---- what hangs on the body comes a moment later
	const FVector V = Riding ? Drift : C->GetVelocity(), A = Me.InverseTransformVectorNoScale((V - SeenSpeed) / Dt); const float Yaw = C->GetActorRotation().Yaw, Spin = FMath::FindDeltaAngleDegrees(SeenYaw, Yaw) / Dt; SeenSpeed = V; SeenYaw = Yaw;
	const FVector Pull(FMath::Clamp(A.X * .016, -16., 16.) + FMath::Clamp(V.Z * .055, -24., 24.), FMath::Clamp(-Spin * .07f, -26.f, 26.f), FMath::Clamp(-A.Y * .012, -12., 12.));
	Push = FMath::VInterpTo(Push, Pull + (Riding ? FVector(Drift.Size() * .09 + 4 * FMath::Sin(BlinkTime * 7), 0, 0) : FVector::ZeroVector), Dt, 14);
	if (Tin && Steps != SeenSteps) LagSpeed[4].Z += (Steps & 1 ? 1 : -1) * FMath::Min(170.f, 60 + Speed * .6f); SeenSteps = Steps;
	if (Twitch < 0) { Twitch = FMath::FRandRange(1.6f, 5.f); LagSpeed[4] += FVector(FMath::FRandRange(-1.f, 1.f), 0, FMath::RandBool() ? 1 : -1) * (Tin ? 90 : 210); }
	LagSpeed[0] += Kick; LagSpeed[4] += Kick * 2; Kick = FVector::ZeroVector;
	const float Stiff[5] = { 150, 120, 95, 75, Tin ? 900.f : 420.f }, Damp[5] = { 11, 9, 7.5f, 6.5f, Tin ? 7.f : 13.f };
	for (int n = 0; n < 4; n++) for (int i = 0; i < 5; i++)
	{	const float H = Dt / 4; LagSpeed[i] += ((i == 0 || i == 4 ? Push : Lag[i - 1]) - Lag[i]) * Stiff[i] * H; LagSpeed[i] *= FMath::Exp(-Damp[i] * H); Lag[i] += LagSpeed[i] * H; }
	FHeroAnimProxy& P = GetProxyOnGameThread<FHeroAnimProxy>(); P.Extra.Reset(); const FQuat Rel = Body->GetRelativeRotation().Quaternion();
	auto Add = [&](const TCHAR* Bone, const FVector& T) { P.Extra.Add({ FName(Bone), Rel.Inverse() * FRotator(FMath::Clamp(T.X, -45., 45.), FMath::Clamp(T.Y, -45., 45.), FMath::Clamp(T.Z, -45., 45.)).Quaternion() * Rel }); };      // parents first
	const float Beat = TalkTime > 0 ? FMath::Sin(TalkTime * 17) * (.6f + .4f * FMath::Sin(TalkTime * 5.3f)) * FMath::Min(1.f, TalkTime * 4) : 0;
	const FVector Look(HeadNow.Y + 2.2f * Beat, HeadNow.X, 0);
	if (Tin) { const FVector Sink(-Nod, 0, 0); Add(TEXT("chest"), Lag[0] * .12 + Sink * 8); Add(TEXT("head"), Look * (1 - .6f * FMath::Clamp(Nod, 0.f, 1.f)) + Lag[1] * .3 + Sink * 19 + FVector(0, 0, 4 * Nod)); Add(TEXT("ear_R"), Lag[4] * .55 + FVector(0, 0, 9 * Nod)); Add(TEXT("ear_L"), Lag[4] * -.45 - FVector(0, 0, 9 * Nod)); if (!Clockwork) Add(TEXT("key"), Lag[1] * .7); }
	else
	{
		Add(TEXT("chest"), Lag[0] * .15); Add(TEXT("head"), Look + Lag[0] * .2); Add(TEXT("ear_R"), Lag[4] * .55 + Lag[1] * .5); Add(TEXT("ear_L"), Lag[1] * .7 - FVector(0, 0, Lag[4].Z * .25)); Add(TEXT("bag"), FVector(-Lag[1].X, Lag[1].Y, -Lag[1].Z) * 1.1);
		Add(TEXT("tail1"), Lag[0] * .40); Add(TEXT("tail2"), Lag[1] * .45); Add(TEXT("tail3"), Lag[2] * .50); Add(TEXT("tail4"), Lag[3] * .55);
	}
	for (int i = 0; i < (int)EFace::Count; i++) { P.FaceClip[i] = Faces.IsValidIndex(i) ? Faces[i].Get() : nullptr; P.Face[i] = FaceNow[i]; }
	P.Mouth = Beat; P.OwnKey = Clockwork; P.Key = KeyTurn;
}

void UHeroAnim::NativeUpdateAnimation(float Dt)
{
	const ACharacter* C = Cast<ACharacter>(TryGetPawnOwner());
	if (!C || Clips.Num() < (int)EMove::Count) return;
	const float Speed = Riding ? 0 : Pushing > 1 ? Pushing : C->GetVelocity().Size2D();
	const bool Air = Riding ? Leaps : C->GetCharacterMovement()->IsFalling();
	JumpTime += Dt; LandTime += Dt; WaveTime += Dt;
	auto Len = [&](EMove M) { return Clips[(int)M] ? Clips[(int)M]->GetPlayLength() : 1.f; };

	float Want[(int)EMove::Count] = {};
	const float Run = FMath::SmoothStep(80.f, 190.f, Speed), Go = FMath::SmoothStep(4.f, 45.f, Speed);
	Want[(int)EMove::Idle] = 1 - Go; Want[(int)EMove::Walk] = Go * (1 - Run); Want[(int)EMove::Run] = Go * Run;
	auto Over = [&](EMove M, float W) { for (float& X : Want) X *= 1 - W; Want[(int)M] += W; };
	if (!Air && WaveTime < Len(EMove::Wave)) Over(EMove::Wave, 1 - Go);
	HoldNow = FMath::FInterpConstantTo(HoldNow, Hold ? 1.f : 0.f, Dt, 5.f); static const EMove Kinds[] = { EMove::Hold, EMove::Push, EMove::Wind }; float Sum = 0; for (int i = 0; i < 3; i++) Sum += HandsNow[i] = HoldNow < .02f ? i == Hands : FMath::FInterpConstantTo(HandsNow[i], i == Hands ? 1.f : 0.f, Dt, 5.f);
	if (HoldNow > 0) { for (float& X : Want) X *= 1 - HoldNow; for (int i = 0; i < 3; i++) Want[(int)Kinds[i]] += HoldNow * HandsNow[i] / FMath::Max(.01f, Sum); }
	if (Air) { const bool Up = JumpTime < .28f; Over(Up ? EMove::Jump : EMove::Fall, 1); }
	else if (LandTime < Len(EMove::Land)) Over(EMove::Land, LandWeight * (1 - Go * .55f) * (1 - LandTime / Len(EMove::Land)));

	LegsNow = FMath::FInterpTo(LegsNow, Pushing > 5 ? HoldNow : 0.f, Dt, 9);
	const float K = 1 - FMath::Exp(-Dt * (Air || LandTime < .1f ? 24.f : 12.f));
	for (int i = 0; i < (int)EMove::Count; i++) Weight[i] += (Want[i] - Weight[i]) * K;

	// walk and run share one phase, so the same foot is always down
	const float Pace = FMath::Lerp(Speed / WalkPace / Len(EMove::Walk), Speed / RunPace / Len(EMove::Run), Run);
	const float Was = Phase;
	Phase = FMath::Fmod(Phase + Dt * FMath::Min(Pace, 4.6f), 1.f);
	if (!Air && Go > .35f && (int)(Was * 2) != (int)(Phase * 2)) Steps++;
	Time[(int)EMove::Walk] = Phase * Len(EMove::Walk); Time[(int)EMove::Run] = Phase * Len(EMove::Run);
	Time[(int)EMove::Idle] = FMath::Fmod(Time[(int)EMove::Idle] + Dt, Len(EMove::Idle)); Time[(int)EMove::Fall] = FMath::Fmod(Time[(int)EMove::Fall] + Dt, Len(EMove::Fall));
	Time[(int)EMove::Hold] = FMath::Fmod(Time[(int)EMove::Hold] + Dt, Len(EMove::Hold)); for (EMove M : { EMove::Push, EMove::Wind }) Time[(int)M] = FMath::Fmod(Time[(int)M] + Dt, Len(M));
	Time[(int)EMove::Jump] = FMath::Min(.17f + JumpTime, Len(EMove::Jump)); Time[(int)EMove::Land] = FMath::Min(LandTime, Len(EMove::Land)); Time[(int)EMove::Wave] = FMath::Min(WaveTime, Len(EMove::Wave));

	Live(Dt, C, Speed, Air);
	FHeroAnimProxy& P = GetProxyOnGameThread<FHeroAnimProxy>(); P.Legs = LegsNow;
	for (int i = 0; i < (int)EMove::Count; i++) { P.Clip[i] = Clips[i]; P.Time[i] = Time[i]; P.Weight[i] = Weight[i]; }
}
