#include "Mission.h"
#include "Hero.h"
#include "HeroAnim.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UnrealClient.h"

static const FVector LampAt(345, -345, 0);
static const float RampLong = 400, RampTilt = 36, GateRise = 112;

AMission::AMission() { PrimaryActorTick.bCanEverTick = true; }

AMission* AMission::Get(const UObject* Where) { const AHeroGame* G = Cast<AHeroGame>(UGameplayStatics::GetGameMode(Where)); return G ? G->Mission.Get() : nullptr; }

void AMission::BeginPlay()
{
	Super::BeginPlay(); Ready = true;
	for (TActorIterator<AActor> A(GetWorld()); A; ++A) for (const FName& T : A->Tags) if (T.ToString().StartsWith(TEXT("m_"))) Part.Add(T, *A);
	for (const FName& N : Names()) if (!Part.Contains(N)) { UE_LOG(LogTemp, Error, TEXT("MISSION piece missing: %s"), *N.ToString()); Ready = false; }
	Bot = FParse::Param(FCommandLine::Get(), TEXT("mission")); Slow = FParse::Param(FCommandLine::Get(), TEXT("slow")); All = FParse::Param(FCommandLine::Get(), TEXT("all")); Painting = FString(FCommandLine::Get()).Contains(TEXT("-still="));
}

void AMission::Tick(float Dt)
{	// one arrow for each hero; it goes away when the hero is there
	Super::Tick(Dt); if (!Open) return;
	Clock += Dt;
	for (TActorIterator<AHero> H(GetWorld()); H; ++H)
	{
		AActor* A = Part.FindRef(H->Bear ? "m_arrowbear" : "m_arrowfox"); FVector At; if (!A) continue;
		const bool On = !Painting && !Done() && H->Held < 0 && Near(*H) < 0 && Next(*H, At); float To = 1, &Big = Arrow[H->Bear]; if (!On) Big = 0;
		if (On) for (TActorIterator<AHero> F(GetWorld()); F; ++F)
		{	// small before it could cover a face: his own when he comes close or jumps, and the friend's
			const FVector P = F->GetActorLocation(), Head = P + FVector(0, 0, F->GetSimpleCollisionHalfHeight() * .55f); const float R = F->GetSimpleCollisionRadius();
			To = FMath::Min(To, *F == *H ? FMath::SmoothStep(R + 55, R + 120, (float)FVector::Dist2D(P, At)) : FMath::SmoothStep(R + 20, R + 60, (float)FVector::Dist(Head, At)));
		}
		Big = FMath::FInterpTo(Big, On ? To : 0, Dt, 12); A->SetActorHiddenInGame(!On || Big < .04f); A->SetActorScale3D(FVector(FMath::Max(.01f, Big)));
		if (On) A->SetActorLocationAndRotation(At + FVector(0, 0, 9 * FMath::Sin(Clock * 3.6f + H->Bear)), FRotator(0, Clock * 70, 0));
	}
}

void AMission::Sound(const TCHAR* Name, FVector At, float Loud, float Pitch)
{
	if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sounds/%s.%s"), Name, Name))) UGameplayStatics::PlaySoundAtLocation(this, S, At, Loud, Pitch);
	else UE_LOG(LogTemp, Warning, TEXT("HERO sound missing: %s"), Name);
}

void AMission::Turn(bool There, FVector From, FVector To, float Angle, float Blend)
{
	if (There) { Show = GetWorld()->SpawnActor<ACameraActor>(From, (To - From).Rotation()); Show->GetCameraComponent()->SetConstraintAspectRatio(false); Show->GetCameraComponent()->SetFieldOfView(Angle); }
	for (FConstPlayerControllerIterator P = GetWorld()->GetPlayerControllerIterator(); P; ++P) if (P->Get() && P->Get()->GetPawn())
	{
		P->Get()->SetViewTargetWithBlend(There ? (AActor*)Show : P->Get()->GetPawn(), Blend, VTBlend_Cubic);
		if (AHero* H = Cast<AHero>(P->Get()->GetPawn())) if (There) H->Cheer();
	}
}

void AMission::Pictures(float Longest)
{
	if (Clock > Shot * 1.f && Shot < 80) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("demo/%02d.png"), Shot++), true, false);
	if (All && Done()) return;      // the next mission begins
	if (DoneTime > 8 || Clock > Longest + (Slow ? 40 : 0)) { UE_LOG(LogTemp, Display, TEXT("MISSION %s"), Done() ? TEXT("FINISHED") : TEXT("NOT FINISHED")); FGenericPlatformMisc::RequestExit(false); }
}

void AMission::Dark(float From, float To, float Long) { for (FConstPlayerControllerIterator P = GetWorld()->GetPlayerControllerIterator(); P; ++P) if (P->Get() && P->Get()->PlayerCameraManager) P->Get()->PlayerCameraManager->StartCameraFade(From, To, Long, FLinearColor(.02f, .008f, .004f), false, true); }

void ALampMission::BeginPlay()
{
	Super::BeginPlay(); if (!Ready) return;
	GateHome = Part["m_gate"]->GetActorLocation(); CogHome[0] = Part["m_cog0"]->GetActorLocation(); CogHome[1] = Part["m_cog1"]->GetActorLocation();
	LightFull = Part["m_light"]->FindComponentByClass<UPointLightComponent>()->Intensity; Open = true;
	if (Painting) Power = 1;      // in the painting the lamp is lit
}

bool ALampMission::Next(const AHero* H, FVector& At) const
{
	if (H->Bear) At = Cog[0] <= 0 ? FVector(192, 318, 215) : Cog[1] <= 0 ? FVector(-400, -326, 175) : FVector(400, -165, 245);
	else At = Cog[0] <= 0 ? (Amount[Gate] > .6f ? FVector(60, 335, 215) : FVector(60, 250, 150)) : Cog[1] <= 0 ? (Amount[Ramp] > .6f ? CogHome[1] + FVector(0, 0, 75) : FVector(-70, -400, 130)) : H->GetActorLocation().Z > 80 ? FVector(215, -335, 250) : FVector(60, -320, 150);
	return true;
}

FVector ALampMission::Stand(int Hold, const AHero* H) const
{
	static const FVector At[] = { FVector(192, 264, 0), FVector(-362, -256, 0), FVector(400, -90, 0) };
	return Hold == Lamp ? H->GetActorLocation() : At[Hold] + FVector(0, 0, H->GetActorLocation().Z);
}

float ALampMission::Look(int Hold, const AHero* H) const { return Hold == Gate ? 90 : Hold == Lamp ? (LampAt - H->GetActorLocation()).Rotation().Yaw : -90; }

int ALampMission::Near(const AHero* H, float More) const
{
	const FVector P = H->GetActorLocation();
	if (!H->Bear) return !Done() && P.Z > 112 && FVector::Dist2D(P, LampAt) < 150 + More ? Lamp : -1;
	for (int i : { Gate, Ramp, Lever }) if (!(i == Lever && Done()) && P.Z < 150 && FVector::Dist2D(P, Stand(i, H)) < 100 + More) return i;
	return -1;
}

FString ALampMission::Goal() const
{
	if (Done()) return TEXT("أضاء المصباح. أحسنتما!");
	const int N = Count();
	return N == 2 ? TEXT("أمسكا معًا: الدب يسحب الذراع، والثعلبة تمسك المصباح") : N ? TEXT("بقي ترس واحد. المصباح ينتظر") : TEXT("انطفأ المصباح. ابحثا عن ترسيه الذهبيين");
}

FString ALampMission::Word(const AHero* H) const
{
	const int N = H->Held >= 0 ? H->Held : Near(H);
	if (N < 0) return FString();
	if (N >= Lever && Count() < 2) return TEXT("لا يعمل بعد، ينقصه ترس");
	if (H->Held >= 0) return N >= Lever ? (Amount[N == Lever ? (int)Lamp : (int)Lever] > .5f ? TEXT("معًا!") : TEXT("انتظر صديقك")) : TEXT("لا تتركه!");
	return N == Gate ? TEXT("ارفع الباب") : N == Ramp ? TEXT("ارفع اللوح") : N == Lever ? TEXT("اسحب الذراع") : TEXT("أمسكي المصباح");
}

bool ALampMission::Blocked(int Hold) const
{	// nothing comes down on a head
	for (TActorIterator<AHero> H(GetWorld()); H; ++H)
	{
		const FVector P = H->GetActorLocation(); const float R = H->GetSimpleCollisionRadius(), Feet = P.Z - H->GetSimpleCollisionHalfHeight();
		if (Hold == Gate && FMath::Abs(P.X - GateHome.X) < 60 + R && FMath::Abs(P.Y - GateHome.Y) < 8 + R && Feet < 100) return true;
		const float X = Part["m_ramp"]->GetActorLocation().X - P.X, Top = FMath::Tan(FMath::DegreesToRadians(RampTilt * Amount[Ramp])) * X;
		if (Hold == Ramp && X > 20 && X < RampLong && FMath::Abs(P.Y - Part["m_ramp"]->GetActorLocation().Y) < 55 + R && Feet < Top - 25) return true;
	}
	return false;
}

void ALampMission::Tick(float Dt)
{
	Super::Tick(Dt); if (!Ready) return;
	bool Now[Holds] = {};
	for (TActorIterator<AHero> H(GetWorld()); H; ++H) if (H->Held >= 0) Now[H->Held] = true;
	for (int i = 0; i < Holds; i++)
	{
		const float Old = Amount[i], To = Now[i] || (Done() && i != Ramp) ? 1 : 0;
		if (To > Old) Amount[i] = FMath::Min(1.f, Old + Dt / (i == Lamp ? .25f : 1.1f)); else if (i >= Lever || !Blocked(i)) Amount[i] = FMath::Max(0.f, Old - Dt / .8f);
		if (Now[i] != Was[i])
		{
			if (i == Gate || i == Ramp) Sound(i == Gate ? TEXT("door_open_01") : TEXT("creak_01"), i == Gate ? GateHome : Part["m_ramp"]->GetActorLocation(), Now[i] ? .5f : .25f, Now[i] ? .9f : 1.1f);
			else if (Now[i]) Sound(TEXT("metal_latch"), Part["m_lever"]->GetActorLocation(), .5f);
			Was[i] = Now[i];
		}
		if (Old > 0 && Amount[i] == 0 && i < Lever) Sound(i == Gate ? TEXT("wood_light") : TEXT("plank"), i == Gate ? GateHome : Part["m_ramp"]->GetActorLocation(), .6f);
	}
	const float Lift = FMath::SmoothStep(0.f, 1.f, Amount[Gate]);
	Part["m_gate"]->SetActorLocation(GateHome + FVector(0, 0, GateRise * Lift)); Part["m_ramp"]->SetActorRotation(FRotator(-RampTilt * Amount[Ramp], 0, 0)); Part["m_lever"]->SetActorRotation(FRotator(0, 0, FMath::Lerp(-40.f, 6.f, FMath::SmoothStep(0.f, 1.f, Amount[Lever]))));

	for (int i = 0; i < 2; i++)
	{	// a cog waits and turns, flies to the lamp when touched, and turns there
		AActor* C = Part[i ? "m_cog1" : "m_cog0"]; const FVector Home = CogHome[i], Slot = LampAt + FVector(0, i ? 30 : -30, i ? 262 : 226);
		if (Cog[i] <= 0) for (TActorIterator<AHero> H(GetWorld()); H; ++H) if (FVector::Dist(H->GetActorLocation(), Home) < (H->Bear ? 85 : 62)) { Cog[i] = .001f; Sound(TEXT("metal_click"), Home, .7f, 1.3f); Sound(TEXT("card_fan_02"), Home, .4f, 1.3f); UE_LOG(LogTemp, Display, TEXT("MISSION cog %d taken at %.1f"), i, Clock); break; }
		if (Cog[i] > 0 && Cog[i] < 1) { Cog[i] = FMath::Min(1.f, Cog[i] + Dt / 1.6f); if (Cog[i] == 1) Sound(TEXT("metal_latch"), Slot, .7f); }
		const float K = FMath::SmoothStep(0.f, 1.f, Cog[i]);
		C->SetActorLocation(FMath::Lerp(Home + FVector(0, 0, 5 * FMath::Sin(Clock * 2.2f + i)), Slot, K) + FVector(0, 0, 220 * FMath::Sin(K * PI)));
		if (K < 1) C->SetActorRotation(FRotator(0, Clock * 90 * (1 + 5 * K), 0)); else C->SetActorRotation(FRotator((i ? -1 : 1) * Clock * (20 + 160 * Power), 90, 0));
	}

	if (!Done() && Count() == 2 && Now[Lever] && Now[Lamp] && Amount[Lever] > .95f)
	{
		Power = FMath::Min(1.f, Power + Dt / 1.4f);
		if (Power == 1) { DoneTime = 0; Sound(TEXT("metal_latch"), LampAt + FVector(0, 0, 200), .8f, .8f); Sound(TEXT("card_shuffle"), LampAt + FVector(0, 0, 300), .5f); UE_LOG(LogTemp, Display, TEXT("MISSION done at %.1f"), Clock); }
	}
	else if (Done())
	{	// both screens look at what they did, then go back
		const float Old = DoneTime; DoneTime += Dt;
		if (Old < .5f && DoneTime >= .5f) Turn(true, FVector(-300, 170, 390), LampAt + FVector(10, 60, 235));
		if (Old < 5.5f && DoneTime >= 5.5f) Turn(false);
		if (Show && DoneTime < 5.5f) Show->AddActorWorldOffset(FVector(9, -3, 3) * Dt);
	}
	else if (!Painting) Power = FMath::Max(0.f, Power - Dt * 2);
	Part["m_on"]->SetActorHiddenInGame(Power < .5f); Part["m_off"]->SetActorHiddenInGame(Power >= .5f);
	Part["m_light"]->FindComponentByClass<UPointLightComponent>()->SetIntensity(LightFull * Power * (Done() ? 1 + FMath::Max(0.f, 1 - DoneTime) : 1));
}

void ALampMission::Drive(AHero* H, bool& Up, bool& Act)
{
	enum { Reach, Up_, Out, High, Second, Lit };
	struct FStep { FVector2D To; bool Hop; bool Hold; int Until; };
	static const FStep Fox[] = { {{60, 240}, 0, 0, Up_}, {{60, 425}, 0, 0, Reach}, {{60, 230}, 0, 0, Reach}, {{-10, 0}, 0, 0, Reach}, {{-15, -300}, 0, 0, Reach}, {{-15, -400}, 0, 0, High}, {{-335, -400}, 0, 0, Reach}, {{-515, -400}, 1, 0, Second}, {{-300, -120}, 0, 0, Reach}, {{-28, -300}, 0, 0, Reach}, {{125, -330}, 1, 0, Reach}, {{262, -335}, 1, 0, Reach}, {{262, -335}, 0, 1, Lit} };
	static const FStep Big[] = { {{192, 264}, 0, 1, Out}, {{-60, 60}, 0, 0, Reach}, {{-300, -150}, 0, 0, Reach}, {{-362, -256}, 0, 1, Second}, {{-250, -100}, 0, 0, Reach}, {{250, 20}, 0, 0, Reach}, {{400, -90}, 0, 1, Lit} };
	const int B = H->Bear, Count = B ? UE_ARRAY_COUNT(Big) : UE_ARRAY_COUNT(Fox); const float Dt = GetWorld()->GetDeltaSeconds();
	if (!B) Pictures(45);
	if (Clock < 1.5f || Step[B] >= Count) return;
	if (Slow && !B && Clock < 34)
	{	// she falls twice, then stands far away while he holds
		const float Before = Clock - Dt; if ((Before < 4 && Clock >= 4) || (Before < 30 && Clock >= 30)) H->SetActorLocation(FVector(0, 0, -400));
		const FVector W = FVector(-280, -120, 0) - H->GetActorLocation() * FVector(1, 1, 0); if (Clock > 5 && W.Size() > 20) H->AddMovementInput(W.GetSafeNormal()); return;
	}
	const FStep& S = (B ? Big : Fox)[Step[B]]; const FVector P = H->GetActorLocation(), D = FVector(S.To, 0) - P * FVector(1, 1, 0); StepTime[B] += Dt;
	const bool There = D.Size() < 22; if (!There && H->Held < 0) { H->AddMovementInput(D.GetSafeNormal()); Up = S.Hop && FMath::Fmod(StepTime[B], 1.4f) < .25f; }
	Act = S.Hold && (There || H->Held >= 0 || (StepTime[B] > 1 && Near(H) >= 0));      // like a player: press when the words appear
	float FoxY = 0; for (TActorIterator<AHero> F(GetWorld()); F; ++F) if (!F->Bear) FoxY = F->GetActorLocation().Y;
	const bool Ok = S.Until == Reach ? There : S.Until == Up_ ? There && Amount[Gate] == 1 : S.Until == Out ? Cog[0] > 0 && FoxY < 300 : S.Until == High ? There && Amount[Ramp] == 1 : S.Until == Second ? Cog[1] > 0 : Done();
	if (Ok || StepTime[B] > (Slow ? 60 : 15)) { UE_LOG(LogTemp, Display, TEXT("MISSION %s step %d %s at %.1f, %s"), B ? TEXT("bear") : TEXT("fox"), Step[B], Ok ? TEXT("ok") : TEXT("STUCK"), Clock, *P.ToCompactString()); Step[B]++; StepTime[B] = 0; }
}

// ---- the second mission: the wind

static const float RailY = 170, RailFrom = -380, RailTo = 300, WindTop = 500, WindWide = 78;

void ABirdMission::BeginPlay()
{
	Super::BeginPlay(); if (!Ready) return;
	Part["m_fan"]->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); FanAt = Part["m_fan"]->GetActorLocation(); BirdAt = Perch = Part["m_little"]->GetActorLocation();
	for (int i = 0; i < 3; i++) BowHome[i] = Part[*FString::Printf(TEXT("m_bow%d"), i)]->GetActorLocation();
	for (int i = 0; i < 12; i++) if (AActor* A = Part.FindRef(*FString::Printf(TEXT("m_scrap%d"), i))) { A->SetActorHiddenInGame(true); Scraps.Add(A); }
	if (USoundBase* S = LoadObject<USoundBase>(nullptr, TEXT("/Game/Sounds/wind_whistle_loop.wind_whistle_loop"))) { Hum = UGameplayStatics::SpawnSoundAtLocation(this, S, FanAt, FRotator::ZeroRotator, .001f, 1, 0, nullptr, nullptr, false); }
}

FVector ABirdMission::Stand(int Hold, const AHero* H) const { return FVector(FanAt.X - 132, RailY, H->GetActorLocation().Z); }

int ABirdMission::Near(const AHero* H, float More) const { return Open && !Done() && H->Bear && FVector::Dist2D(H->GetActorLocation(), Stand(0, H)) < 105 + More ? 0 : -1; }

bool ABirdMission::InWind(const AHero* H) const { const FVector P = H->GetActorLocation(); return !H->Bear && Power > .3f && P.Z < WindTop + 60 && FVector::Dist2D(P, FanAt) < WindWide; }

FString ABirdMission::Goal() const
{
	if (Done()) return TEXT("طار الصغير إلى القرية. أحسنتما!");
	const int N = Count();
	return N == 0 ? TEXT("طائر صغير مربوط بثلاثة خيوط. الهواء يحمل الثعلبة إليها") : N == 1 ? TEXT("بقي خيطان. الدب يدفع المروحة، والثعلبة فوق الهواء") : TEXT("بقي خيط واحد، أبعد من السكة. اقفزي إليه من الهواء!");
}

FString ABirdMission::Word(const AHero* H) const { return H->Held >= 0 ? TEXT("لا تتركها! ادفع للأمام والخلف") : Near(H) >= 0 ? TEXT("أمسك المروحة") : TEXT(""); }

bool ABirdMission::Next(const AHero* H, FVector& At) const
{
	if (H->Bear) { At = FVector(FanAt.X - 80, RailY, 225); return true; }
	int i = 0; while (i < 2 && Bow[i] > 0) i++;
	At = InWind(H) || Glide > 0 ? BowHome[i] + FVector(0, 0, 70) : FanAt + FVector(0, 0, 165); return true;
}

void ABirdMission::Tick(float Dt)
{
	Super::Tick(Dt); if (!Ready) return;
	bool Now = false; AHero* Fox = nullptr; for (TActorIterator<AHero> H(GetWorld()); H; ++H) { if (Open && H->Held == 0) Now = true; if (!H->Bear) Fox = *H; }
	if (!Now) Shove = 0;

	// the fan turns while the bear holds it, and rolls the way he pushes
	Power = FMath::FInterpConstantTo(Power, Now ? 1.f : 0.f, Dt, Now ? 1.6f : .7f);
	if (Now && !Blew) Sound(TEXT("metal_latch"), FanAt, .5f, .9f); Blew = Now;
	Speed = FMath::FInterpConstantTo(Speed, FMath::Clamp(Shove, -1.f, 1.f) * 125, Dt, 420);
	const float Old = FanAt.X; float To = FMath::Clamp(Old + Speed * Dt, RailFrom, RailTo);
	if (Fox) { const FVector P = Fox->GetActorLocation(); if (P.Z < 90 && FMath::Abs(P.Y - RailY) < 66 && FMath::Abs(P.X - To) < 72 && FMath::Abs(P.X - To) < FMath::Abs(P.X - Old)) To = Old; }      // never over a friend
	if (To == Old) Speed = 0; FanAt.X = To; const FVector Moved(To - Old, 0, 0);
	Part["m_fan"]->SetActorLocation(FanAt); Turned += Dt * 1400 * Power * Power; Part["m_blade"]->SetActorLocationAndRotation(FanAt + FVector(0, 0, 37), FRotator(0, Turned, 0));
	if (Hum) { Hum->SetWorldLocation(FanAt); Hum->SetVolumeMultiplier(FMath::Max(.001f, .30f * Power)); Hum->SetPitchMultiplier(.8f + .3f * Power); }
	for (int i = 0; i < Scraps.Num(); i++)
	{	// paper scraps show where the wind is
		const float K = FMath::Frac(Clock * .42f + i * .618f), B = Clock * 3.1f + i * 2.4f, R = 26 + 34 * K; AActor* A = Scraps[i]; const bool On = Open && Power > .05f; A->SetActorHiddenInGame(!On); if (!On) continue;
		A->SetActorLocationAndRotation(FanAt + FVector(R * FMath::Cos(B), R * FMath::Sin(B), 60 + (WindTop - 60) * K), FRotator(Clock * 200 + i * 50, Clock * 260 + i * 90, 0)); A->SetActorScale3D(FVector(FMath::Max(.01f, Power * FMath::Min(1.f, FMath::Min(K, 1 - K) * 6))));
	}

	if (Fox)
	{	// paper in the wind: she floats up, goes along with the fan, and glides when she leaves it
		UCharacterMovementComponent* M = Fox->GetCharacterMovement(); const FVector P = Fox->GetActorLocation();
		const bool Lifted = InWind(Fox) && Open && !Done(); M->GravityScale = Lifted ? 0.f : 1.35f;      // the wind carries all of her weight
		if (Lifted)
		{
			if (Glide <= 0 && M->IsMovingOnGround()) Sound(TEXT("card_fan_01"), P, .4f);
			if (M->IsMovingOnGround()) M->SetMovementMode(MOVE_Falling);
			const float Rise = FMath::Clamp((WindTop * Power - P.Z) * 2.f, -160.f, 240.f); M->Velocity.Z = FMath::FInterpTo(M->Velocity.Z, Rise, Dt, 4.5f);
			if (Fox->GetPendingMovementInputVector().IsNearlyZero() && M->GetCurrentAcceleration().IsNearlyZero()) { const FVector C = (FanAt - P) * 1.8f; M->Velocity.X = FMath::FInterpTo(M->Velocity.X, C.X, Dt, 4); M->Velocity.Y = FMath::FInterpTo(M->Velocity.Y, C.Y, Dt, 4); }
			Fox->AddActorWorldOffset(Moved, true); Glide = 2.6f;
		}
		else if (Glide > 0) { Glide -= Dt; if (M->IsFalling()) M->Velocity.Z = FMath::Max(M->Velocity.Z, -125.f); else Glide = 0; }
		for (int i = 0; i < 3; i++) if (Open && Bow[i] <= 0 && FVector::Dist2D(P, BowHome[i]) < 64 && FMath::Abs(P.Z - BowHome[i].Z) < 80)
		{
			Bow[i] = .001f; Sound(TEXT("card_fan_02"), BowHome[i], .6f, 1.2f); Sound(TEXT("page_flip_01"), BowHome[i], .6f, 1.2f); UE_LOG(LogTemp, Display, TEXT("MISSION bow %d open at %.1f"), i, Clock);
			if (Count() == 3) { DoneTime = 0; UE_LOG(LogTemp, Display, TEXT("MISSION done at %.1f"), Clock); }
		}
	}

	// the small bird pulls at its strings, a little harder with each one that is gone; free, it goes out of the window and round the first roofs
	const float T = GetWorld()->GetTimeSeconds(); const int N = Count(); FRotator Lean(8 * FMath::Sin(T * 2.3f), 200 + 14 * FMath::Sin(T * 1.1f), (9 + 5 * N) * FMath::Sin(T * (6 + 2 * N)));
	if (!Done()) BirdAt = Perch + FVector(0, 0, (5 + 7 * N) * FMath::Sin(T * (2.5f + N)));
	else
	{
		const float Was = DoneTime; DoneTime += Dt;
		auto Way = [&](float S)
		{
			const FVector Out(1000, 540, 560), Round(3300, 1500, 750); if (S < 2.2f) { const float B = S / 2.2f * 2 * PI; return Perch + FVector(130 * (FMath::Cos(B) - 1), 130 * FMath::Sin(B), 25 * S); }
			if (S < 6) { const float K = FMath::SmoothStep(0.f, 1.f, (S - 2.2f) / 3.8f); const FVector A = Perch + FVector(0, 0, 55), E = Round + FVector(500, 0, 0); return FMath::Lerp(FMath::Lerp(A, Out, K), FMath::Lerp(Out, E, K), K); }
			const float B = (S - 6) * .55f; return Round + FVector(500 * FMath::Cos(B), 500 * FMath::Sin(B), 60 * FMath::Sin(B * 2));
		};
		const FVector Before = BirdAt; BirdAt = Way(DoneTime); const FVector D = BirdAt - Before; Lean = FRotator(0, D.IsNearlyZero() ? 200 : D.Rotation().Yaw, 24 * FMath::Sin(T * 13));
		if (Was < .4f && DoneTime >= .4f) { Turn(true, FVector(-120, -40, 470), Perch, 62); Sound(TEXT("card_shuffle"), Perch, .6f); }
		if (Show && DoneTime > .4f && DoneTime < 6.5f) Show->SetActorRotation(FMath::RInterpTo(Show->GetActorRotation(), (BirdAt - Show->GetActorLocation()).Rotation(), Dt, 3));
		if (Was < 6.5f && DoneTime >= 6.5f) Turn(false);
	}
	Part["m_little"]->SetActorLocationAndRotation(BirdAt, Lean);
	for (int i = 0; i < 3; i++)
	{	// a bow opens, runs up its string to the bird and is gone
		AActor *B = Part[*FString::Printf(TEXT("m_bow%d"), i)], *S = Part[*FString::Printf(TEXT("m_string%d"), i)]; if (Bow[i] > 0) Bow[i] = FMath::Min(1.f, Bow[i] + Dt / .9f);
		const float K = FMath::SmoothStep(0.f, 1.f, Bow[i]); const FVector At = FMath::Lerp(BowHome[i] + FVector(0, 0, 4 * FMath::Sin(T * 2 + i)), BirdAt, K), D = BirdAt - At; const bool Gone = Bow[i] >= 1; B->SetActorHiddenInGame(Gone); S->SetActorHiddenInGame(Gone); if (Gone) continue;
		B->SetActorLocationAndRotation(At, FRotator(0, T * 30 + 500 * K, 0)); B->SetActorScale3D(FVector(1 + .7f * FMath::Sin(K * PI) - .8f * K)); S->SetActorLocationAndRotation(At, D.Rotation()); S->SetActorScale3D(FVector(FMath::Max(.01f, D.Size() / 100), 1, 1));
	}
}

void ABirdMission::Drive(AHero* H, bool& Up, bool& Act)
{
	if (!H->Bear) { Pictures(45); if (FMath::Fmod(Clock, 1.f) < GetWorld()->GetDeltaSeconds()) UE_LOG(LogTemp, Display, TEXT("WIND %.0f fan %.0f power %.1f fox %s in %d glide %.1f"), Clock, FanAt.X, Power, *H->GetActorLocation().ToCompactString(), InWind(H), Glide); }
	if (Clock < 1.5f || Done()) return;
	const FVector P = H->GetActorLocation(); AHero* Fox = H->Bear ? H->Friend.Get() : H; int i = 0; while (i < 2 && Bow[i] > 0) i++;
	auto Walk = [&](FVector W) { const FVector D = (W - P) * FVector(1, 1, 0); if (D.Size() > 14) H->AddMovementInput(D.GetSafeNormal(), FMath::Min(1.f, D.Size() / 60)); return D.Size(); };
	if (H->Bear)
	{	// behind the fan, then along with it under the next bow, but only when she is up
		if (H->Held < 0) { if (Near(H) < 0) Walk(FVector(P.X > FanAt.X - 90 && P.Y > 90 ? P.X : FanAt.X - 132, P.X > FanAt.X - 60 ? 40 : RailY, 0)); else Act = true; return; }
		Act = true; if (Slow && Clock < 32) return; const float Want = i == 0 ? RailFrom : i == 1 ? BowHome[1].X : RailTo, D = Want - FanAt.X; Push(0, FVector(Fox && Fox->GetActorLocation().Z > 250 && FMath::Abs(D) > 5 ? FMath::Sign(D) : 0, 0, 0)); return;
	}
	if (InWind(H)) { if (P.Z > BowHome[i].Z - 40 && FMath::Abs(FanAt.X - (i == 2 ? RailTo : BowHome[i].X)) < 25) Walk(BowHome[i]); }
	else if (Glide > 0) Walk(i == 2 || FVector::Dist2D(P, FanAt) < 150 ? BowHome[i] : FanAt);
	else if (P.Z > 100 || Power > .8f) { if (Walk(FanAt) < 130) Up = FMath::Fmod(Clock, 1.f) < .25f; }
	else Walk(FanAt + FVector(20, -120, 0));
}

// ---- the third mission: the seesaw

static const FVector Mid(0, -62, 43.2f), LanternAt[] = { FVector(215, -140, 325), FVector(225, -5, 505), FVector(-20, 100, 470) }, StageAt(-230, -620, 330), StageTo(50, -40, 262);
static const float HalfLong = 175, HalfWide = 45, Thick = 6, MaxTilt = 14, IronHome = -305, Edge = -183, TopZ = 150, PullZ = 372;

void ALanternMission::BeginPlay()
{
	Super::BeginPlay(); if (!Ready) return;
	for (const TPair<FName, TObjectPtr<AActor>>& P : Part) for (const TCHAR* N : { TEXT("m_ruler"), TEXT("m_eraser"), TEXT("m_low"), TEXT("m_mid"), TEXT("m_high"), TEXT("m_weight"), TEXT("m_pull"), TEXT("m_lit"), TEXT("m_unlit"), TEXT("m_guest"), TEXT("m_glow") })
		if (P.Key.ToString().StartsWith(N)) { P.Value->SetActorHiddenInGame(true); P.Value->SetActorEnableCollision(false); }      // nobody sees them before their time
	for (const TCHAR* N : { TEXT("m_ruler"), TEXT("m_eraser"), TEXT("m_weight") }) Part[N]->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	for (const TCHAR* N : { TEXT("m_ruler"), TEXT("m_eraser"), TEXT("m_weight"), TEXT("m_low"), TEXT("m_mid"), TEXT("m_high"), TEXT("m_fan") }) if (AActor* A = Part.FindRef(N)) A->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	for (TObjectPtr<ACameraActor>& A : Stage) { A = GetWorld()->SpawnActor<ACameraActor>(StageAt, (StageTo - StageAt).Rotation()); UCameraComponent* E = A->GetCameraComponent(); E->SetConstraintAspectRatio(false); E->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true; E->PostProcessSettings.DepthOfFieldFocalDistance = 740; }
	Glow = Part["m_glow0"]->FindComponentByClass<UPointLightComponent>()->Intensity; Sun = Part["m_sun"]->FindComponentByClass<UDirectionalLightComponent>()->Intensity; Sky = Part["m_sky"]->FindComponentByClass<USkyLightComponent>()->Intensity;
	Dome = Part["m_dome"]->FindComponentByClass<UStaticMeshComponent>()->CreateDynamicMaterialInstance(0); Tilt = TiltTo = MaxTilt; IronX = IronHome; IronAt = FVector(IronHome, Mid.Y, TopZ);
	if (FParse::Param(FCommandLine::Get(), TEXT("three"))) Eve = .999f;
}

void ALanternMission::Lay()
{
	if (Out || !Ready) return; Out = true;
	for (const TCHAR* N : { TEXT("m_ruler"), TEXT("m_eraser"), TEXT("m_low"), TEXT("m_mid"), TEXT("m_high"), TEXT("m_weight") }) { Part[N]->SetActorHiddenInGame(false); Part[N]->SetActorEnableCollision(true); }
	Part["m_pull"]->SetActorHiddenInGame(false); for (int i = 0; i < 3; i++) for (const TCHAR* N : { TEXT("m_unlit%d"), TEXT("m_lit%d") }) Part[FName(*FString(N).Replace(TEXT("%d"), *FString::FromInt(i)))]->SetActorHiddenInGame(false);      // the lit one waits tiny inside the other, so its colours are ready
	Part["m_ruler"]->SetActorRotation(FRotator(-Tilt, 0, 0));
	for (TActorIterator<AHero> H(GetWorld()); H; ++H)
	{
		if (H->Bear) H->FindComponentByClass<USpringArmComponent>()->ProbeChannel = ECC_Visibility;      // his camera is far away, behind the books; it does not stop at them
		H->GetCharacterMovement()->PerchRadiusThreshold = H->GetSimpleCollisionRadius() * .6f;      // nobody stands on the edge of a book with his feet in the air
		const FVector P = H->GetActorLocation();
		if (P.X > -490 && P.X < 235 && P.Y > -220 && P.Y < 143 && P.Z < 260) H->TeleportTo(FVector(H->Bear ? 300 : 235, H->Bear ? 100 : 0, H->GetSimpleCollisionHalfHeight() + 3), H->GetActorRotation());
	}
}

void ALanternMission::Away()
{
	if (Gone || !Ready) return; Lay(); Gone = true;
	for (const TCHAR* N : { TEXT("m_ruler"), TEXT("m_eraser"), TEXT("m_low"), TEXT("m_mid"), TEXT("m_high"), TEXT("m_weight"), TEXT("m_pull") }) { Part[N]->SetActorHiddenInGame(true); Part[N]->SetActorEnableCollision(false); }
	for (int i = 0; i < 2; i++) if (AHero* H = Who[i]) { H->Hang = false; if (!R[i].Turn.IsIdentity()) H->GetMesh()->SetRelativeLocationAndRotation(R[i].Body, R[i].Turn); }
}

bool ALanternMission::Solo() const { return !AHeroGame::Together; }

float ALanternMission::Surface(float X) const { return Mid.Z + Thick / FMath::Cos(FMath::DegreesToRadians(Tilt)) - X * FMath::Tan(FMath::DegreesToRadians(Tilt)); }

bool ALanternMission::Seated(int i) const { return Who[i] && R[i].On && R[i].Still > .3f && Who[i]->GetActorLocation().X > 60 && Tilt > MaxTilt * .8f; }

int ALanternMission::Floor(const AHero* H) const
{
	const FVector P = H->GetActorLocation(); const float F = P.Z - H->GetSimpleCollisionHalfHeight(); if (P.X > -80 || R[H->Bear].On) return 0;
	return F > 140 ? 3 : F > 92 && P.Y > -22 ? 2 : F > 42 && P.Y > -22 ? 1 : 0;
}

int ALanternMission::Near(const AHero* H, float More) const
{	// only the light one pushes; the heavy one is needed on the other end
	if (H->Bear || !Open || Done() || Count() < 2 || Lit[2] > 0 || Iron != 0) return -1;
	const FVector P = H->GetActorLocation(); return P.Z > TopZ + 20 && P.X < IronX && FVector::Dist2D(P, Stand(0, H)) < 90 + More ? 0 : -1;
}

FVector ALanternMission::Stand(int Hold, const AHero* H) const { return FVector(IronX - 56, Mid.Y, H->GetActorLocation().Z); }

FString ALanternMission::Goal() const
{
	if (Done()) return TEXT("عاد الصغير ومعه أصدقاؤه. أحسنتما!");
	return Lit[0] <= 0 ? TEXT("أشعلا ثلاثة فوانيس. الدب يقفز، والثعلبة تطير!") : Lit[1] <= 0 ? TEXT("الفانوس الثاني أعلى. ليقفز الدب من مكان أعلى") : Lit[2] <= 0 ? TEXT("الفانوس الأخير يحتاج إلى وزن الدب. كيف يطير؟") : TEXT("أضاءت الفوانيس كلها!");
}

FString ALanternMission::Word(const AHero* H) const { return H->Held >= 0 ? TEXT("لا تتركيه!") : Near(H) >= 0 ? TEXT("ادفعي الثقل") : TEXT(""); }

bool ALanternMission::Next(const AHero* H, FVector& At) const
{
	const int i = H->Bear, F = Floor(H); const bool Last = Lit[0] > 0 && Lit[1] > 0;
	if (Done()) { At = LanternAt[i ? 2 : 1]; return false; }      // no arrow, but the eyes go up there
	if (Lit[2] > 0 || R[i].Fly >= 0 || R[i].Hang >= 0) return false;
	const float Up = H->Bear ? 215 : 150; const FVector Seat(140, Mid.Y, 10 + Up), First(-135, 36, 50 + Up), Second(-240, 36, 100 + Up), High(-228, Mid.Y, TopZ + Up), Tip(-145, Mid.Y, 90 + Up);
	if (!H->Bear && Last && (Iron != 0 || H->Held >= 0)) return false;
	if (H->Bear == Last) { At = Seat; return !Seated(i); }
	if (H->Bear) At = F == 0 ? First : Lit[0] <= 0 || F == 3 ? Tip : F == 1 ? Second : High;      // the first jump from the first book, the second from the top
	else At = F == 0 ? First : F == 1 ? FVector(-365, 36, 100 + Up) : FVector(IronX - 56, Mid.Y, TopZ + Up);
	return true;
}

void ALanternMission::Light(int i)
{
	if (Lit[i] > 0) return; Lit[i] = .001f; UE_LOG(LogTemp, Display, TEXT("MISSION lantern %d lit at %.1f"), i, Clock);
	Sound(TEXT("card_fan_02"), LanternAt[i], .7f, .9f); Sound(TEXT("paper_wrap_03"), LanternAt[i], .5f, 1.1f); Sound(TEXT("metal_click"), LanternAt[i], .4f, 1.2f);
}

static void Face(AHero* H, EFace F, float Long) { if (UHeroAnim* A = Cast<UHeroAnim>(H->GetMesh()->GetAnimInstance())) A->Feel(F, Long); }

void ALanternMission::Slam(int i, float Drop)
{	// somebody came down on the high end. Drop: how far he fell
	const float X = Who[i]->GetActorLocation().X, S = FMath::Sign(X); const FVector At = Who[i]->GetActorLocation();
	if (FMath::Abs(X) < HalfLong * .3f || S * Tilt > 0 || Drop < 18) return;
	if (i == 0) { Sound(TEXT("wood_light"), At, .4f, 1.2f); return; }      // paper: the ruler does not even feel her
	const bool Big = R[i].From > 130 || Drop > 150; Quick = .4f; Sound(TEXT("plank"), At, .8f, Big ? .8f : 1); Sound(TEXT("creak_02"), At, .4f, 1.2f);
	UE_LOG(LogTemp, Display, TEXT("MISSION bear lands on the ruler at %.1f, from %.0f, drop %.0f"), Clock, R[i].From, Drop); Fling(0, Big ? 2 : 1);
}

void ALanternMission::Fling(int i, int Power)
{	// who stands on the other end flies; the flight leans a little towards the lantern
	AHero* H = Who[i]; FRider& Q = R[i]; if (!H || !Q.On || FMath::Abs(H->GetActorLocation().X) < HalfLong * .3f) { if (Power == 3) { Tried[3] = true; UE_LOG(LogTemp, Display, TEXT("MISSION the weight fell and nobody flew at %.1f"), Clock); } return; }
	const FVector P = H->GetActorLocation(); Q.Start = P; Q.Fly = 0; Q.Glide = false; Q.Aim = -1;
	if (Power == 3) { Q.Aim = 2; Q.Long = 1.0f; }
	else if (Power == 2) { Q.Aim = Lit[1] <= 0 ? 1 : Lit[2] <= 0 ? 2 : Lit[0] <= 0 ? 0 : 1; Q.Long = 1.05f; }
	else { Q.Aim = Lit[0] <= 0 ? 0 : -1; Q.Long = .8f; }
	if (Q.Aim == 2) Q.To = FVector(LanternAt[2].X, LanternAt[2].Y, PullZ - (H->Bear ? 92 : 58));
	else Q.To = Q.Aim >= 0 ? LanternAt[Q.Aim] - FVector(0, 0, 78) : FVector(LanternAt[1].X, LanternAt[1].Y - 30, 345);      // too weak: she sees the lantern above her and comes down
	H->LaunchCharacter(FVector(0, 0, 2 * (Q.To.Z - P.Z) / Q.Long), true, true); Face(H, EFace::Wide, Q.Long + .3f);
	Sound(H->Bear ? TEXT("metal_pot_01") : TEXT("card_fan_01"), P, .6f, H->Bear ? 1.2f : 1); if (!H->Bear && Q.Aim >= 0) H->Speak(TEXT("flying"));
	UE_LOG(LogTemp, Display, TEXT("MISSION %s flies with power %d to %d at %.1f"), H->Bear ? TEXT("bear") : TEXT("fox"), Power, Q.Aim, Clock);
}

void ALanternMission::Flight(int i, float Dt)
{
	AHero* H = Who[i]; FRider& Q = R[i]; UCharacterMovementComponent* M = H->GetCharacterMovement(); const FVector P = H->GetActorLocation();
	if (Q.Fly >= 0)
	{	// up along a soft bow, so a child can see it
		Q.Fly += Dt; const float K = FMath::Min(1.f, (Q.Fly + Dt) / Q.Long), Left = FMath::Max(.06f, Q.Long - Q.Fly);
		if (Q.Fly < Q.Long)
		{
			if (M->IsMovingOnGround()) M->SetMovementMode(MOVE_Falling);
			FVector V = (Q.To - P) / Left; V.Z = (FMath::Lerp(Q.Start.Z, Q.To.Z, 2 * K - K * K) - P.Z) / FMath::Max(Dt, .005f); M->Velocity = V.GetClampedToSize(0, 1100); return;
		}
		Q.Fly = -1;
		if (Q.Aim == 2 && Lit[2] <= 0) { Q.Hang = 0; H->Hang = true; M->SetMovementMode(MOVE_Flying); Sound(TEXT("metal_latch"), P, .7f, H->Bear ? .8f : 1.2f); }
		else { if (Q.Aim >= 0) Light(Q.Aim); else { UE_LOG(LogTemp, Display, TEXT("MISSION too low for the lantern at %.1f"), Clock); Tried[1] = true; if (Who[1] && !H->Bear) { Who[1]->Wish(TEXT("sorry")); Face(Who[1], EFace::Worry, 2.5f); } } Q.Glide = true; }
	}
	if (Q.Hang >= 0)
	{	// holds the golden pull and swings; only his weight brings it down
		const float Old = Q.Hang; Q.Hang += Dt; const float T = Q.Hang, Swing = 13 * FMath::Sin(T * 5) * FMath::Exp(-T * .9f); M->Velocity = FVector::ZeroVector;
		Pulled = H->Bear ? 46 * FMath::SmoothStep(.35f, .75f, T) : 2.5f * FMath::Abs(FMath::Sin(T * 9)); Sway = Swing;
		H->SetActorLocation(FMath::VInterpTo(P, Q.To + FVector(Swing, 0, -Pulled), Dt, 18)); H->SetActorRotation(FRotator(0, FMath::FixedTurn(H->GetActorRotation().Yaw, -90, 300 * Dt), 0));
		if (Old < .35f && T >= .35f) Sound(TEXT("wood_creak_03"), P, .6f, H->Bear ? .9f : 1.5f);
		if (H->Bear && T > .75f) Light(2);
		if (T > (H->Bear ? 1.7f : 1.3f)) { Q.Hang = -1; H->Hang = false; Q.Glide = !H->Bear; M->SetMovementMode(MOVE_Falling); if (!H->Bear) { Tried[2] = true; UE_LOG(LogTemp, Display, TEXT("MISSION the fox is too light for the pull at %.1f"), Clock); H->Wish(TEXT("fine")); } }
	}
	if (Q.Glide) { if (M->IsFalling()) { if (!H->Bear) M->Velocity.Z = FMath::Max(M->Velocity.Z, -190.f); M->Velocity.X *= FMath::Exp(-Dt * 2); M->Velocity.Y *= FMath::Exp(-Dt * 2); } else if (M->IsMovingOnGround()) Q.Glide = false; }
}

void ALanternMission::Guide(int i, float Dt)
{	// the seesaw has its own camera: both ends, both heroes, the lanterns and the evening sky, and nothing stands in between. A player who moves the mouse gets the own camera back
	AHero* H = Who[i]; FRider& Q = R[i]; const FRider& O = R[1 - i]; Q.Mouse -= Dt; APlayerController* C = Cast<APlayerController>(H->Controller); if (Done() || !C) return;
	auto Flies = [&](int k) { return R[k].Fly >= 0 || R[k].Hang >= 0 || (R[k].Glide && R[k].Air); }; const bool Sits = Seated(i) || (Q.Staged && Q.On && H->GetActorLocation().X > 60 && H->GetVelocity().Size2D() < 60);
	const bool Falls = R[1].Air && Seated(0) && Who[1]->GetActorLocation().X < -60 && Who[1]->GetActorLocation().Z > TopZ, Now = Flies(0) || Flies(1) || Falls || (Iron == 1 && Seated(1)); if (Now) Q.Stay = .45f; else Q.Stay -= Dt;      // the picture is there before the flight begins
	float X = 0, Y = 0; C->GetInputMouseDelta(X, Y); if (FMath::Abs(X) + FMath::Abs(Y) > .05f) Q.Mouse = 2.5f;
	const bool Want = Q.Stay > 0 || ((Sits || Clock < 2.5f) && Q.Mouse <= 0); AActor* To = Want ? (AActor*)Stage[i] : H; APlayerCameraManager* M = C->PlayerCameraManager; AActor* Is = M->PendingViewTarget.Target ? M->PendingViewTarget.Target.Get() : M->GetViewTarget();
	if (Is != To) C->SetViewTargetWithBlend(To, Is != Stage[0] && Is != Stage[1] && Clock - StageTime < .2f && Want ? 0 : Want ? .35f : .7f, VTBlend_Cubic);      // one player who changes the hero stays in the picture
	Q.Staged = Want; if (Want) StageTime = Clock;
	if (Want)
	{	// it leans a little towards the one who flies
		const FVector P = Flies(1) ? Who[1]->GetActorLocation() : Flies(0) ? Who[0]->GetActorLocation() : StageTo; Q.Eye = Q.Eye.IsZero() ? StageTo : FMath::VInterpTo(Q.Eye, FMath::Lerp(StageTo, P, Flies(0) || Flies(1) ? .3f : 0), Dt, 3);
		Stage[i]->SetActorRotation((Q.Eye - StageAt).Rotation()); Stage[i]->GetCameraComponent()->SetFieldOfView(Q.Lens = FMath::FInterpTo(Q.Lens, !AHeroGame::Together ? 82.f : Flies(0) || Flies(1) ? 79.f : 92.f, Dt, 3));      // closer while somebody flies; half a screen keeps the height and loses the sides
		FRotator N = C->GetControlRotation(); N.Yaw = Stage[i]->GetActorRotation().Yaw; N.Pitch = -10; C->SetControlRotation(N); return;      // forward on the stick is forward in the picture
	}
	if (H->Held < 0 || Q.Mouse > 0) return;
	FRotator N = C->GetControlRotation(); N.Yaw += FMath::FindDeltaAngleDegrees(N.Yaw, 0) * FMath::Min(1.f, Dt * 2); N.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(N.Pitch), -8, Dt, 2.2f); C->SetControlRotation(N);
}

void ALanternMission::Evening()
{	// the sun is nearly gone; the windows of the village and the lanterns shine more
	const float K = FMath::SmoothStep(0.f, 1.f, Eve);
	UDirectionalLightComponent* S = Part["m_sun"]->FindComponentByClass<UDirectionalLightComponent>(); S->SetIntensity(Sun * FMath::Lerp(1.f, .34f, K)); S->SetLightColor(FMath::Lerp(FLinearColor(1, .67f, .36f), FLinearColor(1, .50f, .27f), K));
	USkyLightComponent* L = Part["m_sky"]->FindComponentByClass<USkyLightComponent>(); L->SetIntensity(Sky * FMath::Lerp(1.f, .72f, K)); L->SetLightColor(FMath::Lerp(FLinearColor(1, .84f, .72f), FLinearColor(.78f, .76f, 1), K));
	if (Dome) Dome->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(FLinearColor(1.12f, 1.2f, 1.5f), FLinearColor(.62f, .55f, .98f), K));
}

void ALanternMission::Guests(float Dt)
{	// the small one comes home with three friends, round and round the lanterns
	Part["m_little"]->SetActorHiddenInGame(true); const float T = GetWorld()->GetTimeSeconds();
	for (int i = 0; i < (Missing ? 3 : 4); i++)
	{
		AActor* A = Part[*FString::Printf(TEXT("m_guest%d"), i)]; A->SetActorHiddenInGame(false); const float S = DoneTime - .6f - .55f * i, K = FMath::Clamp(S / 3.4f, 0.f, 1.f);
		const float B = (S - 3.4f) * .8f + 1.1f - .9f * i, G = FMath::SmoothStep(0.f, 1.f, Gather), W = FMath::Lerp(215.f + 18 * i, 95.f + 12 * i, G); const FVector Ring(FMath::Lerp(215.f, 590.f, G) + W * FMath::Cos(B), 75 * G + W * FMath::Sin(B), 385 + 48 * i - G * (25 + 14 * i) + 24 * FMath::Sin(B * 2 + i));
		const FVector From(3000 + 200 * i, 1500 - 150 * i, 760), In(900, 545 + 25 * (i % 2), 560 + 40 * i); const float Q = 1 - FMath::Square(1 - K); const FVector P = FMath::Lerp(FMath::Lerp(From, In, Q), FMath::Lerp(In, Ring, Q), Q), D = P - A->GetActorLocation();
		if (S > 3 && S - Dt <= 3) Sound(TEXT("card_fan_01"), P, .35f, 1.2f + .06f * i);
		A->SetActorLocationAndRotation(P, FRotator(0, D.IsNearlyZero() ? 200 : D.Rotation().Yaw, -16 * K + 24 * FMath::Sin(T * 12 + i * 2)));
	}
}

void ALanternMission::Tick(float Dt)
{
	Super::Tick(Dt); if (!Ready || !Out) return;
	if (Gone) { Hung(Dt); End(Dt); return; }
	Who[0] = Who[1] = nullptr; for (TActorIterator<AHero> H(GetWorld()); H; ++H) { Who[H->Bear] = *H; FRider& Q = R[H->Bear]; if (Q.Turn.IsIdentity()) { Q.Body = H->GetMesh()->GetRelativeLocation(); Q.Turn = H->GetMesh()->GetRelativeRotation().Quaternion(); } }
	if (!Who[0] || !Who[1]) return;
	if (Open && Eve < 1) { Eve = FMath::Min(1.f, Eve + Dt / 8); Evening(); }
	if (Bot && Open) Pictures(Slow || Solo() ? 75 : 60);

	// who stands where, and who came down
	float Load = .6f; bool Under = false; const float Old = Tilt;
	for (int i = 0; i < 2; i++)
	{
		AHero* H = Who[i]; FRider& Q = R[i]; const FVector P = H->GetActorLocation(); const float HH = H->GetSimpleCollisionHalfHeight(), Feet = P.Z - HH; const bool Falling = !H->GetCharacterMovement()->IsMovingOnGround();
		Q.On = !Falling && H->GetMovementBaseObject() == Part["m_ruler"]->GetRootComponent() && FMath::Abs(P.Y - Mid.Y) < HalfWide + 2;
		if (Falling) { if (!Q.Air) { Q.Air = true; Q.From = Q.Top = Feet; } Q.Top = FMath::Max(Q.Top, Feet); }
		if (Falling && Q.Fly < 0 && Q.Hang < 0 && FVector::Dist(P, Q.Seen) < 40 * Dt) { if ((Q.Caught += Dt) > .2f) { Q.Caught = 0; H->LaunchCharacter((P - FVector(-250, -12, P.Z)).GetSafeNormal2D() * 160 + FVector(0, 0, 60), true, true); UE_LOG(LogTemp, Display, TEXT("MISSION %s was caught on an edge at %.1f"), i ? TEXT("bear") : TEXT("fox"), Clock); } } else Q.Caught = 0;      // a round body can rest on the edge of a book and hang there
		Q.Seen = P; if (!Falling && Q.Air) { Q.Air = false; if (Q.On && Open) Slam(i, Q.Top - Feet); }
		if (Q.On) Load += P.X / HalfLong * (i ? 5.f : .5f);
		Q.Still = Q.On && H->GetVelocity().Size2D() < 25 ? Q.Still + Dt : 0;
		const float Side = H->GetSimpleCollisionRadius();
		if (!Q.On && !Falling && Tilt != TiltTo && FMath::Abs(P.X) < HalfLong + Side * .7f && FMath::Abs(P.Y - Mid.Y) < HalfWide + Side + 1 && Feet < Surface(P.X) - 8)
		{	// the ruler moves and he stands half under it: it waits, and he steps aside
			if (P.X * (TiltTo - Tilt) > 0) Under = true; H->AddActorWorldOffset(FVector(0, FMath::Sign(P.Y - Mid.Y) * 130 * Dt, 0), true);
		}
	}
	if (Iron == 2) Load -= 9;

	// the ruler: slow under slow feet, fast when somebody falls on it, never down on a head
	Quick -= Dt; TiltTo = Load > .12f ? MaxTilt : Load < -.12f ? -MaxTilt : TiltTo; if (!Under) Tilt = FMath::FInterpConstantTo(Tilt, TiltTo, Dt, Quick > 0 ? 150 : 26);
	Part["m_ruler"]->SetActorRotation(FRotator(-Tilt, 0, 0)); if (FMath::Abs(Old) < MaxTilt && FMath::Abs(Tilt) == MaxTilt) { Sound(TEXT("wood_light"), Mid + FVector(Tilt > 0 ? 170 : -170, 0, -40), Quick > 0 ? .7f : .35f); Scrape = 0; } else if (FMath::Abs(Old) == MaxTilt && FMath::Abs(Tilt) < MaxTilt && Quick <= 0) Sound(TEXT("creak_01"), Mid, .3f, 1.1f);

	// the iron weight
	AHero *Fox = Who[0], *Bear = Who[1]; const bool Push = Open && Fox->Held == 0 && Iron == 0; Rolling = FMath::FInterpConstantTo(Rolling, Push ? 58.f : 0.f, Dt, 160);
	if (Iron == 0)
	{
		auto Stops = [&](const AHero* H) { const FVector P = H->GetActorLocation(); const float D = H->GetSimpleCollisionRadius() + 30; return FMath::Abs(P.Y - Mid.Y) < D && ((P.Z > TopZ && P.X > IronX && P.X < IronX + D) || (IronX > Edge - 14 && P.X > Edge && P.X < -60 && P.Z < TopZ + 90)); };      // never on a friend
		if (Push && !Stops(Bear) && FMath::Abs(Tilt - MaxTilt) < .1f) IronX += Rolling * Dt; else Rolling = 0;
		Scrape -= Dt; if (Rolling > 20 && Scrape < 0) { Scrape = .55f; Sound(TEXT("bear_metal"), IronAt, .22f, .8f); Sound(TEXT("wood_creak_03"), IronAt, .2f, .9f); if (!Scared && Seated(1)) { Scared = true; Bear->Wish(TEXT("scared")); Face(Bear, EFace::Worry, 4); } }
		if (IronX > Edge + 3) { Iron = 1; IronTime = 0; Rolling = 0; Sound(TEXT("creak_03"), IronAt, .5f, .8f); }
		IronAt = FVector(IronX, Mid.Y, TopZ); Part["m_weight"]->SetActorLocationAndRotation(IronAt, FRotator::ZeroRotator);
	}
	else if (Iron == 1)
	{	// it leans over the edge for a moment, then it falls
		IronTime += Dt; const float A = FMath::SmoothStep(0.f, .55f, IronTime), F = FMath::Clamp((IronTime - .55f) / .34f, 0.f, 1.f), Lean = -26 * A * (1 - F) + 3 * FMath::Sin(IronTime * 22) * A * (1 - F) - MaxTilt * F;
		Part["m_weight"]->SetActorLocationAndRotation(FMath::Lerp(FVector(IronX + 10 * A, Mid.Y, TopZ), FVector(-147, Mid.Y, Surface(-147)), F * F) + FVector(8 * FMath::Sin(F * PI), 0, 12 * A * (1 - F)), FRotator(Lean, 0, 0));
		if (F >= 1) { Iron = 2; IronTime = 0; Quick = .4f; Sound(TEXT("metal_pot_03"), Mid - FVector(147, 0, 0), .9f, .7f); Sound(TEXT("plank"), Mid, .9f, .75f); UE_LOG(LogTemp, Display, TEXT("MISSION the weight lands at %.1f"), Clock); Fling(1, 3); }
	}
	else if (Iron == 2)
	{
		IronTime += Dt; const FTransform T(FRotator(-Tilt, 0, 0), Mid); IronAt = T.TransformPosition(FVector(-150, 0, Thick)); Part["m_weight"]->SetActorLocationAndRotation(IronAt, FRotator(-Tilt, 0, 0)); bool Free = true;
		for (AHero* H : Who) if (H->GetActorLocation().Z > TopZ && FVector::Dist2D(H->GetActorLocation(), FVector(IronHome, Mid.Y, 0)) < H->GetSimpleCollisionRadius() + 32) Free = false;
		if (IronTime > 2.6f && Free && R[1].Fly < 0 && R[1].Hang < 0) { Iron = 3; IronTime = 0; Part["m_weight"]->SetActorEnableCollision(false); Sound(TEXT("card_slide_03"), IronAt, .4f, .8f); }
	}
	else
	{	// and it is back in its place for the next try
		IronTime += Dt; const float K = FMath::SmoothStep(0.f, 1.1f, IronTime); Part["m_weight"]->SetActorLocationAndRotation(FMath::Lerp(IronAt, FVector(IronHome, Mid.Y, TopZ), K) + FVector(0, 0, 110 * FMath::Sin(K * PI)), FRotator((1 - K) * MaxTilt, 0, 0));
		if (K >= 1) { Iron = 0; IronX = IronHome; Part["m_weight"]->SetActorEnableCollision(true); Sound(TEXT("metal_pot_02"), IronAt, .35f, .7f); }
	}

	if (Open) for (int i = 0; i < 2; i++) { Flight(i, Dt); Guide(i, Dt); }
	for (int i = 0; i < 2; i++)
	{	// the feet follow the slope; in the air the bear turns over once
		AHero* H = Who[i]; FRider& Q = R[i]; const float A = FMath::DegreesToRadians(Tilt), HH = H->GetSimpleCollisionHalfHeight(); FQuat To = FQuat::Identity; FVector Turn(0, 0, -HH);
		if (Q.On) To = FQuat::FindBetweenNormals(FVector::UpVector, H->GetActorRotation().UnrotateVector(FVector(FMath::Sin(A), 0, FMath::Cos(A))));
		if (Q.Fly >= 0 && (H->Bear || Q.Aim == 1)) { Q.Lean = FRotator(360 * FMath::SmoothStep(.08f, .92f, Q.Fly / Q.Long), 0, 0).Quaternion(); Turn.Z = 0; }
		else { if (Q.Fly >= 0) To = FRotator(14, 0, 0).Quaternion(); Q.Lean = FQuat::Slerp(Q.Lean, To, FMath::Min(1.f, Dt * 12)); }
		H->GetMesh()->SetRelativeLocationAndRotation(Turn + Q.Lean.RotateVector(Q.Body - Turn) - (Q.On ? FVector(0, 0, H->GetSimpleCollisionRadius() * (1 / FMath::Cos(A) - 1)) : FVector::ZeroVector), Q.Lean * Q.Turn);
	}

	Hung(Dt);

	if (Open && !Done())
	{
		if (Seated(0) && !Seated(1) && R[0].Still > 7 && Lit[1] <= 0 && Floor(Bear) == 0) Bear->Speak(TEXT("wait"));      // she waits for him
		if (Count() == 3 && Lit[0] > 1 && Lit[1] > 1 && Lit[2] > 1.3f && !R[0].Air && !R[1].Air) { DoneTime = 0; UE_LOG(LogTemp, Display, TEXT("MISSION done at %.1f"), Clock); }
	}
	else if (Done()) End(Dt);
}

void ALanternMission::Hung(float Dt)
{
	// the lanterns hang on their threads; the pull comes back up
	const float T = GetWorld()->GetTimeSeconds(); if (R[0].Hang < 0 && R[1].Hang < 0) { Pulled = FMath::FInterpTo(Pulled, 0, Dt, 5); Sway = FMath::FInterpTo(Sway, 0, Dt, 3); }
	for (int i = 0; i < 3; i++)
	{
		if (Lit[i] > 0) Lit[i] += Dt; const bool On = Lit[i] > .12f; const float Hit = Lit[i] > 0 ? FMath::Exp(-Lit[i] * 1.3f) : 0, Pop = Lit[i] > 0 ? 1 + .22f * FMath::Exp(-Lit[i] * 5) * FMath::Sin(Lit[i] * 16) : 1;
		AActor *A = Part[*FString::Printf(TEXT("m_lit%d"), i)], *B = Part[*FString::Printf(TEXT("m_unlit%d"), i)], *G = Part[*FString::Printf(TEXT("m_glow%d"), i)]; B->SetActorHiddenInGame(On); G->SetActorHiddenInGame(!On);
		const FVector At = LanternAt[i] + (i == 2 ? FVector(Sway * .7f, 0, -Pulled) : FVector::ZeroVector); const FRotator N(2 * FMath::Sin(T * 1.1f + i) + 12 * Hit * FMath::Sin(T * 6), 40 * i + 6 * FMath::Sin(T * .4f + i), 1.6f * FMath::Sin(T * .9f + i * 2) + 9 * Hit * FMath::Cos(T * 6));
		for (AActor* X : { A, B }) { X->SetActorLocationAndRotation(At, N); X->SetActorScale3D(FVector(X == A && !On ? .05f : Pop)); } G->SetActorLocation(At - FVector(0, 0, 12));
		if (On) G->FindComponentByClass<UPointLightComponent>()->SetIntensity(Glow * FMath::Min(1.f, Lit[i] * 3) * (1 + .05f * FMath::Sin(T * 7 + i * 3) + 1.2f * Hit));
	}
	Part["m_pull"]->SetActorLocationAndRotation(FVector(LanternAt[2].X + Sway, LanternAt[2].Y, PullZ - Pulled), FRotator(0, 0, 0));
}

void ALanternMission::End(float Dt)
{	// both screens turn to the window
	const float Was = DoneTime; DoneTime += Dt; Guests(Dt);
	if (Was <= 0) Dark(0, 1, .4f);
	if (Was < .45f && DoneTime >= .45f)
	{	// in the dark the two come together under the lanterns
		for (int i = 0; i < 2; i++) { const FVector At(i ? 150 : 215, i ? 125 : 22, Who[i]->GetSimpleCollisionHalfHeight() + 3); const FRotator N(0, (FVector(200, -20, 0) - At).Rotation().Yaw, 0); Who[i]->TeleportTo(At, N); Who[i]->GetCharacterMovement()->StopMovementImmediately(); if (Who[i]->Controller) Who[i]->Controller->SetControlRotation(FRotator(-10, N.Yaw, 0)); }
		Turn(true, FVector(-560, -60, 285), FVector(200, 5, 270), AHeroGame::Together ? 86 : 80, 0); Part["m_weight"]->SetActorHiddenInGame(true); FPostProcessSettings& S = Show->GetCameraComponent()->PostProcessSettings; S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = 700; Dark(1, 0, .6f);
	}
	if (Show && DoneTime < 7.65f) Show->AddActorWorldOffset(FVector(9, 0, 2) * Dt);
	if (Was < 7.2f && DoneTime >= 7.2f) Dark(0, 1, .4f);
	if (Was < 7.65f && DoneTime >= 7.65f) { Turn(false, FVector::ZeroVector, FVector::ZeroVector, 60, 0); if (!Gone) Part["m_weight"]->SetActorHiddenInGame(false); Dark(1, 0, .6f); }
}

void ALanternMission::Drive(AHero* H, bool& Up, bool& Act)
{	// one policy for each hero: look at the world, choose the next place
	const int i = H->Bear; const FVector P = H->GetActorLocation(); const float Dt = GetWorld()->GetDeltaSeconds(); if (Clock < 1.5f || Done() || Count() == 3) return;
	if (FMath::Fmod(Clock, 2.f) < Dt) UE_LOG(LogTemp, Display, TEXT("SEESAW %.0f %s %s floor %d on %d still %.1f tilt %.0f iron %d at %.0f fps %.0f"), Clock, i ? TEXT("bear") : TEXT("fox"), *P.ToCompactString(), Floor(H), R[i].On, R[i].Still, Tilt, Iron, IronX, 1 / FMath::Max(Dt, .001f));
	if (R[i].Fly >= 0 || R[i].Hang >= 0) return;
	const bool Last = Lit[0] > 0 && Lit[1] > 0; const int F = Floor(H);
	auto Go = [&](FVector2D W, bool Hop) { BotTo[i] = FVector(W, 0); const FVector D = BotTo[i] - P * FVector(1, 1, 0); if (D.Size() > 12) H->AddMovementInput(D.GetSafeNormal(), FMath::Min(1.f, D.Size() / 45)); Up = Hop && FMath::Fmod(Clock, .9f) < .22f; return D.Size(); };
	if (R[i].Air) { const FVector D = BotTo[i] - P * FVector(1, 1, 0); if (!R[i].Glide) H->AddMovementInput((D / 45 - H->GetVelocity() * FVector(1, 1, 0) / 200).GetClampedToMaxSize(1)); Up = !R[i].Glide; return; }
	auto Seat = [&]() { if (R[i].On || P.X > 150) Go({ 140, -62 }, false); else if (F) Go({ -145, -62 }, true); else if (P.X < -60 && P.Y > -12) Go({ 0, 58 }, false); else Go({ 225, P.Y > -62 ? 8. : -150. }, false); };
	auto Climb = [&](int To)
	{
		if (F == 0) { if (R[i].On && P.X < 0) Go({ -135, 36 }, true); else if (P.Y < -2) { if (P.X < 215) Go({ 240, P.Y < -92 ? -150. : 8. }, false); else Go({ 240, 58 }, false); } else Go({ -135, 42 }, FVector::Dist2D(P, FVector(-135, 42, 0)) < (i ? 125 : 95)); return false; }
		if (F >= To) return true;
		if (F == 1) Go({ i ? -240. : -365., 36 }, P.X > -200); else if (i) { if (FMath::Abs(P.X + 228) > 14) Go({ -228, 36 }, false); else Go({ -228, -62 }, true); } else if (FMath::Abs(P.X + 365) > 14) Go({ -365, 36 }, false); else Go({ -365, -62 }, true);
		return false;
	};
	const float Before = Clock - Dt; if (Slow && !Solo() && ((!i && Before < 4 && Clock >= 4) || (i && Before < 7 && Clock >= 7))) { H->SetActorLocation(FVector(0, 0, -400)); return; }      // both fall from the desk once
	BotTime += Dt; auto Other = [&]() { if (Solo() && BotTime > 1.2f) { BotTime = 0; Swap = true; } };      // one player changes the hero
	if (i == 0)
	{
		if (Slow && !Solo() && !Tried[0]) { Go({ 240, 60 }, false); return; }
		if (!Last || (Slow && !Tried[2])) { if (Seated(0) || (R[1].On && Tilt < 0)) Other(); else Seat(); return; }
		if (Solo() && !Seated(1) && Iron == 0) { Other(); return; }
		if (Climb(3)) { if (Iron == 0 && Near(H) < 0 && H->Held < 0) { if (P.X > IronX - 40 && P.Y > -122) Go({ P.X, -137 }, false); else if (P.X > IronX - 40) Go({ -375, -137 }, false); else Go({ IronX - 56, -62 }, false); } else Act = Iron == 0 && (Seated(1) || (Slow && !Tried[3])); }
		return;
	}
	if (Last && !(Slow && !Tried[2])) { if (Slow && !Tried[3]) { Go({ 60, -260 }, false); return; } if (Seated(1)) Other(); else Seat(); return; }
	if (Solo() && !Seated(0)) { if (Climb(Lit[0] <= 0 ? 1 : 3)) Other(); return; }
	if (Slow && !Tried[0])
	{	// first he only walks up the ruler
		if (!R[1].On || P.X > -120) { if (R[1].On || (P.X > 200 && FMath::Abs(P.Y - Mid.Y) < 25)) Go({ -145, -62 }, false); else Seat(); } else { Go({ -145, -62 }, false); if (Tilt == -MaxTilt) { Tried[0] = true; UE_LOG(LogTemp, Display, TEXT("MISSION slow feet only tip the ruler at %.1f"), Clock); } } return;
	}
	if (Climb(Lit[0] <= 0 || (Slow && !Tried[1]) ? 1 : 3) && Seated(0) && Tilt > MaxTilt * .99f) Go({ -140, -62 }, true);
}

// ---- the fourth mission: the little train

static const float Strong = 9, Step_ = 2, Behind_ = 225, RailTop = 7, Bit = 16, KeySide = 34, KeyHigh = 86;      // seconds of one winding; the engine is Behind_ before the wagon
static const FVector KeysHer(-486, 246, 128), KeysHerTo(-352, -28, 80), KeysHim(-104, -154, 176), KeysHimTo(-295, -88, 112), StageHop(-345, 318, 205), StageHopTo(-440, -120, 112), WindowEye(-22, 214, 246), WindowTo(545, -22, 208);
static UHeroAnim* Moves(AHero* H) { return H ? Cast<UHeroAnim>(H->GetMesh()->GetAnimInstance()) : nullptr; }
static float Soft(float A, float B, float X) { return FMath::SmoothStep(A, B, X); }

TArray<FName> ATrainMission::Names() const
{
	TArray<FName> N = { "m_track", "m_blocks", "m_engine", "m_wagon", "m_trainkey", "m_rod0", "m_rod1", "m_headlight", "m_ribbon0", "m_ribbon1", "m_bigbow0", "m_bigbow1", "m_stars", "m_rail", "m_guest3", "m_sun", "m_sky", "m_dome" };
	for (int i = 0; i < 10; i++) N.Add(*FString::Printf(TEXT("m_wheel%d"), i)); for (int i = 0; i < 5; i++) N.Add(*FString::Printf(TEXT("m_loose%d"), i)); return N;
}

void ATrainMission::BeginPlay()
{
	Super::BeginPlay(); All = false; if (!Ready) return;
	for (const TPair<FName, TObjectPtr<AActor>>& P : Part) for (const TCHAR* N : { TEXT("m_track"), TEXT("m_blocks"), TEXT("m_engine"), TEXT("m_wagon"), TEXT("m_trainkey"), TEXT("m_rod"), TEXT("m_headlight"), TEXT("m_ribbon"), TEXT("m_bigbow"), TEXT("m_stars"), TEXT("m_wheel") })
		if (P.Key.ToString().StartsWith(N)) { P.Value->SetActorHiddenInGame(true); P.Value->SetActorEnableCollision(false); }
	for (const TCHAR* N : { TEXT("m_engine"), TEXT("m_wagon"), TEXT("m_blocks") }) Part[N]->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);      // his camera looks through, hers stops
	// the same way as in tools/game/room_set.py (way): along the desk, round the far end, over the hill of blocks to the window
	auto Point = [](float T) { if (T < 1) return FVector(330 - 695 * T, 190, 0); if (T < 2) { const float A = PI / 2 + PI * (T - 1); return FVector(-365 + 185 * FMath::Cos(A), 5 + 185 * FMath::Sin(A), 0); } const float X = -365 + 1015 * (T - 2); return FVector(X, -180 + 225 * Soft(-250, 500, X), 33 * (Soft(-240, -90, X) - Soft(0, 150, X))); };
	FVector Old = Point(0); Way.Add(Old); float Walked = 0, Want = Step_; for (int i = 1; i <= 9000; i++) { const FVector P = Point(i / 3000.f); const float D = (P - Old).Size(); while (Want <= Walked + D) { Way.Add(FMath::Lerp(Old, P, (Want - Walked) / D)); Want += Step_; } Walked += D; Old = P; }
	Long = Walked; Stop = 695 + PI * 185 + 45; Last = Long - 112; S = 410; Rib[0].S = 660; Rib[1].S = 1060;
	for (int k = 0; k < 2; k++)
	{	// a ribbon lies across the rail in soft turns; its loose end is on the inner side, where the desk is empty
		const FVector C = At(Rib[k].S), D = (At(Rib[k].S + 5) - At(Rib[k].S - 5)).GetSafeNormal2D(), In(-D.Y, D.X, 0);
		for (int j = 0; j < 17; j++) { const float Q = 98 - 11 * j; Rib[k].J.Add(C + In * Q + D * 14 * FMath::Sin(j * .8f + k) + FVector(0, 0, 9)); }
		for (int i = 0; i < 8; i++)
		{
			USplineMeshComponent* M = NewObject<USplineMeshComponent>(this); M->SetMobility(EComponentMobility::Movable); M->SetStaticMesh(Part[TEXT("m_ribbon0")]->FindComponentByClass<UStaticMeshComponent>()->GetStaticMesh()); M->SetForwardAxis(ESplineMeshAxis::X, false); M->SetCollisionEnabled(ECollisionEnabled::NoCollision); M->SetUsingAbsoluteLocation(true); M->SetUsingAbsoluteRotation(true); M->RegisterComponent(); M->SetVisibility(false); Cloth.Add(M);
		}
	}
	for (TObjectPtr<ACameraActor>& A : Stage) { A = GetWorld()->SpawnActor<ACameraActor>(StageHop, (StageHopTo - StageHop).Rotation()); UCameraComponent* E = A->GetCameraComponent(); E->SetConstraintAspectRatio(false); E->SetFieldOfView(80); E->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true; E->PostProcessSettings.DepthOfFieldFocalDistance = 390; }
	auto Loop = [&](const TCHAR* N) { USoundBase* A = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sounds/%s.%s"), N, N)); if (!A) UE_LOG(LogTemp, Warning, TEXT("HERO sound missing: %s"), N); return A ? UGameplayStatics::SpawnSoundAtLocation(this, A, At(S), FRotator::ZeroRotator, .001f, 1, 0, nullptr, nullptr, false) : nullptr; };
	Wheels = Loop(TEXT("wheels_loop")); Whirr = Loop(TEXT("spring_loop")); Lamp = Part["m_headlight"]->FindComponentByClass<UPointLightComponent>()->Intensity;
}

bool ATrainMission::Solo() const { return !AHeroGame::Together; }

FVector ATrainMission::At(float D) const { const float F = FMath::Clamp(D / Step_, 0.f, Way.Num() - 1.001f); const int i = (int)F; return FMath::Lerp(Way[i], Way[i + 1], F - i); }

float ATrainMission::Flat(const FVector& P, float& Where) const
{
	float Best = 1e9f; for (int i = 0; i < Way.Num(); i += 4) { const float D = FVector::DistSquared2D(P, Way[i]); if (D < Best) { Best = D; Where = i * Step_; } } return FMath::Sqrt(Best);
}

FTransform ATrainMission::Car(bool Wagon) const
{	// both axles stand on the rail; before that it stands crooked beside it
	const float D = Wagon ? S - Behind_ : S, Off_ = 1 - On, Lift = RailTop * Soft(.70f, .90f, On); const FVector A = At(D + 55), B = At(D - 55); FVector P = (A + B) / 2 + FVector(0, -90 * Off_, Lift);
	FRotator N = (A - B).Rotation(); N.Yaw += (Wagon ? -5 : 8) * Off_; N.Roll = 3 * FMath::Sin(Soft(.70f, .95f, On) * PI) + Shake * FMath::Sin(Clock * 38 + Wagon) * .5f; P.X += Shake * .5f * FMath::Sin(Clock * 31); return FTransform(N, P);
}

FVector ATrainMission::KeyAt() const { return Who[1] ? Who[1]->GetActorLocation() + Who[1]->GetActorRotation().RotateVector(FVector(-26, -54, 14)) : FVector::ZeroVector; }

void ATrainMission::Lay()
{
	if (Out || !Ready) return; Out = true;
	for (const TPair<FName, TObjectPtr<AActor>>& P : Part) for (const TCHAR* N : { TEXT("m_track"), TEXT("m_blocks"), TEXT("m_engine"), TEXT("m_wagon"), TEXT("m_trainkey"), TEXT("m_rod"), TEXT("m_headlight"), TEXT("m_stars"), TEXT("m_wheel") }) if (P.Key.ToString().StartsWith(N)) P.Value->SetActorHiddenInGame(false);
	for (const TCHAR* N : { TEXT("m_engine"), TEXT("m_wagon"), TEXT("m_blocks") }) Part[N]->SetActorEnableCollision(true); Part["m_blocks"]->SetActorLocation(FVector::ZeroVector); Part["m_rail"]->SetActorHiddenInGame(true); for (USplineMeshComponent* M : Cloth) M->SetVisibility(true);
	const struct { FVector At; float Yaw; } To[] = { { FVector(-240, -488, 0), 0 }, { FVector(-622, -196, 0), 20 }, { FVector(-648, -262, 0), 40 }, { FVector(-55, 485, 0), -10 }, { FVector(-330, 508, 0), 3 } };      // what lay in the way of the rail and of the cameras
	for (int i = 0; i < 5; i++) Part[*FString::Printf(TEXT("m_loose%d"), i)]->SetActorLocationAndRotation(To[i].At, FRotator(0, To[i].Yaw, 0));
	Dome = Cast<UMaterialInstanceDynamic>(Part["m_dome"]->FindComponentByClass<UStaticMeshComponent>()->GetMaterial(0)); Shine = Part["m_stars"]->FindComponentByClass<UStaticMeshComponent>()->CreateDynamicMaterialInstance(0); if (Shine) Shine->SetScalarParameterValue(TEXT("Shine"), 0);
	Sun = Part["m_sun"]->FindComponentByClass<UDirectionalLightComponent>()->Intensity; Sky = Part["m_sky"]->FindComponentByClass<USkyLightComponent>()->Intensity; BirdAt = Perch = FVector(-622, -196, 73);
	for (TActorIterator<AHero> H(GetWorld()); H; ++H)
	{
		Who[H->Bear] = *H; H->Held = -1; if (H->Bear) { H->FindComponentByClass<USpringArmComponent>()->ProbeChannel = ECC_Visibility; H->Clockwork = true; }
		const FVector P(H->Bear ? -170 : -300, H->Bear ? -45 : -60, H->GetSimpleCollisionHalfHeight() + 3); const float Yaw = (FVector(300, 10, 0) - P).Rotation().Yaw; H->Start = P; H->TeleportTo(P, FRotator(0, Yaw, 0)); H->GetCharacterMovement()->StopMovementImmediately(); if (H->Controller) H->Controller->SetControlRotation(FRotator(-10, Yaw, 0));
	}
	Place(0); Ribbons(0); Birds(0); if (Painting) { Phase = Along; On = 1; Place(0); }
}

int ATrainMission::Near(const AHero* H, float More) const
{
	if (!Open || Done() || Phase >= Hop || !Who[0] || !Who[1]) return -1;
	const FVector P = H->GetActorLocation(); const float Feet = P.Z - H->GetSimpleCollisionHalfHeight();
	if (H->Bear) { const int i = Phase == Chain ? Big : Train; return Feet < 60 && Feet > -20 && FVector::Dist2D(P, Stand(i, H)) < 95 + More ? i : -1; }
	const int Has = H->Held; for (int k = 0; k < 2; k++) if (!Rib[k].Tied && Phase == Along && (Has == Ribbon + k || (Has < 0 && FVector::Dist2D(P, Rib[k].J[0]) < 62))) return Ribbon + k;
	const FVector Q = Who[1]->GetActorRotation().UnrotateVector(P - Who[1]->GetActorLocation());      // anywhere behind him is near enough; she steps to the key by herself
	return (FVector::Dist2D(P, Stand(Spring, H)) < 62 + More || (Q.Size2D() < 125 + More && Q.X < 15 && Q.Y < 25)) && FMath::Abs(P.Z - 48 - (Who[1]->GetActorLocation().Z - 88)) < 45 ? (int)Spring : -1;
}

FVector ATrainMission::Stand(int Hold, const AHero* H) const
{
	const float Z = H->GetActorLocation().Z; FVector P;
	if (Hold == Spring) P = Who[1]->GetActorLocation() + Who[1]->GetActorRotation().RotateVector(FVector(-41, -86, 0));
	else if (Hold == Big) P = Car(false).TransformPosition(FVector(28, 124, 0));
	else if (Phase == Off) P = Car(true).GetLocation() - FVector(0, 112, 0);
	else P = Car(true).TransformPosition(FVector(-160, 0, 0));
	return FVector(P.X, P.Y, Z);
}

float ATrainMission::Look(int Hold, const AHero* H) const { return Hold == Spring ? (KeyAt() - H->GetActorLocation()).Rotation().Yaw : Hold == Big ? Car(false).Rotator().Yaw - 90 : Phase == Off ? 90 : Car(true).Rotator().Yaw; }

void ATrainMission::Push(int Hold, FVector Go) { if (Hold == Train && Phase == Along) Shove = FMath::Clamp(FVector::DotProduct(Go, Car(true).GetRotation().GetForwardVector().GetSafeNormal2D()), 0., 1.); }

float ATrainMission::Rolls(int Hold) const { return Hold == Spring ? (Who[1] ? Who[1]->GetVelocity().Size2D() + (Who[1]->Held == Train ? Speed : 0) : 0) : Hold == Train ? Speed : 0; }

FString ATrainMission::Goal() const
{
	if (Done()) return TEXT("وصل الطائر إلى أصدقائه. أحسنتما!");
	return Phase == Off ? TEXT("القطار خارج السكة. لُفّي مفتاح الدب ليدفعه") : Phase == Along ? TEXT("طائر متعب ينتظر في آخر المكتب. أوصلا القطار إليه") : Phase == Chain ? TEXT("مفتاحان معًا: الثعلبة تلفّ الدب، والدب يلفّ القطار") : TEXT("انطلق القطار إلى النافذة!");
}

FString ATrainMission::Word(const AHero* H) const
{
	if (Phase == Ride && !Done()) return H->Bear ? TEXT("لوّح للفوانيس") : TEXT("لوّحي للفوانيس"); if (Phase >= Hop) return FString();
	const bool Has = H->Held >= 0; const int N = Has ? H->Held : Near(H); if (N < 0) return FString();
	if (N >= Ribbon) return Has ? TEXT("أبعديه عن السكة!") : TEXT("اسحبي الشريط");
	if (N == Spring) return !Has ? TEXT("لُفّي مفتاح الدب") : Phase == Chain ? TEXT("لا تتوقفي!") : Wind > Strong * .97f ? TEXT("امتلأ! اتركيه") : TEXT("لُفّي... لُفّي!");
	if (N == Big) return !Has ? TEXT("لُفّ مفتاح القطار") : Winds ? TEXT("معًا!") : Wind > 0 ? TEXT("الزنبرك قوي! نحتاج إلى الثعلبة") : TEXT("نامت قوّته. الثعلبة تلفّ مفتاحه");
	if (!Has) return Phase == Off ? TEXT("ادفع القطار إلى السكة") : TEXT("أمسك القطار"); if (Wind <= 0) return TEXT("نامت قوّته. الثعلبة تلفّ مفتاحه");
	return Phase == Off ? TEXT("ادفع! ادفع!") : Speed < 3 && Shove <= 0 ? TEXT("ادفع إلى الأمام") : Asked ? TEXT("شريط على السكة. الثعلبة تسحبه") : TEXT("إلى الأمام!");
}

bool ATrainMission::Next(const AHero* H, FVector& To) const
{
	if (Done()) { To = H->Bear && DoneTime > 2.6f ? WindowEye : BirdAt; return false; } if (Phase >= Hop) return false;
	if (H->Bear) { To = Phase == Chain ? Car(false).TransformPosition(FVector(28, 60, 175)) : Car(true).TransformPosition(FVector(Phase == Off ? 0 : -60, 0, 150)); return true; }
	const FVector Key = KeyAt() + FVector(0, 0, 112); if (Phase != Along || Wind < 3) { To = Key; return Phase != Off || Wind < Strong * .5f; }
	for (const FRibbon& Q : Rib) if (!Q.Tied) { To = Q.J[0] + FVector(0, 0, 105); return true; }
	To = Key; return Wind < 5;
}

void ATrainMission::Winding(float Dt)
{	// one winding: the teeth click, the head comes up; then it runs down like every toy
	AHero *Fox = Who[0], *Bear = Who[1]; const bool Was = Winds; Winds = Open && Phase < Hop && Fox->Held == Spring; const bool Pushes = Bear->Held == Train && Speed > 4, Joy = Phase >= Hop;
	if (Winds)
	{
		if (!Was) { UE_LOG(LogTemp, Display, TEXT("MISSION she winds him at %.1f, he had %.1f"), Clock, Wind); if (Wind < 1) Doze = .5f; if (Wind < 3) Look(1); }
		if (Doze > 0) { Doze -= Dt; if (Doze <= 0) if (UHeroAnim* A = Moves(Bear)) A->Pop(); }      // two clicks, and then he wakes with a jump
		const float Old = Wind; Wind = FMath::Min(Strong, Wind + Dt * Strong / 2.4f); if (Old < Strong && Wind == Strong) { UE_LOG(LogTemp, Display, TEXT("MISSION he is wound up at %.1f"), Clock); Face(Bear, EFace::Happy, 2.5f); Sound(TEXT("metal_latch"), KeyAt(), .35f, 1.3f); }
		Tooth -= Dt; if (Tooth < 0 && (Wind < Strong || Phase == Chain)) { Tooth = .21f; KeyStep += 52; Sound(*FString::Printf(TEXT("key_click_0%d"), FMath::RandRange(1, 3)), KeyAt(), .5f, .9f + .25f * Wind / Strong); }
	}
	else if (!Joy)
	{
		const float Old = Wind, Rate = Pushes || (Phase == Off && Bear->Held == Train) ? 1.f : Bear->GetVelocity().Size2D() > 15 ? .30f : .10f; Wind = FMath::Max(0.f, Wind - Dt * Rate); Doze = 0; if (Old > 0 && Wind < .8f * Rate) Look(0); if (Old > 0 && Wind == 0) { UE_LOG(LogTemp, Display, TEXT("MISSION he ran down at %.1f"), Clock); if (UHeroAnim* A = Moves(Bear)) A->Yawn(); Sound(TEXT("key_click_02"), KeyAt(), .35f, .6f); }
	}
	if (Joy) Wind = Strong;
	const float K = Wind / Strong; Live = FMath::FInterpTo(Live, Wind <= 0 || Doze > 0 ? 0 : Joy ? 1 : .35f + .65f * Soft(0, .3f, K), Dt, Winds ? 7 : 3);
	if (KeyStep > 0) { const float D = FMath::Min(KeyStep, Dt * 420); KeyStep -= D; KeyTurn += D; } else KeyTurn -= Dt * (Wind > 0 ? 30 + 330 * K * K : 0);      // back fast, then slower and slower
	Bear->Lively = Live; Bear->KeyTurn = KeyTurn;
}

void ATrainMission::Rolling(float Dt)
{
	AHero *Fox = Who[0], *Bear = Who[1]; const bool Holds = Bear->Held == Train || Bear->Held == Big; Shake = FMath::FInterpTo(Shake, 0, Dt, 6); Turns = false; Asked = false; Squeak -= Dt;
	if (Phase == Off)
	{
		const bool Goes = Holds && Wind > 0; Speed = FMath::FInterpTo(Speed, Goes ? 25 * Live : 0, Dt, 4); const float Old = On; On = FMath::Min(1.f, On + Speed * Dt / 110);
		if (Holds && !Goes) { Shake = FMath::Max(Shake, .5f); if (Squeak < 0) { Squeak = 1.3f; Sound(TEXT("wood_creak_03"), Car(true).GetLocation(), .3f, .9f); } } else if (Goes && Squeak < 0) { Squeak = .7f; Sound(TEXT("wood_creak_03"), Car(true).GetLocation(), .28f, 1.2f); }
		if (Old < .86f && On >= .86f) { Sound(TEXT("train_on_rail"), Car(false).GetLocation(), .9f); Shake = 3; }
		if (On >= 1) { Phase = Along; Speed = 0; Bear->Held = -1; UE_LOG(LogTemp, Display, TEXT("MISSION the train is on the rail at %.1f"), Clock); }
	}
	else if (Phase == Along)
	{
		float Limit = Stop, Where = 0; for (const FRibbon& Q : Rib) if (!Q.Tied) for (int j = 0; j < Q.J.Num(); j += 2) if (Flat(Q.J[j], Where) < 64 && FMath::Abs(Where - Q.S) < 130) Limit = FMath::Min(Limit, FMath::Max(S, FMath::Min(Where, Q.S) - 128));
		if (Flat(Fox->GetActorLocation(), Where) < 72 && Fox->GetActorLocation().Z < 110 && Where > S - 60 && Where < S + 260) Limit = FMath::Min(Limit, FMath::Max(S, Where - 142));      // never over a friend
		const float Want = Holds && Wind > 0 ? 76 * Shove * Live : 0; Speed = FMath::FInterpConstantTo(Speed, S >= Limit - .5f ? 0 : Want, Dt, Want > Speed ? 90 : 150); const float Old = S; S = FMath::Min(FMath::Max(S, Limit), S + Speed * Dt); Rolled += S - Old; Asked = Holds && Shove > 0 && S >= Limit - .5f && Limit < Stop;
		if (Holds && Shove > 0 && Wind <= 0 && Squeak < 0) { Squeak = 1.4f; Shake = 1; Sound(TEXT("wood_creak_03"), Car(true).GetLocation(), .25f, .9f); }
		if (S >= Stop) { Phase = Chain; Speed = 0; Bear->Held = -1; if (Fox->Held >= Ribbon) Fox->Held = -1; Sound(TEXT("metal_latch"), Car(false).GetLocation(), .5f, .8f); UE_LOG(LogTemp, Display, TEXT("MISSION the train is at the bird at %.1f"), Clock); }
	}
	else if (Phase == Chain)
	{	// the big spring eats his strength at once: only when she winds him all the time does it go round
		if (Bear->Held == Big && Wind > 0)
		{
			Turns = true; const float Old = Full; Full = FMath::Min(1.f, Full + Dt * Live / 5.6f); Wind = Winds ? FMath::Max(1.f, Wind - Dt * 4.4f) : FMath::Max(.001f, Wind - Dt * 4.4f); if (Wind <= .01f) Wind = .02f;
			if ((int)(Old * 18) != (int)(Full * 18)) { Sound(*FString::Printf(TEXT("key_big_0%d"), FMath::RandRange(1, 3)), Car(false).GetLocation(), .75f, .85f + .4f * Full); Shake = 1.2f; }
		}
		KeyBig = FMath::FInterpTo(KeyBig, FMath::FloorToFloat(Full * 18) * 60, Dt, 9);
		if (Full >= 1) { Phase = Hop; HopTime = 0; for (int i = 0; i < 2; i++) { Who[i]->Held = -1; R[i].From = Who[i]->GetActorLocation(); R[i].On = R[i].Swung = false; R[i].Face = 0; Face(Who[i], EFace::Happy, 4); } Part["m_engine"]->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); Part["m_wagon"]->FindComponentByClass<UPrimitiveComponent>()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore); Shake = 5; Sound(TEXT("metal_latch"), Car(false).GetLocation(), .8f, .7f); UE_LOG(LogTemp, Display, TEXT("MISSION the train is wound up at %.1f"), Clock); }
	}
	else if (Phase == Hop) { HopTime += Dt; Shake = FMath::Max(Shake, 1.1f); KeyBig -= Dt * 60; if (HopTime > 2.5f) { Phase = Ride; RideTime = 0; Rolled = 0; Sound(TEXT("train_on_rail"), Car(false).GetLocation(), .5f, 1.2f); Bear->Wish(TEXT("scared")); UE_LOG(LogTemp, Display, TEXT("MISSION the ride begins at %.1f"), Clock); } }
	else if (Phase == Ride)
	{
		const float Old = RideTime; RideTime += Dt; const float Left = Last - S; Speed = FMath::Min3(118.f, 8 + 48 * RideTime, FMath::Sqrt(FMath::Max(0.f, 2 * 40 * Left)) + 2); S = FMath::Min(Last, S + Speed * Dt); Rolled += Speed * Dt; KeyBig -= Dt * Speed * 2.1f;
		if (Old < 4.5f && RideTime >= 4.5f) Fox->Wish(TEXT("no_fear"));
		if (Left < 1.5f) { Phase = There; Speed = 0; Shake = 2; DoneTime = 0; Sound(TEXT("metal_latch"), Car(false).GetLocation(), .6f, .9f); UE_LOG(LogTemp, Display, TEXT("MISSION the ride took %.1f seconds"), RideTime); UE_LOG(LogTemp, Display, TEXT("MISSION done at %.1f"), Clock); }
	}
	const FVector E = Car(false).GetLocation(); if (Wheels) { Wheels->SetWorldLocation(E); Wheels->SetVolumeMultiplier(FMath::Max(.001f, Phase == Off ? 0 : .5f * FMath::Min(1.f, Speed / 90))); Wheels->SetPitchMultiplier(.7f + .45f * Speed / 100); }
	if (Whirr) { Whirr->SetWorldLocation(E); Whirr->SetVolumeMultiplier(FMath::Max(.001f, Phase == Ride || Phase == Hop ? .22f : 0)); Whirr->SetPitchMultiplier(.75f + .4f * Speed / 100); }
}

void ATrainMission::Ribbons(float Dt)
{
	Dt = FMath::Min(Dt, .05f);      // one slow picture must not crumple the ribbon
	for (int k = 0; k < 2; k++)
	{
		FRibbon& Q = Rib[k]; const bool Has = Who[0] && Who[0]->Held == Ribbon + k; float Where = 0;
		const FTransform Car_ = Car(true); const FVector Knot = Car_.TransformPosition(k ? FVector(-97, 0, 76) : FVector(0, 60, 72));
		if (!Q.Tied)
		{
			if (Has) Q.J[0] = Who[0]->GetMesh()->GetBoneLocation(TEXT("hand_R")); else Q.J[0].Z -= 200 * Dt;
			for (int j = 0; j < Q.J.Num(); j++)
			{
				if (j) { Q.J[j].Z -= 200 * Dt; const FVector D = Q.J[j] - Q.J[j - 1]; if (D.Size() > Bit) Q.J[j] = Q.J[j - 1] + D.GetSafeNormal() * Bit; }
				const float Side = Flat(Q.J[j], Where); Q.J[j].Z = FMath::Max(Q.J[j].Z, Way[(int)(Where / Step_)].Z + (Side < 50 ? 8.4f : 1.2f) + .25f * (j % 3));
			}
			bool Clear = Has; for (const FVector& J : Q.J) if (Flat(J, Where) < 66 && FMath::Abs(Where - Q.S) < 170) Clear = false;
			if (Clear) { Q.Tied = true; Sound(TEXT("cloth_02"), Q.J[0], .6f, 1.2f); Sound(TEXT("card_fan_02"), Q.J[0], .5f, 1.2f); UE_LOG(LogTemp, Display, TEXT("MISSION ribbon %d is off the rail at %.1f"), k, Clock); if (Who[0]) Face(Who[0], EFace::Happy, 2.5f); }
		}
		else if (Q.Gone < 1)
		{	// it flies up and ties itself round the wagon
			Q.Gone = FMath::Min(1.f, Q.Gone + Dt / 1.1f); for (int j = 0; j < Q.J.Num(); j++) { const float D = Soft(.02f * j, .55f + .02f * j, Q.Gone); FVector& J = Q.J[j]; J = FMath::Lerp(J, Knot + FVector(0, 0, 60 * (1 - D)) + 26 * (1 - D) * FVector(FMath::Cos(j * .7f + Clock * 9), FMath::Sin(j * .7f + Clock * 9), 0), FMath::Min(1.f, Dt * (2 + 14 * D))); }
			if (Q.Gone >= 1) { Sound(TEXT("cloth_04"), Knot, .5f, 1.1f); for (int i = 0; i < 8; i++) Cloth[k * 8 + i]->SetVisibility(false); }
		}
		AActor* Bow = Part[k ? TEXT("m_bigbow1") : TEXT("m_bigbow0")]; Bow->SetActorHiddenInGame(Q.Gone < .55f); if (Q.Gone >= .55f) { const float B = Soft(.55f, .95f, Q.Gone); Bow->SetActorTransform(FTransform((Car_.GetRotation() * FRotator(0, k ? 180 : 90, 0).Quaternion()), Knot, FVector(FMath::Max(.02f, B * (1 + .35f * FMath::Sin(B * PI)))))); }
		if (Q.Gone >= 1) continue;
		const float Wide = 1 - .7f * Soft(.4f, 1, Q.Gone); auto Tan = [&](int j) { return (Q.J[FMath::Min(j + 1, 16)] - Q.J[FMath::Max(j - 1, 0)]) * (j == 0 || j == 16 ? 2.f : 1.f); };
		for (int i = 0; i < 8; i++) { USplineMeshComponent* M = Cloth[k * 8 + i]; M->SetStartScale(FVector2D(Wide), false); M->SetEndScale(FVector2D(Wide), false); M->SetStartAndEnd(Q.J[i * 2], Tan(i * 2), Q.J[i * 2 + 2], Tan(i * 2 + 2), true); }
	}
}

void ATrainMission::Place(float Dt)
{	// engine, wagon, wheels, rods, key and lamp
	const FTransform E = Car(false), W = Car(true); Part["m_engine"]->SetActorTransform(E); Part["m_wagon"]->SetActorTransform(W);
	auto Put = [&](const TCHAR* N, const FTransform& C, FVector P, FRotator Q) { Part[N]->SetActorTransform(FTransform(C.GetRotation() * Q.Quaternion(), C.TransformPosition(P))); };
	const float Big_ = -FMath::RadiansToDegrees(Rolled / 22), Small = -FMath::RadiansToDegrees(Rolled / 15.5f), Crank = FMath::DegreesToRadians(Big_);
	for (int i = 0; i < 10; i++)
	{
		const bool L = i % 2 == 1; const float X = i < 4 ? (i < 2 ? -50 : 4) : i < 6 ? 60 : i < 8 ? -56 : 56, A = i < 4 ? Big_ : Small;
		Put(*FString::Printf(TEXT("m_wheel%d"), i), i < 6 ? E : W, FVector(X, L ? -33 : 33, i < 4 ? 22 : 15.5f), L ? FRotator(-A, 180, 0) : FRotator(A, 0, 0));
	}
	for (int i = 0; i < 2; i++) Put(i ? TEXT("m_rod1") : TEXT("m_rod0"), E, FVector(4 + 10.5f * FMath::Cos(Crank), i ? -42 : 42, 22 + 10.5f * FMath::Sin(Crank)), FRotator(0, 0, 0));
	Put(TEXT("m_trainkey"), E, FVector(28, KeySide, KeyHigh), FRotator(KeyBig, 0, 0)); Part["m_headlight"]->SetActorLocation(E.TransformPosition(FVector(112, 0, 118))); Part["m_headlight"]->FindComponentByClass<UPointLightComponent>()->SetIntensity(Lamp * (.35f + .65f * Soft(0, .6f, Dusk)) * (1 + .04f * FMath::Sin(Clock * 6)));
}

void ATrainMission::Riders(float Dt)
{	// they jump up one after the other, and then nothing can take them off the train
	if (Phase < Hop || (Done() && DoneTime > 7.4f)) return;
	const FTransform E = Car(false), W = Car(true);
	for (int i = 0; i < 2; i++)
	{
		AHero* H = Who[i]; FRider& Q = R[i]; UCharacterMovementComponent* M = H->GetCharacterMovement(); const FTransform& C = i ? W : E; const FVector Seat = i ? FVector(-24, 0, 47.5f + 88) : FVector(-53, 0, 135.5f + 48); const float Begin = i ? .25f : .95f, K = FMath::Clamp((HopTime - Begin) / .95f, 0.f, 1.f), Bump = Phase == Ride ? .9f * FMath::Sin(Rolled * .105f + i) * Speed / 118 : 0; if (K <= 0) continue;
		if (!Q.On) { Q.On = true; Q.From = H->GetActorLocation(); H->SetActorEnableCollision(false); M->StopMovementImmediately(); M->SetMovementMode(MOVE_None); H->Riding = true; if (UHeroAnim* A = Moves(H)) A->Jumped(); Sound(i ? TEXT("metal_click") : TEXT("card_fan_01"), Q.From, .4f); }
		const FVector P = C.TransformPosition(Seat + FVector(0, 0, Bump)); const float Up = 4 * K * (1 - K) * (i ? 95 : 75); H->SetActorLocation(FMath::Lerp(Q.From, P, K) + FVector(0, 0, Up)); const bool Was = H->Leaps; H->Leaps = K < 1;
		if (Was && !H->Leaps) { if (UHeroAnim* A = Moves(H)) A->Landed(.6f); Shake = i ? 3 : 1; Sound(i ? TEXT("metal_pot_02") : TEXT("card_shove_02"), P, .4f, i ? .8f : 1.05f); }
		float Turn = 0; if (Phase == Ride && !H->Steer.IsNearlyZero()) Q.Face = FMath::FindDeltaAngleDegrees(C.Rotator().Yaw, H->GetControlRotation().Yaw + FMath::RadiansToDegrees(FMath::Atan2(H->Steer.X, H->Steer.Y)));      // they turn on their place, that is all
		if (Done()) Turn = i ? (DoneTime < 2.6f ? 50 : 106) : DoneTime < 3.8f ? 65 : 150; else Turn = Q.Face;
		const FQuat To = C.GetRotation() * FRotator(0, Turn, 0).Quaternion(); H->SetActorRotation(FQuat::Slerp(H->GetActorQuat(), To, FMath::Min(1.f, Dt * (Phase == Hop ? 8 : 5)))); H->Drift = E.GetRotation().GetForwardVector() * Speed;
	}
}

void ATrainMission::Look(int What)
{
	if (Phase >= Chain) return;      // there his own screen shows his face
	if (What == 1 && LookTime > 0) { LookTime = FMath::Max(LookTime, 1.35f); Looked[Phase][1] = true; return; }      // still looking when she comes: stay until he is awake
	const AHero* Bear_ = Who[1]; if (Looked[Phase][What]) return; const FVector Head = Who[1]->GetActorLocation() + FVector(0, 0, 52); FCollisionQueryParams No; float Far = 0;
	for (float A : { 14.f, 28.f, 2.f, 42.f, -10.f, 56.f, 70.f })
	{	// before him, where his face is turned; the key and she stand behind his shoulder
		FHitResult Hit; const FVector E = Head + FRotator(4, Who[1]->GetActorRotation().Yaw + A, 0).Vector() * 330; const float D = GetWorld()->SweepSingleByChannel(Hit, Head, E, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12), No) ? Hit.Distance : 330; if (D > Far + 20) { Far = D; LookYaw = Who[1]->GetActorRotation().Yaw + A; } if (Far > 320) break;
	}
	if (Far < 220) return; LookFar = Bear_->Held == Train && Phase == Along ? FMath::Min(Far, 255.f) : Far; Looked[Phase][What] = true; LookTime = What ? 1.7f : 1.95f; LookOff = LookYaw - Bear_->GetActorRotation().Yaw; UE_LOG(LogTemp, Display, TEXT("MISSION a look at his face, he %s, at %.1f"), What ? TEXT("wakes") : TEXT("runs down"), Clock);
}

float ATrainMission::Sight(const AHero* H, FRotator N, float& Hidden, float Ahead) const
{	// how far her camera can go back this way, and how much of her the bear hides (0 to 1)
	const FVector Me = H->GetActorLocation() + H->GetVelocity() * Ahead + FVector(0, 0, 25), Back = -N.Vector(), B = Who[1]->GetActorLocation(); FHitResult Hit; FCollisionQueryParams No; No.AddIgnoredActor(H);
	float D = GetWorld()->SweepSingleByChannel(Hit, Me, Me + Back * 330, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(14), No) ? Hit.Distance : 330;
	const FVector2D M(Me), T(B), Post(400, -165), C = FMath::ClosestPointOnSegment2D(T, M, M + FVector2D(Back) * (D + 30)); if ((FMath::ClosestPointOnSegment2D(Post, M, M + FVector2D(Back) * D) - Post).Size() < 34) D = FMath::Min(D, 120.f);      // the thin lever stops no camera, but it hides her
	Hidden = FVector2D::DotProduct(T - M, FVector2D(Back)) > 0 ? FMath::Clamp((92 - (C - T).Size()) / 24, 0., 1.) : 0; return D;
}

FRotator ATrainMission::FreeSide(const AHero* H, float Yaw) const
{
	float Best = -9; FRotator To(-8, Yaw, 0); for (int k = 0; k < 42; k++) { const float A = (k % 2 ? 1 : -1) * ((k % 21 + 1) / 2) * 18.f; const FRotator N(k < 21 ? -8 : -27, Yaw + A, 0); float Hidden; const float D = FMath::Min(Sight(H, N, Hidden), Sight(H, N, Hidden, .4f)), V = D / 330 - Hidden - FMath::Abs(A) / 500 - (k < 21 ? 0 : .12f); if (V > Best) { Best = V; To = N; } } return To;
}

void ATrainMission::Views(float Dt)
{
	AHero* Bear = Who[1]; LookTime -= Dt; if (Phase >= Chain) LookTime = 0;
	for (int i = 0; i < 2; i++)
	{
		AHero* H = Who[i]; FRider& Q = R[i]; APlayerController* C = Cast<APlayerController>(H->Controller); Q.Mouse -= Dt; if (!C) { Q.Kind = 0; continue; } if (Done()) continue;
		float X = 0, Y = 0; C->GetInputMouseDelta(X, Y); if (FMath::Abs(X) + FMath::Abs(Y) > .05f || !H->Glance.IsNearlyZero()) Q.Mouse = 3;
		// at the chain of two keys each has an own place: she and his key, he and the key of the train
		const int Kind = Phase == Hop || (Phase == Ride && RideTime < .7f) ? 3 : Phase == Chain && Bear->Held == Big && FVector::Dist2D(Bear->GetActorLocation(), Stand(Big, Bear)) < 40 && (i || H->Held == Spring) ? 2 : LookTime > 0 && (!i || Solo()) ? 1 : 0;
		ACameraActor* A = Stage[i]; UCameraComponent* Lens = A->GetCameraComponent(); const FVector Was = A->GetActorLocation();
		if (Kind == 1)
		{	// goes with him, and comes round when he turns away
			const float Off_ = FMath::FindDeltaAngleDegrees(Bear->GetActorRotation().Yaw + LookOff, LookYaw); if (FMath::Abs(Off_) > 22) LookYaw -= (Off_ - 22 * FMath::Sign(Off_)) * FMath::Min(1.f, Dt * 6); const bool Close = LookFar < 280;
			const FVector Side = FRotator(0, LookYaw + 90, 0).Vector(), Head = Bear->GetActorLocation() + FVector(0, 0, 45), Eye = Bear->GetActorLocation() + FVector(0, 0, Close ? 92 : 72) + FRotator(0, LookYaw, 0).Vector() * LookFar, P = Q.Kind == 1 ? FMath::VInterpTo(Was, Eye, Dt, 12) : Eye, Aim = Head + Side * 14 - FVector(0, 0, Close ? 10 : 22);
			A->SetActorLocationAndRotation(P, (Aim - P).Rotation()); Lens->SetFieldOfView(AHeroGame::Together ? (Close ? 60 : 52) : 60); Lens->PostProcessSettings.DepthOfFieldFocalDistance = (Head - P).Size() - 25;
		}
		else if (Kind == 2) { const FVector P = i ? KeysHim : KeysHer, T = i ? KeysHimTo : KeysHerTo; A->SetActorLocationAndRotation(P, (T - P).Rotation()); Lens->SetFieldOfView(AHeroGame::Together ? 58 : 70); Lens->PostProcessSettings.DepthOfFieldFocalDistance = (T - P).Size(); }
		else if (Kind == 3) { A->SetActorLocationAndRotation(StageHop, (StageHopTo - StageHop).Rotation()); Lens->SetFieldOfView(AHeroGame::Together ? 66 : 72); Lens->PostProcessSettings.DepthOfFieldFocalDistance = 390; }      // for the jump a place where nobody flies into the picture
		if (Kind != Q.Kind) { if (!Kind || !Q.Kind) C->SetViewTargetWithBlend(Kind ? (AActor*)A : H, 0); else C->PlayerCameraManager->SetGameCameraCutThisFrame(); Q.Kind = Kind; } else if (Kind && C->GetViewTarget() != A) C->SetViewTargetWithBlend(A, 0);      // Tab gives the camera back to the hero. Always a cut: a glide would go through somebody
		FRotator N = C->GetControlRotation();
		if (Phase >= Hop)
		{	// first the riders from the side, then slowly round until the window lies ahead; whoever looks about keeps the own view
			const float Yaw = Car(false).Rotator().Yaw, Side = i ? -66 : -128, Down = i ? FMath::Lerp(-25.f, -9.f, Soft(2.5f, 7, RideTime)) : -9; if (!Q.Swung) { Q.Swung = true; Q.Turn = Yaw; N = FRotator(Down, Yaw + Side, 0); }
			N.Yaw += FMath::FindDeltaAngleDegrees(Q.Turn, Yaw); Q.Turn = Yaw; if (Q.Mouse <= 0) { const float To = Yaw + FMath::Lerp(Side, i ? 22.f : -22.f, Soft(i ? 2.5f : 1.5f, i ? 7.f : 6.5f, RideTime)); N.Yaw += FMath::FindDeltaAngleDegrees(N.Yaw, To) * FMath::Min(1.f, Dt * 2.5f); N.Pitch = FMath::FInterpTo(FRotator::NormalizeAxis(N.Pitch), Down, Dt, 2); }
			if (i) H->FindComponentByClass<USpringArmComponent>()->SocketOffset = FVector(0, 95 * (1 - Soft(3, 7, RideTime)), 45);      // the fox and the bird are in his picture too
			C->SetControlRotation(N); continue;
		}
		if (i || Kind == 2) continue;
		// while she winds him her camera comes round, so both faces and the key are in the picture; then it goes back. It never stays where the bear or a thing hides her
		const float His = Bear->GetActorRotation().Yaw, Quick = Kind == 1 ? 1.f : FMath::Min(1.f, Dt * 6); float Hidden = 0; Q.SideTime -= Dt;
		if (H->Held == Spring)
		{
			auto Pick = [&] { const FRotator F = FreeSide(H, His + 138); Q.Face = F.Yaw - His; Q.Tilt = F.Pitch; }; if (!Q.Swung) { Q.Swung = true; Q.Back = N.Yaw; Q.Bad = 0; Pick(); }
			const float D = Sight(H, FRotator(Q.Tilt, His + Q.Face, 0), Hidden); const bool Ill = Hidden > .3f || D < 240; Q.Bad = Ill || Q.Bad < 0 ? Q.Bad + Dt : 0; if (Ill && Q.Bad > .15f) { Q.Bad = -.5f; Pick(); }
			if (Q.Mouse <= 0) { N.Yaw += FMath::FindDeltaAngleDegrees(N.Yaw, His + Q.Face) * Quick; N.Pitch += (Q.Tilt - FRotator::NormalizeAxis(N.Pitch)) * Quick; C->SetControlRotation(N); } continue;
		}
		auto Turn_ = [&](float Yaw) { const FRotator F = FreeSide(H, Yaw); Q.Side = F.Yaw; Q.Tilt = F.Pitch; Q.SideTime = .9f; }; if (Q.Swung) { Q.Swung = false; Q.Bad = 0; Turn_(Q.Back); }
		N.Pitch = FRotator::NormalizeAxis(N.Pitch); const float D = FMath::Min(Sight(H, N, Hidden, .2f), Sight(H, N, Hidden, .45f)); if (Hidden < .4f && D > 235) Q.Bad = 0; else if ((Q.Bad += Dt) > .08f && Q.SideTime < .55f) Turn_(N.Yaw);
		if (Q.Mouse > 0) continue; if (Q.SideTime > 0) { N.Yaw += FMath::FindDeltaAngleDegrees(N.Yaw, Q.Side) * Quick; N.Pitch += (Q.Tilt - N.Pitch) * Quick; C->SetControlRotation(N); }
		else if (N.Pitch < -14) { float Low = 0; const float L = Sight(H, FRotator(-8, N.Yaw, 0), Low); if (Low < .2f && L > 300) { N.Pitch = FMath::FInterpTo(N.Pitch, -10, Dt, 1.5f); C->SetControlRotation(N); } }
	}
}

void ATrainMission::Night(float Dt)
{	// from the last evening light to a soft blue night; the lamps and the lanterns keep the desk warm and clear
	const float Want = Done() ? 1 : Phase == Ride ? .55f + .3f * FMath::Clamp((S - Stop) / (Last - Stop), 0.f, 1.f) : FMath::Min(.5f, .08f * Clock); Dusk = FMath::FInterpConstantTo(Dusk, Want, Dt, Done() ? .16f : .09f); const float K = Dusk;
	UDirectionalLightComponent* L = Part["m_sun"]->FindComponentByClass<UDirectionalLightComponent>(); L->SetIntensity(Sun * FMath::Lerp(1.f, .78f, K)); L->SetLightColor(FMath::Lerp(FLinearColor(1, .50f, .27f), FLinearColor(.50f, .62f, 1), Soft(.2f, .9f, K)));
	USkyLightComponent* A = Part["m_sky"]->FindComponentByClass<USkyLightComponent>(); A->SetIntensity(Sky * FMath::Lerp(1.f, 1.35f, K)); A->SetLightColor(FMath::Lerp(FLinearColor(.78f, .76f, 1), FLinearColor(.66f, .72f, 1), K));
	if (Dome) Dome->SetScalarParameterValue(TEXT("Night"), Soft(.05f, .95f, K)); if (Shine) Shine->SetScalarParameterValue(TEXT("Shine"), 2.2f * Soft(.38f, 1, K));
}

void ATrainMission::Birds(float Dt)
{	// too tired to fly: it sits on a block, then on the edge of the wagon; at the window its friends come and it flies with them
	AActor* A = Part["m_guest3"]; A->SetActorHiddenInGame(false); const float T = GetWorld()->GetTimeSeconds(); FRotator Lean(0, 28 + 6 * FMath::Sin(T * .7f), 3 * FMath::Sin(T * 1.3f)); FVector To = Perch; const FTransform W = Car(true); const FVector Rim = W.TransformPosition(FVector(88, 30, 92));
	if (Phase >= Hop) BirdTime += Dt; const float K = Soft(.4f, 1.9f, BirdTime);
	if (Phase < Hop) { To.Z += 2.5f * FMath::Sin(T * 1.6f); Lean.Roll += 10 * FMath::Max(0.f, FMath::Sin(T * .9f)) * FMath::Sin(T * 15); }      // it tries its wings a little
	else { To = FMath::Lerp(Perch, Rim, K) + FVector(0, 0, 70 * FMath::Sin(K * PI) + 1.5f * FMath::Sin(T * 2)); const float Fly = K > 0 && K < 1 ? 1 : 0; Lean = FRotator(0, FMath::Lerp(28.f, 28.f + (float)FMath::FindDeltaAngleDegrees(28., W.Rotator().Yaw + 180), K), Fly * 26 * FMath::Sin(T * 17) + (Phase == Ride ? 7 * FMath::Sin(T * 6) : 3 * FMath::Sin(T * 1.3f))); if (Phase == Ride) Lean.Yaw = W.Rotator().Yaw + 180 * (1 - Soft(.5f, 1.6f, RideTime)); }
	if (Done())
	{
		const float D = FMath::Max(0.f, DoneTime - 1.1f), F = Soft(0, 2.4f, D), B = D * .95f + 2.6f; const FVector Ring(600 + 100 * FMath::Cos(B), 60 + 120 * FMath::Sin(B), 330 + 20 * FMath::Sin(B * 2)); const FVector Old = BirdAt; To = FMath::Lerp(Rim, Ring, F) + FVector(0, -95 * FMath::Sin(FMath::Sqrt(F) * PI), 40 * FMath::Sin(F * PI));
		if (D > 0) { const FVector V = To - Old; Lean = FRotator(0, V.Size2D() < .05f ? Lean.Yaw : V.Rotation().Yaw, 24 * FMath::Sin(T * 12)); }
	}
	BirdAt = To; A->SetActorLocationAndRotation(BirdAt, Lean);
}

void ATrainMission::Tick(float Dt)
{
	Super::Tick(Dt); if (!Ready || !Out || !Who[0] || !Who[1]) return; if (Painting) { Place(Dt); Birds(Dt); Ribbons(Dt); return; }
	if (Bot && Open) Pictures(Slow || Solo() ? 130 : 95);
	if (Done())
	{
		const float Was = DoneTime; DoneTime += Dt;
		if (Was < .5f && DoneTime >= .5f) { for (int i = 0; i < 2; i++) R[i].Kind = 0; Turn(true, WindowEye, WindowTo, AHeroGame::Together ? 82 : 74, 1.2f); FPostProcessSettings& P = Show->GetCameraComponent()->PostProcessSettings; P.bOverride_DepthOfFieldFocalDistance = true; P.DepthOfFieldFocalDistance = 470; }
		if (Show && DoneTime < 8.4f) Show->AddActorWorldOffset(FVector(3, -3, 3) * Dt);
		if (Was < 1.4f && DoneTime >= 1.4f) Sound(TEXT("card_shuffle"), BirdAt, .5f); if (Was < 7.6f && DoneTime >= 7.6f) Dark(0, 1, .4f);
		if (Was < 8.05f && DoneTime >= 8.05f)
		{	// back on the desk, beside the train
			for (int i = 0; i < 2; i++) { AHero* H = Who[i]; H->Riding = H->Leaps = false; H->SetActorEnableCollision(true); H->GetCharacterMovement()->SetMovementMode(MOVE_Walking); const FVector P(i ? 235 : 330, i ? 125 : 118, H->GetSimpleCollisionHalfHeight() + 3); H->TeleportTo(P, FRotator(0, i ? 20 : 40, 0)); if (H->Controller) H->Controller->SetControlRotation(FRotator(-6, 20, 0)); }
			Turn(false, FVector::ZeroVector, FVector::ZeroVector, 60, 0); Dark(1, 0, .7f);
		}
	}
	Winding(Dt); Rolling(Dt); Riders(Dt); Place(Dt); Ribbons(Dt); if (Open) Views(Dt); Night(Dt); Birds(Dt); Shove = 0;
	for (int i = 0; i < 12; i++) if (AActor* A = Part.FindRef(*FString::Printf(TEXT("m_scrap%d"), i)))
	{	// small paper from the chimney, as long as it rides
		const bool Now = Phase == Ride && RideTime > .5f; if (A->IsHidden() == Now) A->SetActorHiddenInGame(!Now); if (!Now) continue; const float K = FMath::Frac(RideTime * .55f + i * .1f); const FVector P = At(S + 50 - 118 * K / .55f * FMath::Min(1.f, Speed / 100));
		A->SetActorLocationAndRotation(P + FVector(0, 0, 152 + 95 * K) + FVector(8 * FMath::Sin(i * 2.4f + K * 5), 16 * FMath::Sin(i * 1.7f + K * 6), 0), FRotator(Clock * 160 + i * 50, Clock * 210 + i * 90, 0)); A->SetActorScale3D(FVector(FMath::Max(.01f, .9f * FMath::Min(1.f, FMath::Min(K * 8, (1 - K) * 3)))));
	}
}

void ATrainMission::Drive(AHero* H, bool& Up, bool& Act)
{
	const int i = H->Bear ? 1 : 0; const FVector P = H->GetActorLocation(); const float Dt = GetWorld()->GetDeltaSeconds(); if (Clock < 1.5f || Done()) return; BotTime += Dt;
	if (FMath::Fmod(Clock, 2.f) < Dt) UE_LOG(LogTemp, Display, TEXT("TRAIN %.0f %s %s holds %d wind %.1f on %.2f s %.0f speed %.0f full %.2f fps %.0f"), Clock, i ? TEXT("bear") : TEXT("fox"), *P.ToCompactString(), H->Held, Wind, On, S, Speed, Full, 1 / FMath::Max(Dt, .001f));
	if (Phase >= Hop) { Act = Phase == Ride && FMath::Fmod(RideTime + i, 4.f) > 3.6f; return; }
	const float Before = Clock - Dt; if (Slow && !Solo() && ((!i && Before < 5 && Clock >= 5) || (i && Before < 9 && Clock >= 9))) { H->SetActorLocation(FVector(0, 0, -400)); return; }      // both fall from the desk once
	auto Go = [&](FVector W) { const FVector D = (W - P) * FVector(1, 1, 0); if (D.Size() > 10) H->AddMovementInput(D.GetSafeNormal(), FMath::Min(1.f, D.Size() / 45)); return D.Size(); };
	auto Press = [&](bool Hold) { Act = Solo() ? (H->Held >= 0) != Hold && FMath::Fmod(Clock, .5f) < .12f : Hold; };      // one player presses once to take and once to let go
	auto Other = [&](float After) { if (Solo() && BotTime > After) { BotTime = 0; Swap = true; } };
	auto Round = [&](FVector W)
	{	// not through the train or the bear: behind them, on the side where she is
		const FTransform C = Car(true); const FVector A = C.InverseTransformPosition(P), B = C.InverseTransformPosition(W); const float Tail = Who[1]->Held == Train && Phase == Along ? -245 : -150; const bool Cross = A.Y * B.Y < 0 && (A.X > Tail || B.X > Tail) && FMath::Min(A.X, B.X) < 340;
		if (Cross && A.X > Tail + 15) { if (FMath::Abs(A.Y) < 95) return Go(C.TransformPosition(FVector(A.X, FMath::Sign(A.Y) * 120, 0))); return Go(C.TransformPosition(FVector(Tail - 10, A.Y, 0))); }
		if (Cross) return Go(C.TransformPosition(FVector(Tail - 10, B.Y, 0))); return Go(W);
	};
	if (i)
	{	// the bear: the train, then its key
		const int Want = Phase == Chain ? Big : Train;
		if (H->Held < 0) { if (Phase == Off) { const FVector T = Stand(Train, H); if (P.X < 60) Go(FVector(80, -42, 0)); else Go(T); } else Round(Stand(Want, H)); Press(Near(H) == Want && FVector::Dist2D(P, Stand(Want, H)) < 60); if (Solo()) BotTime = 0; return; }
		Press(true); if (Slow && !Tried[1] && Phase == Along && Wind <= 0 && Shove <= 0) { Tried[1] = true; }
		if (Phase == Along) { Push(Train, Car(true).GetRotation().GetForwardVector()); if (Wind <= 0 || Asked) Other(1.f); else BotTime = 0; } else if (Phase == Chain) { if (!Winds) Other(.8f); } else if (Wind <= 0) Other(1.f); else BotTime = 0;
		return;
	}
	if (H->Held >= Ribbon) { Press(true); const FRibbon& Q = Rib[H->Held - Ribbon]; const FVector C = At(Q.S), D = (At(Q.S + 5) - At(Q.S - 5)).GetSafeNormal2D(); Go(C + FVector(-D.Y, D.X, 0) * 330); return; }
	const bool Lazy = Slow && !Solo() && ((!Tried[2] && Phase == Along && Rib[1].Tied) || (Phase == Off && Clock < 16)); if (Lazy) { if (Phase == Along && Wind <= 0 && (StepTime[0] += Dt) > 4) Tried[2] = true; Go(FVector(Phase == Along ? 60 : 240, Phase == Along ? 20 : -250, 0)); return; }      // she lets him wait, and once he runs down
	const bool Needs = Phase == Chain || Wind < (H->Held == Spring ? Strong * .98f : Phase == Off ? 6.f : Phase == Along && (!Looked[Along][0] || (LookTime > 0 && H->Held != Spring)) && !Rib[0].Tied + !Rib[1].Tied == 0 ? .01f : 2.4f); const FRibbon* Rb = Phase == Along ? (!Rib[0].Tied ? &Rib[0] : !Rib[1].Tied ? &Rib[1] : nullptr) : nullptr;
	if (Slow && Phase == Chain && !Tried[3] && H->Held == Spring && Wind > 7) { Tried[3] = true; Press(false); return; }
	if (Needs) { if (H->Held < 0) { const FVector T = Stand(Spring, H); Round(T); Press(FVector::Dist2D(P, T) < 40 && Near(H) == Spring); if (Solo() && Near(H) != Spring) BotTime = 0; } else { Press(true); if (Phase == Chain) Other(.8f); } return; }
	if (H->Held == Spring) { Press(false); if (Solo()) BotTime = 0; return; }
	if (Rb && !(Solo() && Wind < 1)) { Round(Rb->J[0]); Press(Near(H) >= Ribbon); if (Solo()) BotTime = 0; return; }
	if (Phase == Along && !Solo()) { const FVector T = Stand(Spring, H); Round(T + Who[1]->GetActorRotation().RotateVector(FVector(-30, -25, 0))); } else Other(.5f);
}
