#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "Hero.generated.h"

/** A hero a player moves. Player 1: WASD, mouse, Space, left Shift to walk, E to hold, or to wave. Player 2: arrows, Enter, right Shift, right Ctrl.
 *  Tab: the players change heroes. A gamepad is player 2; with two gamepads each player has one. */
UCLASS()
class AHero : public ACharacter
{
	GENERATED_BODY()
public:
	AHero();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void OnJumped_Implementation() override;
	/** The heavy tin bear instead of the light paper fox. Set before he begins. */
	bool Bear = false;
	UPROPERTY() TObjectPtr<AHero> Friend;
	/** What this hero holds in the mission (AMission), or -1. Two players keep the button down; one player presses it once and may go to the other hero. */
	int Held = -1;
	/** The mission lets this hero hang in the air by his hands. */
	bool Hang = false;
	/** Where the hero comes back after a fall. */
	FVector Start;
	/** Fourth mission: he runs by his spring. How lively he is (0 to 1), and how far his key has turned. */
	bool Clockwork = false; float Lively = 1, KeyTurn = 0;
	/** On the train: the mission carries this hero, Leaps while still in the air, Drift is the way of the train. Steer and Glance: what the player asks for. */
	bool Riding = false, Leaps = false; FVector Drift = FVector::ZeroVector; FVector2D Steer = FVector2D::ZeroVector, Glance = FVector2D::ZeroVector;
	/** A wave of joy, when something is done together. */
	void Cheer();
	/** One voice line (assets/voice, /Game/Voice). After a line a hero stays quiet for a while, the shy bear longer, and never says the same one twice in a row. They never talk over each other. Must: a big moment, only a voice that is speaking holds it back. */
	bool Speak(const TCHAR* Line, bool Must = false);
	/** A wish is said as soon as the friend is silent, or forgotten. */
	void Wish(const TCHAR* Line) { Want = Line; WantTime = 2.5f; }
	/** The words this hero says now, for the screen; empty when he is quiet. */
	FString Saying() const { return Talk > 0 ? Words : FString(); }
protected:
	void Read(float Dt, FVector2D& Go, FVector2D& Look, bool& Up, bool& Slow, bool& Hello, bool& Swap, float& Turn);
	void Change();
	/** Plays one of the takes of a sound (/Game/Sounds/Name_01 ...), each time a little different. One take: the name alone. */
	void Say(const TCHAR* Name, int Takes, float Loud, float Pitch = 1);
	/** Decides when this hero has something to say. */
	FString Want; float WantTime = 0; int Got = 0; bool Fell = false;
	void Mind(float Dt, const class AMission* M);
	FString Words; FName LastLine; float Talk = 0, Quiet = 6, HoldTime = 0, Lonely = 0; bool SaidDone = false; TWeakObjectPtr<const class AMission> SeenMission; TMap<FName, float> Said;
	int Heard = 0, Counted = 0;
	class UHeroAnim* Anim() const;
	UPROPERTY() TObjectPtr<class USpringArmComponent> Arm;
	UPROPERTY() TObjectPtr<class UCameraComponent> Eye;
	bool WasUp = false, WasHello = false, WasSwap = false, Demo = false; float Fast = 270, Calm = 75;
	float Clock = 0, LastFall = 0, Pressed = 9; int Shot = 0, Leg = 0; float LegTime = 0;
};

UCLASS()
class AHeroGame : public AGameModeBase
{
	GENERATED_BODY()
public:
	AHeroGame();
	virtual void RestartPlayer(AController* Player) override;
	virtual void StartPlay() override;
	virtual void Tick(float Dt) override;
	/** Two players on a split screen, or one player on the whole screen. Keys 2 and 1. */
	static bool Together;
	void SetTogether(bool Two);
	/** The mission that is played now, and all of them in their order. F2 goes to the second one, F3 to the third, F4 to the fourth. */
	UPROPERTY() TObjectPtr<class AMission> Mission; UPROPERTY() TObjectPtr<class ALampMission> Lamp; UPROPERTY() TObjectPtr<class ABirdMission> Bird; UPROPERTY() TObjectPtr<class ALanternMission> Lanterns; UPROPERTY() TObjectPtr<class ATrainMission> Train; void Second(); void Third(); void Fourth(); void Lay();
	/** The keys of each player, for some seconds. F1 shows them again. */
	void ShowKeys();
private:
	TArray<TSharedPtr<class SWidget>> Cards; float CardTime = 0;
	/** What always moves a little: smoke, birds round the clock tower, paper birds on their threads. The map marks them with tags. */
	void Life(); struct FLiving { TWeakObjectPtr<AActor> Who; FVector Home; float Phase; int Kind; }; TArray<FLiving> Living; bool Awake = false; float Away = 0;
	/** -still=x,y,z,pitch,yaw,angle;...  takes pictures from these places (game/Saved/demo/still_0.png ...) and closes. */
	void Stills(); TArray<FString> Views; UPROPERTY() TObjectPtr<class ACameraActor> Tripod; int View = -1; float StillTime = 0;
};
