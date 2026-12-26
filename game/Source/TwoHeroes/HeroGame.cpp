// The two players: who plays whom, the split screen, and the card with each player's keys.
#include "Hero.h"
#include "Mission.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "ShaderCompiler.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Fonts/CompositeFont.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

bool AHeroGame::Together = true;

AHeroGame::AHeroGame() { DefaultPawnClass = AHero::StaticClass(); PrimaryActorTick.bCanEverTick = true; }

static void Take(AController* Player, AHero* Who) { Player->Possess(Who); Player->SetControlRotation(FRotator(-12, Who->GetActorRotation().Yaw, 0)); }

void AHeroGame::RestartPlayer(AController* Player)
{	// the fox comes at the start, the bear stands beside the books; player 2 takes the one that is free
	if (!Player) return;
	for (TActorIterator<AHero> H(GetWorld()); H; ++H) if (H->Friend && !H->Controller) { Take(Player, *H); return; }
	Super::RestartPlayer(Player);
	AHero* Fox = Cast<AHero>(Player->GetPawn());
	if (!Fox || Fox->Friend) return;
	const FTransform At(FRotator(0, 170, 0), FVector(230, 150, 92));
	AHero* Bear = GetWorld()->SpawnActorDeferred<AHero>(AHero::StaticClass(), At, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
	Bear->Bear = true; Bear->Friend = Fox; Fox->Friend = Bear; Bear->FinishSpawning(At);
	if (FParse::Param(FCommandLine::Get(), TEXT("bear"))) { Player->UnPossess(); Take(Player, Bear); }
}

void AHeroGame::StartPlay()
{
	Super::StartPlay();
	Lamp = GetWorld()->SpawnActor<ALampMission>(); Bird = GetWorld()->SpawnActor<ABirdMission>(); Lanterns = GetWorld()->SpawnActor<ALanternMission>(); Train = GetWorld()->SpawnActor<ATrainMission>(); Mission = Lamp && Lamp->Ready ? Lamp : nullptr;
	if (!UGameplayStatics::CreatePlayer(this, 1, true)) UE_LOG(LogTemp, Error, TEXT("HERO no second player"));
	SetTogether(!FParse::Param(FCommandLine::Get(), TEXT("one")));
	if (FParse::Param(FCommandLine::Get(), TEXT("two"))) { Lamp->Skip(); Second(); }
	if (FParse::Param(FCommandLine::Get(), TEXT("three"))) Third();
	if (FParse::Param(FCommandLine::Get(), TEXT("four"))) Fourth();
}

void AHeroGame::Second()
{	// the light is back, so the fan has power
	if (!Bird || !Bird->Ready || Mission == Bird) return;
	for (TActorIterator<AHero> H(GetWorld()); H; ++H) H->Held = -1;
	Mission = Bird; Bird->Open = true; ShowKeys();
}

void AHeroGame::Third()
{	// evening comes, and the way home needs light
	if (!Lanterns || !Lanterns->Ready || Mission == Lanterns) return;
	for (TActorIterator<AHero> H(GetWorld()); H; ++H) H->Held = -1;
	if (!Lamp->Done()) Lamp->Skip(); if (!Bird->Done()) Bird->Skip();
	Lanterns->Lay(); Mission = Lanterns; Lanterns->Open = true; ShowKeys();
}

void AHeroGame::Fourth()
{	// the first night, and one bird is too tired to fly
	if (!Train || !Train->Ready || !Lanterns || !Lanterns->Ready || Mission == Train) return;
	for (TActorIterator<AHero> H(GetWorld()); H; ++H) H->Held = -1;
	if (!Lamp->Done()) Lamp->Skip(); if (!Bird->Done()) Bird->Skip(); if (!Lanterns->Done()) Lanterns->Skip();
	Lay(); Mission = Train; Train->Open = true; ShowKeys();
}

void AHeroGame::Lay()
{	// the seesaw goes away, the fan stands in the corner, the long rail comes out
	if (Train->IsOut()) return; Lanterns->Away(); Lanterns->Missing = true; Bird->Park(FVector(205, 470, 5)); Train->Lay();
}

void AHeroGame::SetTogether(bool Two)
{
	Together = Two;
	if (UGameViewportClient* V = GetWorld()->GetGameViewport()) V->SetForceDisableSplitscreen(!Two);
	ShowKeys();
}

void AHeroGame::Tick(float Dt)
{
	Super::Tick(Dt);
	if (const APlayerController* P = GetWorld()->GetFirstPlayerController())
	{
		if (P->WasInputKeyJustPressed(EKeys::One) && Together) SetTogether(false);
		if (P->WasInputKeyJustPressed(EKeys::Two) && !Together) SetTogether(true);
		if (P->WasInputKeyJustPressed(EKeys::F1)) ShowKeys();
		if (P->WasInputKeyJustPressed(EKeys::F2) && Lamp && !Lamp->Done()) { Lamp->Skip(); Second(); }
		if (P->WasInputKeyJustPressed(EKeys::F3) && Lamp && Bird) Third();
		if (Bird && Mission == Bird && Lanterns && Lanterns->Ready) { if (Bird->DoneTime > 2.5f) Lanterns->Lay(); if (Bird->DoneTime > 9 && (!Bird->Bot || Bird->All)) Third(); }      // laid out while both screens look at the window
		if (P->WasInputKeyJustPressed(EKeys::F4) && Lamp && Bird) Fourth();
		if (Lanterns && Mission == Lanterns && Train && Train->Ready && (!Lanterns->Bot || Lanterns->All)) { if (Lanterns->DoneTime > 7.61f) Lay(); if (Lanterns->DoneTime > 9) Fourth(); }      // while the screens are dark
		if (Mission == Train && Train) Lanterns->Gather = FMath::Clamp(Lanterns->Gather + GetWorld()->GetDeltaSeconds() / 6, 0.f, 1.f);
		if (Lamp && Mission == Lamp && Lamp->DoneTime > 7.5f && (!Lamp->Bot || Lamp->All)) Second();
	}
#if WITH_EDITOR
	if (!(GShaderCompilingManager && GShaderCompilingManager->IsCompiling())) StillTime += FMath::Min(Dt, .1f);      // pictures wait until every colour is ready
#else
	StillTime += Dt;
#endif
	Stills(); Life();
	CardTime += Dt;
	for (const TSharedPtr<SWidget>& C : Cards) if (C) C->SetRenderOpacity(FMath::Clamp(11 - CardTime, 0.f, 1.f));
}

void AHeroGame::Life()
{
	static const FName Kinds[] = { "smoke", "bird", "sway" };
	if (!Awake) { Awake = true; for (TActorIterator<AActor> A(GetWorld()); A; ++A) for (int K = 0; K < 3; K++) if (A->Tags.Num() > 1 && A->Tags[0] == Kinds[K]) Living.Add({ *A, A->GetActorLocation(), FCString::Atof(*A->Tags[1].ToString()), K }); }
	const float T = GetWorld()->GetTimeSeconds(); if (Lanterns && Lanterns->IsOut()) Away = FMath::Min(1.f, Away + GetWorld()->GetDeltaSeconds() / 4);
	for (const FLiving& L : Living)
	{
		AActor* A = L.Who.Get(); if (!A) continue;
		if (L.Kind == 0) { const float P = FMath::Frac(T / 14 + L.Phase); A->SetActorLocation(L.Home + FVector(-60 * P, 420 * P * P + 25 * FMath::Sin(P * 9 + L.Home.X), 620 * P)); A->SetActorScale3D(FVector(.35f + 2.4f * P) * FMath::Min(1.f, (1 - P) * 3)); }
		else if (L.Kind == 1)
		{	// each bird has its own circle; it leans into the turn
			const float R = 900 + 700 * FMath::Frac(L.Phase * 3.7f), W = .22f + .1f * FMath::Frac(L.Phase * 5.3f), B = T * W + L.Phase * 6.283f;
			A->SetActorLocationAndRotation(L.Home + FVector(R * FMath::Cos(B), R * FMath::Sin(B), 350 * L.Phase + 90 * FMath::Sin(T * .5f + L.Phase * 20)), FRotator(0, FMath::RadiansToDegrees(B) + 90, 18 * FMath::Sin(T * 7 + L.Phase * 40) - 20));
		}
		else if (Lamp && Lamp->Done())
		{	// the paper birds wake up and fly round the light
			const float D = Lamp->DoneTime, K = FMath::SmoothStep(0.f, 3.f, D), B = D * 1.5f + L.Phase * 6.283f;      // one is always in front of the lamp
			const float W = FMath::Lerp(290.f, 125.f, Away);      // in the third mission they go up over the lamp, out of the way of the cameras
			const FVector To(FMath::Lerp(345.f, 470.f, Away) + W * FMath::Cos(B), FMath::Lerp(-345.f, -400.f, Away) + W * FMath::Sin(B), 235 + 330 * Away + 90 * L.Phase + 25 * FMath::Sin(D * 1.7f + L.Phase * 8));
			A->SetActorLocationAndRotation(FMath::Lerp(L.Home, To, K), FRotator(0, FMath::RadiansToDegrees(B) + 90, -22 * K + 9 * FMath::Sin(T * 9)));
		}
		else A->SetActorRotation(FRotator(3 * FMath::Sin(T * .7f + L.Phase * 9), 200 * L.Phase + 25 * FMath::Sin(T * .23f + L.Phase * 5), 0));
	}
}

void AHeroGame::Stills()
{
	FString All;
	if (View < 0 && Views.IsEmpty()) { if (!FParse::Value(FCommandLine::Get(), TEXT("-still="), All, false)) { View = 99; return; } All.ParseIntoArray(Views, TEXT(";")); StillTime = 0; }
	if (Views.IsEmpty()) return;
	APlayerController* P = GetWorld()->GetFirstPlayerController();
	if (!Tripod)
	{	// the two stand as in the painting
		SetTogether(false); GetWorld()->GetGameViewport()->RemoveAllViewportWidgets(); Tripod = GetWorld()->SpawnActor<ACameraActor>(); Tripod->GetCameraComponent()->SetConstraintAspectRatio(false);
		for (TActorIterator<AHero> H(GetWorld()); H; ++H) H->SetActorLocationAndRotation(H->Bear ? FVector(120, 95, 90) : FVector(70, -75, 50), FRotator(0, H->Bear ? 195 : 150, 0));
	}
	const float Each = 2.5f; const int Now = (int)((StillTime - 2) / Each);
	if (StillTime > 2 && Now != View)
	{
		if (Now >= Views.Num()) { FGenericPlatformMisc::RequestExit(false); return; }
		TArray<FString> N; Views[Now].ParseIntoArray(N, TEXT(",")); View = Now; if (N.Num() < 6) return;
		auto At = [&](int i) { return FCString::Atof(*N[i]); };
		Tripod->SetActorLocationAndRotation(FVector(At(0), At(1), At(2)), FRotator(At(3), At(4), 0)); Tripod->GetCameraComponent()->SetFieldOfView(At(5)); P->SetViewTarget(Tripod);
		if (N.Num() > 6) { FPostProcessSettings& S = Tripod->GetCameraComponent()->PostProcessSettings; S.bOverride_DepthOfFieldFocalDistance = true; S.DepthOfFieldFocalDistance = At(6); }      // a seventh number: what is sharp, in cm
	}
	static int Taken = -1;
	if (View >= 0 && Taken != View && StillTime - 2 > View * Each + Each - .6f) { Taken = View; FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("demo/still_%d.png"), View), false, false); }
}

void AHeroGame::ShowKeys()
{	// colours, letters and seals as in the menu
	UGameViewportClient* V = GetWorld()->GetGameViewport();
	if (!V) return;
	V->RemoveAllViewportWidgets(); Cards.Reset(); CardTime = 0;
	static const TSharedRef<const FCompositeFont> Letters = MakeShared<FStandaloneCompositeFont>(NAME_None, FPaths::ProjectContentDir() / TEXT("Fonts/Marhey.ttf"), EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
	auto Say = [&](const FString& T, int Size, FColor C) { return SNew(STextBlock).Text(FText::FromString(T)).Font(FSlateFontInfo(Letters, Size)).ColorAndOpacity(FLinearColor(C)); };
	static const FSlateRoundedBoxBrush Paper(FLinearColor(FColor(0xF2, 0xDC, 0xAE, 235)), 12.f), Cap(FLinearColor(FColor(0x4D, 0x2C, 0x1C)), 6.f), Red(FLinearColor(FColor(0xB4, 0x41, 0x1F)), 18.f), Teal(FLinearColor(FColor(0x1E, 0x69, 0x73)), 9.f);
	const FColor Ink(0x3B, 0x20, 0x14), Cream(0xF8, 0xEB, 0xCB);
	for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		const APlayerController* P = It->Get(); ULocalPlayer* L = P ? P->GetLocalPlayer() : nullptr; const AHero* H = P ? Cast<AHero>(P->GetPawn()) : nullptr;
		if (!L || !H) continue;
		const bool Second = P != GetWorld()->GetFirstPlayerController();
		if (Second && !Together) continue;
		TSharedRef<SHorizontalBox> Row = SNew(SHorizontalBox);
		auto Add = [&](const TCHAR* Word, const TCHAR* K)               // Arabic reads from the right: the first word goes last in the row
		{
			Row->InsertSlot(0).AutoWidth().VAlign(VAlign_Center).Padding(9, 0)[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBorder).BorderImage(&Cap).Padding(FMargin(8, 1))[Say(K, 16, Cream)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0, 0, 0)[Say(Word, 18, Ink)]];
		};
		Row->InsertSlot(0).AutoWidth().VAlign(VAlign_Center).Padding(9, 0, 4, 0)[SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 8, 0)[Say(H->Bear ? TEXT("الدب") : TEXT("الثعلبة"), 22, Ink)]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(SBox).WidthOverride(36).HeightOverride(36)[SNew(SBorder).BorderImage(Second ? &Teal : &Red).HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)[Say(Second ? TEXT("٢") : TEXT("١"), 17, Cream)]]]];
		Add(TEXT("تحرّك"), Second ? TEXT("الأسهم") : TEXT("W A S D")); Add(TEXT("اقفز"), Second ? TEXT("Enter") : TEXT("Space")); Add(TEXT("أمسك"), Second ? TEXT("Ctrl") : TEXT("E"));
		if (!Together) Add(TEXT("بدّل البطل"), TEXT("Tab"));
		TSharedRef<SWidget> Card = SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 26).Visibility(EVisibility::HitTestInvisible)[SNew(SBorder).BorderImage(&Paper).Padding(FMargin(10, 8))[Row]];
		V->AddViewportWidgetForPlayer(L, Card, 10); Cards.Add(Card);
		const AMission* M = Mission; if (!M) continue;
		// the goal at the top, and what the hands can do here
		const FSlateFontInfo Big(Letters, 19), Small(Letters, 21); TWeakObjectPtr<const APlayerController> Who = P; TWeakObjectPtr<const AMission> Mi = M; const FString K = Second ? TEXT("Ctrl") : TEXT("E");
		auto Hands = [Who, Mi]() { const AHero* Me = Who.IsValid() ? Cast<AHero>(Who->GetPawn()) : nullptr; return Me && Mi.IsValid() ? Mi->Word(Me) : FString(); };
		V->AddViewportWidgetForPlayer(L, SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 22, 0, 0).Visibility(EVisibility::HitTestInvisible)
			[SNew(SBorder).BorderImage(&Paper).Padding(FMargin(16, 7)).Visibility_Lambda([Mi]() { return Mi.IsValid() && Mi->DoneTime < 9 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
				[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)[SNew(SBorder).BorderImage(&Cap).Padding(FMargin(9, 1))[SNew(STextBlock).Font(Big).ColorAndOpacity(FLinearColor(Cream)).Text_Lambda([Mi]() { static const TCHAR* N[] = { TEXT("٠"), TEXT("١"), TEXT("٢"), TEXT("٣") }; return FText::FromString(Mi.IsValid() ? FString(N[Mi->Count()]) + TEXT(" من ") + N[Mi->Total()] : FString()); })]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Font(Big).ColorAndOpacity(FLinearColor(Ink)).Text_Lambda([Mi]() { return FText::FromString(Mi.IsValid() ? Mi->Goal() : FString()); })]]], 9);
		V->AddViewportWidgetForPlayer(L, SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0, 0, 0, 96).Visibility(EVisibility::HitTestInvisible)
			[SNew(SBorder).BorderImage(&Paper).Padding(FMargin(14, 7)).Visibility_Lambda([Hands]() { return Hands().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				[SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 10, 0)[SNew(SBorder).BorderImage(&Cap).Padding(FMargin(10, 1))[Say(K, 19, Cream)]]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[SNew(STextBlock).Font(Small).ColorAndOpacity(FLinearColor(Ink)).Text_Lambda([Hands]() { return FText::FromString(Hands()); })]]], 11);
		// what they say, under the goal on both screens
		TWeakObjectPtr<const AHero> Voice = H; auto Spoken = [Voice]() { const AHero* S = Voice.Get(); if (S && S->Saying().IsEmpty()) S = S->Friend; return S && !S->Saying().IsEmpty() ? (S->Bear ? TEXT("الدب: ") : TEXT("الثعلبة: ")) + S->Saying() : FString(); };
		V->AddViewportWidgetForPlayer(L, SNew(SBox).HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0, 78, 0, 0).Visibility(EVisibility::HitTestInvisible)
			[SNew(SBorder).BorderImage(&Cap).Padding(FMargin(16, 6)).Visibility_Lambda([Spoken]() { return Spoken().IsEmpty() ? EVisibility::Collapsed : EVisibility::HitTestInvisible; })
				[SNew(STextBlock).Font(Small).ColorAndOpacity(FLinearColor(Cream)).Text_Lambda([Spoken]() { return FText::FromString(Spoken()); })]], 12);
	}
}
