#include "Hero.h"
#include "HeroAnim.h"
#include "Mission.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

AHero::AHero()
{
	PrimaryActorTick.bCanEverTick = true;
	GetCapsuleComponent()->InitCapsuleSize(20, 48);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);      // a friend walking behind does not push the camera
	bUseControllerRotationYaw = false;
	UCharacterMovementComponent* M = GetCharacterMovement();
	M->bOrientRotationToMovement = true; M->RotationRate = FRotator(0, 720, 0);
	M->MaxWalkSpeed = 270; M->MaxAcceleration = 1500; M->BrakingDecelerationWalking = 1400; M->GroundFriction = 7;
	M->GravityScale = 1.35f; M->JumpZVelocity = 520; M->AirControl = .55f; M->MaxStepHeight = 16; M->SetWalkableFloorAngle(50);
	M->bRunPhysicsWithNoController = true;                              // the hero nobody plays still stands on the ground
	JumpMaxHoldTime = .16f;
	GetMesh()->SetRelativeLocationAndRotation(FVector(-21, 0, -2.2f), FRotator(0, -90, 0));
	GetMesh()->SetAnimInstanceClass(UHeroAnim::StaticClass());
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	GetMesh()->SetLightingChannels(true, false, true);                  // the third is a soft light only the heroes get (import.py)
	Arm = CreateDefaultSubobject<USpringArmComponent>("Arm"); Arm->SetupAttachment(RootComponent);
	Arm->TargetArmLength = 330; Arm->SocketOffset = FVector(0, 0, 25); Arm->bUsePawnControlRotation = true; Arm->bEnableCameraLag = true; Arm->CameraLagSpeed = 9; Arm->ProbeSize = 14;
	Eye = CreateDefaultSubobject<UCameraComponent>("Eye"); Eye->SetupAttachment(Arm); Eye->SetFieldOfView(62);
}

UHeroAnim* AHero::Anim() const { return Cast<UHeroAnim>(GetMesh()->GetAnimInstance()); }

void AHero::BeginPlay()
{
	Super::BeginPlay();
	Start = GetActorLocation(); Demo = FParse::Param(FCommandLine::Get(), TEXT("herodemo"));
	if (Bear)
	{	// big and heavy: slower to start, to turn and to stop, and a lower jump
		GetCapsuleComponent()->SetCapsuleSize(44, 88);
		GetMesh()->SetRelativeScale3D(FVector(1.75f)); GetMesh()->SetRelativeLocation(FVector(0, 0, -2.4f));
		UCharacterMovementComponent* M = GetCharacterMovement();
		Fast = 205; Calm = 60; M->MaxAcceleration = 750; M->BrakingDecelerationWalking = 800; M->GroundFriction = 5; M->RotationRate.Yaw = 400;
		M->JumpZVelocity = 470; M->GravityScale = 1.6f; M->AirControl = .4f; M->MaxStepHeight = 24;
		Arm->TargetArmLength = 470; Arm->SocketOffset = FVector(0, 0, 45); Arm->CameraLagSpeed = 6;
	}
	if (USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, Bear ? TEXT("/Game/Bear/Bear.Bear") : TEXT("/Game/Fox/Fox.Fox"))) GetMesh()->SetSkeletalMeshAsset(Body);
	else UE_LOG(LogTemp, Error, TEXT("HERO body missing"));
	if (UHeroAnim* A = Anim()) { A->SetClips(Bear ? TEXT("/Game/Bear/Anim") : TEXT("/Game/Fox/Anim")); if (Bear) { A->WalkPace = 44; A->RunPace = 105; } A->Tin = Bear;
		const TArray<FName> Slots = GetMesh()->GetMaterialSlotNames(); for (int i = 0; i < Slots.Num(); i++) if (Slots[i].ToString().StartsWith(TEXT("eye"))) A->Eyes.Add(GetMesh()->CreateDynamicMaterialInstance(i)); if (A->Eyes.IsEmpty()) UE_LOG(LogTemp, Warning, TEXT("HERO eyes missing")); }
	if (Controller) Controller->SetControlRotation(FRotator(-12, GetActorRotation().Yaw + (Demo ? 150 : 0), 0));
}

void AHero::Read(float Dt, FVector2D& Go, FVector2D& Look, bool& Up, bool& Slow, bool& Hello, bool& Swap, float& Turn)
{
	const APlayerController* P = Cast<APlayerController>(Controller);
	const APlayerController* One = GetWorld()->GetFirstPlayerController();      // the keyboard always speaks to player 1's side
	if (!P || !One || !P->GetLocalPlayer()) return;
	const bool Second = P != One, Both = AHeroGame::Together;
	if (Second && !Both) return;
	auto Key = [&](FKey A) { return One->IsInputKeyDown(A); };
	auto Pair = [&](FKey A, FKey B) { return (!Second && Key(A)) || ((Second || !Both) && Key(B)); };      // alone, one player may use both halves
	Go.Y = Pair(EKeys::W, EKeys::Up) - Pair(EKeys::S, EKeys::Down); Go.X = Pair(EKeys::D, EKeys::Right) - Pair(EKeys::A, EKeys::Left);
	if (Go.SizeSquared() > 1) Go.Normalize();
	Up = Pair(EKeys::SpaceBar, EKeys::Enter); Slow = Pair(EKeys::LeftShift, EKeys::RightShift); Hello = Pair(EKeys::E, EKeys::RightControl); Swap = !Second && Key(EKeys::Tab);
	if (!Second) { float MX = 0, MY = 0; One->GetInputMouseDelta(MX, MY); Look = FVector2D(MX, MY) * 2.2f; }
	else Turn = Go.X * 75;                                              // no mouse here: the camera turns with the hero

	// one gamepad belongs to player 2; when a second one is touched, each player has their own
	static bool TwoPads = false;
	const APlayerController* Two = Second ? P : (Friend ? Cast<APlayerController>(Friend->Controller) : nullptr);
	if (Two && Two != One && (Two->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom) || FMath::Abs(Two->GetInputAnalogKeyState(EKeys::Gamepad_LeftX)) > .3f || FMath::Abs(Two->GetInputAnalogKeyState(EKeys::Gamepad_LeftY)) > .3f)) TwoPads = true;
	const APlayerController* Pad = !Both ? One : TwoPads ? P : Second ? One : nullptr;
	if (!Pad) return;
	const FVector2D L(Pad->GetInputAnalogKeyState(EKeys::Gamepad_LeftX), Pad->GetInputAnalogKeyState(EKeys::Gamepad_LeftY)), R(Pad->GetInputAnalogKeyState(EKeys::Gamepad_RightX), Pad->GetInputAnalogKeyState(EKeys::Gamepad_RightY));
	if (L.Size() > .2f) { Go = L; if (Second) Turn = L.X * 40; }
	if (R.Size() > .15f) { Look += R * Dt * 150; Turn = 0; }
	Up |= Pad->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom); Slow |= Pad->IsInputKeyDown(EKeys::Gamepad_LeftShoulder); Hello |= Pad->IsInputKeyDown(EKeys::Gamepad_FaceButton_Top); Swap |= Pad->IsInputKeyDown(EKeys::Gamepad_Special_Left);
}

void AHero::Change()
{	// each player takes the other hero and keeps the way they were looking
	AController *Mine = Controller, *Other = Friend->Controller;
	const FRotator A = Mine->GetControlRotation(), B = Other ? Other->GetControlRotation() : A;
	StopJumping(); Friend->StopJumping(); WasSwap = Friend->WasSwap = true; Friend->Clock = Clock;
	Mine->UnPossess(); if (Other) Other->UnPossess();
	Mine->Possess(Friend); Mine->SetControlRotation(A);
	if (Other) { Other->Possess(this); Other->SetControlRotation(B); }
	if (AHeroGame* G = GetWorld()->GetAuthGameMode<AHeroGame>()) G->ShowKeys();
}

void AHero::Tick(float Dt)
{
	Super::Tick(Dt); Clock += Dt; Pressed += Dt;
	FVector2D Go(0, 0), Look(0, 0); bool Up = false, Slow = false, Hello = false, Swap = false; float Turn = 0; const bool First = Controller && Controller == GetWorld()->GetFirstPlayerController();
	AMission* M = AMission::Get(this);
	if (!Demo) Read(Dt, Go, Look, Up, Slow, Hello, Swap, Turn);
	else if (M && M->Bot) { if (Controller || !M->Solo()) M->Drive(this, Up, Hello); Swap = M->Swap && Controller; M->Swap &= !Swap; if (Controller) { FRotator R = Controller->GetControlRotation(), V = GetVelocity().Rotation(); if (GetVelocity().Size2D() > 60) R.Yaw = FMath::FInterpTo(R.Yaw, R.Yaw + FMath::FindDeltaAngleDegrees(R.Yaw, V.Yaw), Dt, 1.8f); if (M->DoneTime > .5f && Bear) R = FMath::RInterpTo(R, FRotator(8, -115, 0), Dt, 2); Controller->SetControlRotation(R); } }
	else if (Controller && (First || AHeroGame::Together))
	{	// plays by itself and takes pictures, to check the game without hands: -herodemo
		const float T = Clock - 3;
		struct FStep { FVector2D To; bool Hop, Slow; };
		static const FStep Alone[] = { {{130, 100}, false, true}, {{-10, -40}, false, false}, {{15, -300}, false, false}, {{125, -330}, true, false}, {{330, -330}, true, false}, {{120, -60}, false, false}, {{-60, 170}, false, false} };
		static const FStep Pair[] = { {{330, 60}, false, true}, {{360, -60}, false, false}, {{200, 80}, true, false}, {{60, 150}, false, false}, {{200, 150}, false, false}, {{330, 60}, true, false}, {{200, 150}, false, false} };
		const FStep* Way = Bear && AHeroGame::Together ? Pair : Alone; const int Steps = UE_ARRAY_COUNT(Alone); static_assert(UE_ARRAY_COUNT(Alone) == UE_ARRAY_COUNT(Pair));
		Hello = T > .3f && T < .5f; FVector D(0, 0, 0);
		if (T > 2.6f && Leg < Steps)
		{
			const FStep& W = Way[Leg]; D = FVector(W.To, 0) - GetActorLocation() * FVector(1, 1, 0); Slow = W.Slow; LegTime += Dt;
			Up = W.Hop && LegTime < .2f; if (D.Size() < 22 || LegTime > 5) { UE_LOG(LogTemp, Display, TEXT("HERO %s %.1f leg %d ends at %s"), Bear ? TEXT("bear") : TEXT("fox"), T, Leg, *GetActorLocation().ToCompactString()); Leg++; LegTime = 0; }
			AddMovementInput(D.GetSafeNormal());
		}
		if (T > 2.4f && Controller) { FRotator R = Controller->GetControlRotation(); R.Yaw = FMath::FInterpTo(FRotator::NormalizeAxis(R.Yaw), T < 5 ? 40.f : -12.f, Dt, 1.6f); Controller->SetControlRotation(R); }
		if (First && T > 0 && T > Shot * .4f && Shot < 40) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("demo/%02d.png"), Shot++), true, false);
		if (First && (T > 16.2f || (Leg == Steps && (!AHeroGame::Together || !Friend || Friend->Leg == Steps)))) FGenericPlatformMisc::RequestExit(false);
	}
	static const bool Tell = FParse::Param(FCommandLine::Get(), TEXT("herolog"));      // -herolog writes where she is, to check real keys
	if (Tell && Controller && FMath::Fmod(Clock, .5f) < Dt) UE_LOG(LogTemp, Display, TEXT("HERO %s %.1f at %s speed %.0f air %d go %.1f %.1f pictures a second %.0f"), Bear ? TEXT("bear") : TEXT("fox"), Clock, *GetActorLocation().ToCompactString(), GetVelocity().Size2D(), GetCharacterMovement()->IsFalling(), Go.X, Go.Y, 1 / FMath::Max(Dt, .001f));
	Steer = Go; Glance = Look + FVector2D(Turn != 0 && Go.X != 0 && Riding ? 1 : 0, 0); if (Riding) { Go = FVector2D(0, 0); Up = false; }
	const int Can = M ? M->Near(this, Held >= 0 ? 40 : 0) : -1;
	if (Held >= 0) { if (Can != Held || (AHeroGame::Together ? !Hello : Hello && !WasHello)) { UE_LOG(LogTemp, Display, TEXT("MISSION %s lets go of %d"), Bear ? TEXT("bear") : TEXT("fox"), Held); Held = -1; } }
	else if (Can >= 0 && Hello && (AHeroGame::Together || !WasHello) && !GetCharacterMovement()->IsFalling()) { Held = Can; UE_LOG(LogTemp, Display, TEXT("MISSION %s holds %d"), Bear ? TEXT("bear") : TEXT("fox"), Can); }
	if (Held >= 0 && !M->Free(Held))
	{	// stands still by the handle and looks at it
		if (!(Demo && M->Bot)) { const FRotationMatrix Face(FRotator(0, GetControlRotation().Yaw, 0)); M->Push(Held, Face.GetUnitAxis(EAxis::X) * Go.Y + Face.GetUnitAxis(EAxis::Y) * Go.X); }
		Go = FVector2D(0, 0); Up = false; const FVector To = M->Stand(Held, this); SetActorLocation(FMath::VInterpTo(GetActorLocation(), To, Dt, M->Rolls(Held) > 1 ? 16 : 7), true);
		SetActorRotation(FRotator(0, FMath::FixedTurn(GetActorRotation().Yaw, M->Look(Held, this), 400 * Dt), 0));
	}
	if (Held >= 0 && Controller && M->Behind(Held)) { FRotator R = Controller->GetControlRotation(); R.Yaw += FMath::FindDeltaAngleDegrees(R.Yaw, M->Look(Held, this)) * FMath::Min(1.f, Dt * 2.2f); Controller->SetControlRotation(R); Turn = 0; }
	if (UHeroAnim* A = Anim())
	{	// the friend, then the next thing to do; and both are glad when something is done
		A->Sights.Reset(); if (Friend) A->Sights.Add(Friend->GetActorLocation() + FVector(0, 0, Bear ? 25 : 62)); FVector Aim(0, 0, 0); if (Friend && M && (M->Next(this, Aim) ? !M->Done() : M->Done() && !Aim.IsZero())) { if (M->Done()) A->Sights.Reset(); A->Sights.Add(Aim); }
		const int N = M ? M->Count() : 0; if (N > Counted) A->Feel(EFace::Happy, 2.6f); Counted = N;
	}
	Mind(Dt, M);
	if (UHeroAnim* A = Anim())
	{
		const bool Has = Held >= 0 && M && !M->Free(Held); A->Hold = Has || Hang; A->Pushing = Has ? M->Rolls(Held) : 0; if (Has || Hang) A->Hands = Has ? M->Hands(Held) : 0;
		A->Clockwork = Clockwork; A->Sleepy = Clockwork ? 1 - Lively : 0; A->KeyTurn = KeyTurn; A->Riding = Riding; A->Leaps = Leaps; A->Drift = Drift;
	}
	if (Clockwork) { GetCharacterMovement()->JumpZVelocity = FMath::Lerp(350.f, 490.f, Lively); }
	if (Bear) Arm->TargetArmLength = AHeroGame::Together ? 560 : 470;      // half a screen is narrow, and he is wide
	AddControllerYawInput(Look.X); if (Controller) { FRotator R = Controller->GetControlRotation(); R.Yaw += Turn * Dt; R.Pitch = FMath::Clamp(FRotator::NormalizeAxis(R.Pitch) + Look.Y, -65.f, 25.f); Controller->SetControlRotation(R); }
	GetCharacterMovement()->MaxWalkSpeed = (Slow ? Calm : Fast) * (Clockwork ? FMath::Lerp(.40f, 1.12f, Lively) : 1) * (Held >= 0 && M && M->Free(Held) ? .72f : 1);
	const FRotationMatrix Dir(FRotator(0, GetControlRotation().Yaw, 0));
	AddMovementInput(Dir.GetUnitAxis(EAxis::X), Go.Y); AddMovementInput(Dir.GetUnitAxis(EAxis::Y), Go.X);
	if (Up && !WasUp) Pressed = 0;                                      // a jump asked for just before landing still counts
	if (Up && Pressed < .12f && CanJump()) Jump();
	if (!Up) StopJumping();
	if (Hello && !WasHello && (Can < 0 || Riding) && Anim()) Anim()->Wave();
	if (Swap && !WasSwap && Friend && Controller) { Change(); return; }
	if (UHeroAnim* A = Anim()) if (A->Steps != Heard)
	{	// paper on wood for the fox, tin on wood for the bear
		Heard = A->Steps; const float Loud = Slow ? .5f : 1.f;
		if (Bear) { Say(TEXT("bear_tin"), 1, .16f * Loud, .8f); Say(TEXT("step_wood"), 1, .34f * Loud, .82f); } else Say(TEXT("card_place"), 4, .22f * Loud, 1.1f);
	}
	WasSwap = Swap; WasUp = Up; WasHello = Hello; LastFall = GetVelocity().Z;
	if (GetActorLocation().Z < -250) { Held = -1; TeleportTo(Start, GetActorRotation()); GetCharacterMovement()->StopMovementImmediately(); if (!M || !M->Done()) { Wish(Fell ? TEXT("again") : TEXT("fine")); Fell = !Fell; } }
}

void AHero::Cheer() { Held = -1; Hang = false; if (Anim()) { Anim()->Hold = false; Anim()->Wave(); Anim()->Feel(EFace::Happy, 6); } }

bool AHero::Speak(const TCHAR* Line, bool Must)
{
	static const TMap<FName, FString> BearText = { {"here", TEXT("أنا... أنا هنا.")}, {"come", TEXT("هيّا بنا!")}, {"help", TEXT("أحتاج إلى مساعدة...")}, {"heavy", TEXT("إنه ثقيل... لكنني أستطيع.")}, {"careful", TEXT("على مهل... وبحذر.")},
		{"high", TEXT("المكان عالٍ... عالٍ جدًّا.")}, {"scared", TEXT("أنا... خائف قليلًا.")}, {"fine", TEXT("لا بأس... أنا بخير.")}, {"again", TEXT("لا بأس. سنحاول من جديد.")}, {"did_it", TEXT("نجحنا! لقد نجحنا!")}, {"sorry", TEXT("آسف... لم أقصد.")}, {"wait", TEXT("لحظةً... أنا قادم.")} };
	static const TMap<FName, FString> FoxText = { {"come", TEXT("هيّا! من هنا!")}, {"strong", TEXT("يا لهذه القوة!")}, {"got_it", TEXT("وجدتُه! إنه جميل!")}, {"one_more", TEXT("بقي واحد فقط!")}, {"together", TEXT("هيّا معًا! واحد، اثنان، ثلاثة!")}, {"little_one", TEXT("لا بأس يا صغير... نحن هنا.")},
		{"flying", TEXT("أنا أطير! أنا أطير!")}, {"no_fear", TEXT("لا خوف... أنا بخير هنا.")}, {"wait", TEXT("سأنتظر هنا... لا بأس.")}, {"fine", TEXT("أنا بخير... أنا خفيفة كالورق.")}, {"again", TEXT("لا بأس! مرةً أخرى!")}, {"did_it", TEXT("نعم! لقد فعلناها معًا!")} };
	const FName N(Line); const float* Before = Said.Find(N);
	if (Talk > 0 || (Friend && Friend->Talk > 0) || (!Must && (Quiet > 0 || LastLine == N || (Before && Clock - *Before < 60)))) return false;
	USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Voice/%s/%s.%s"), Bear ? TEXT("Bear") : TEXT("Fox"), Line, Line)); const FString* W = (Bear ? BearText : FoxText).Find(N);
	if (!S || !W) { UE_LOG(LogTemp, Warning, TEXT("HERO voice missing: %s"), Line); return false; }
	UGameplayStatics::PlaySoundAtLocation(this, S, GetActorLocation(), .9f); Words = *W; Talk = S->GetDuration() + .3f; Quiet = Bear ? 14 : 9; LastLine = N; Said.Add(N, Clock);
	if (Anim()) Anim()->Talk(S->GetDuration()); UE_LOG(LogTemp, Display, TEXT("VOICE %s %s at %.1f"), Bear ? TEXT("bear") : TEXT("fox"), Line, Clock);
	if (Bear && Friend)
	{	// she answers him
		static const TMap<FName, FString> Answer = { {"heavy", TEXT("strong")}, {"high", TEXT("no_fear")}, {"help", TEXT("come")}, {"did_it", TEXT("did_it")} };
		if (const FString* A = Answer.Find(N)) Friend->Wish(**A);
	}
	return true;
}

void AHero::Mind(float Dt, const AMission* M)
{
	Talk -= Dt; Quiet -= Dt; if (!M || !Friend || Clock < 3) return;
	if (!Want.IsEmpty() && Friend->Talk <= 0 && Talk <= 0) { WantTime -= Dt; if (WantTime <= 0 || Speak(*Want, true)) Want.Empty(); }
	if (SeenMission != M) { if (SeenMission.IsValid()) { if (Bear) Wish(TEXT("come")); } SeenMission = M; Got = M->Count(); SaidDone = M->DoneTime >= 0; }
	if (M->Done()) { if (Bear && !SaidDone && M->DoneTime > 1.2f) SaidDone = Speak(TEXT("did_it"), true); return; }
	HoldTime = Held >= 0 ? HoldTime + Dt : 0; const float Up = Friend ? Friend->GetActorLocation().Z - GetActorLocation().Z : 0, Far = Friend ? FVector::Dist2D(Friend->GetActorLocation(), GetActorLocation()) : 0;
	if (!Bear)
	{
		const int N = M->Count(); if (N > Got) if (const TCHAR* L = M->Line(N)) Wish(L); Got = N;
		const float* Before = Said.Find("together");
		if (Held >= 0 && Friend->Held >= 0 && M->Both()) { if (!Before || Clock - *Before > 30) Wish(TEXT("together")); }
		else if (GetCharacterMovement()->GravityScale == 0) Speak(TEXT("flying"));      // the wind carries her
	}
	else if (HoldTime > .7f && HoldTime < 2 && M->Rolls(Held) < 1) Speak(TEXT("heavy"));
	else if (HoldTime > 12 && Up < 190 && M->Rolls(Held) < 1) Speak(TEXT("help"));                         // he holds and nobody comes
	else if (Held >= 0 && M->Rolls(Held) > 60) Speak(TEXT("careful"));
	else if (Up > 190) Speak(TEXT("high"));                              // she is far above him
	Lonely = GetVelocity().Size2D() < 5 && Held < 0 && Far > 350 ? Lonely + Dt : 0; if (Lonely > 15 && Speak(Bear ? TEXT("here") : TEXT("wait"))) Lonely = 0;
}

void AHero::Say(const TCHAR* Name, int Takes, float Loud, float Pitch)
{
	const FString N = Takes > 1 ? FString::Printf(TEXT("%s_%02d"), Name, FMath::RandRange(1, Takes)) : FString(Name);
	if (USoundBase* S = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("/Game/Sounds/%s.%s"), *N, *N))) UGameplayStatics::PlaySoundAtLocation(this, S, GetActorLocation(), Loud * FMath::FRandRange(.85f, 1.f), Pitch * FMath::FRandRange(.93f, 1.07f));
	else UE_LOG(LogTemp, Warning, TEXT("HERO sound missing: %s"), *N);
}

void AHero::OnJumped_Implementation()
{
	Super::OnJumped_Implementation(); if (Anim()) Anim()->Jumped();
	if (Bear) Say(TEXT("metal_click"), 1, .35f, .85f); else Say(TEXT("card_fan"), 2, .4f, 1.1f);
}

void AHero::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit); const float Hard = FMath::Clamp(-LastFall / 600, 0.f, 1.f); if (Anim()) Anim()->Landed(Hard);
	if (Clock < .6f) return;                                            // the first small drop when the game opens is not a jump
	if (Bear) { Say(TEXT("metal_pot"), 3, .22f + .25f * Hard, .8f); Say(TEXT("step_wood"), 1, .6f, .75f); } else Say(TEXT("card_shove"), 4, .25f + .3f * Hard, 1.05f);
}
