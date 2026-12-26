#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Mission.generated.h"

/** What every mission has: things to hold, a goal, a paper arrow over the next thing, a look at what was done, and a test player.
 *  The map (tools/game/import.py) puts the pieces and marks them with tags that start with m_. */
UCLASS(Abstract)
class AMission : public AActor
{
	GENERATED_BODY()
public:
	AMission();
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	/** The mission that is played now. */
	static AMission* Get(const UObject* Where);
	/** What this hero could hold from here, or -1. */
	virtual int Near(const class AHero* H, float More = 0) const { return -1; }
	/** Where a holder stands, and the way they look. */
	virtual FVector Stand(int Hold, const AHero* H) const { return FVector::ZeroVector; } virtual float Look(int Hold, const AHero* H) const { return 0; }
	/** A thing that rolls while it is held: the way the holder pushes, 0 to 1 long. */
	virtual void Push(int Hold, FVector Way) {} virtual float Rolls(int Hold) const { return 0; }
	/** The holder still walks about with the thing in the hand. */
	virtual bool Free(int Hold) const { return false; }
	/** What the hands do: 0 both up under something, 1 push in front, 2 wind a key. */
	virtual int Hands(int Hold) const { return 0; }
	/** What the fox says when the N-th thing is done, and the moment for "together". */
	virtual const TCHAR* Line(int N) const { return N == 1 ? (Total() > 2 ? TEXT("little_one") : TEXT("got_it")) : N == Total() - 1 ? TEXT("one_more") : nullptr; } virtual bool Both() const { return Count() == Total(); }
	/** The camera settles behind the holder. */
	virtual bool Behind(int Hold) const { return false; }
	/** The line at the top of the screen, and the small one by the hands. */
	virtual FString Goal() const { return FString(); } virtual FString Word(const AHero* H) const { return FString(); }
	virtual int Count() const { return 0; } virtual int Total() const { return 0; }
	/** Where this hero goes next: the paper arrow floats there. False: no arrow. */
	virtual bool Next(const AHero* H, FVector& At) const { return false; }
	bool Done() const { return DoneTime >= 0; }
	/** The test player has one hero at a time, and asks to change. */
	virtual bool Solo() const { return false; } bool Swap = false;
	float DoneTime = -1;
	/** -herodemo -mission: both heroes play the whole mission through the same buttons, to check that it can be finished. */
	bool Bot = false, Slow = false, All = false;      // -slow: a clumsy pair that falls, waits and holds for long, to hear every line; -all: one mission after the other
	virtual void Drive(AHero* H, bool& Up, bool& Act) {}
	/** The pieces are all there and the players may begin. */
	bool Ready = false, Open = false;
protected:
	virtual TArray<FName> Names() const { return {}; }
	void Sound(const TCHAR* Name, FVector At, float Loud, float Pitch = 1);
	/** Both screens turn to one place, the heroes cheer, and everybody goes back. */
	void Turn(bool There, FVector From = FVector::ZeroVector, FVector To = FVector::ZeroVector, float Angle = 60, float Blend = 1);
	void Pictures(float Longest);
	/** Both screens go to warm black, or come back from it. */
	void Dark(float From, float To, float Long);
	float Arrow[2] = {};      // how big each paper arrow is: it shrinks away before it could cover a face
	UPROPERTY() TMap<FName, TObjectPtr<AActor>> Part;
	UPROPERTY() TObjectPtr<class ACameraActor> Show;
	float Clock = 0; int Step[2] = {}; float StepTime[2] = {}; int Shot = 0; bool Painting = false;
};

/** The first: the lamp went out, light it together. The bear holds heavy things up, the fox goes where he cannot.
 *  1 he lifts a gate, she takes a cog. 2 he lifts a ramp, she runs up, jumps and takes the other. 3 he pulls the lever while she holds the lamp. */
UCLASS()
class ALampMission : public AMission
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	enum { Gate, Ramp, Lever, Lamp, Holds };
	virtual int Near(const AHero* H, float More = 0) const override;
	virtual FVector Stand(int Hold, const AHero* H) const override; virtual float Look(int Hold, const AHero* H) const override;
	virtual FString Goal() const override; virtual FString Word(const AHero* H) const override;
	virtual int Count() const override { return (Cog[0] > 0) + (Cog[1] > 0); } virtual int Total() const override { return 2; }
	virtual bool Next(const AHero* H, FVector& At) const override;
	virtual void Drive(AHero* H, bool& Up, bool& Act) override;
	/** Everything done, to begin with the second mission. */
	void Skip() { Cog[0] = Cog[1] = Power = 1; DoneTime = 20; }
private:
	virtual TArray<FName> Names() const override { return { "m_gate", "m_ramp", "m_lever", "m_cog0", "m_cog1", "m_on", "m_off", "m_light" }; }
	bool Blocked(int Hold) const;
	FVector GateHome, CogHome[2]; float LightFull = 0, Power = 0;
	float Amount[Holds] = {}, Cog[2] = {}; bool Was[Holds] = {};
};

/** The second: a small paper bird is tied by three strings. New rule: the fox is paper, so the wind carries her.
 *  1 the bear holds the fan, she floats up to the first bow. 2 he pushes the fan along the rail with her above it. 3 the rail ends: she glides from the wind to the last bow. */
UCLASS()
class ABirdMission : public AMission
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual int Near(const AHero* H, float More = 0) const override;
	virtual FVector Stand(int Hold, const AHero* H) const override; virtual float Look(int Hold, const AHero* H) const override { return 0; }
	virtual void Push(int Hold, FVector Way) override { Shove = Way.X; } virtual float Rolls(int Hold) const override { return FMath::Abs(Speed); } virtual bool Behind(int Hold) const override { return true; }
	virtual FString Goal() const override; virtual FString Word(const AHero* H) const override;
	virtual int Count() const override { return (Bow[0] > 0) + (Bow[1] > 0) + (Bow[2] > 0); } virtual int Total() const override { return 3; }
	virtual bool Next(const AHero* H, FVector& At) const override;
	virtual void Drive(AHero* H, bool& Up, bool& Act) override;
	/** The fan stands somewhere else now. */
	void Park(FVector At) { FanAt = At; Speed = 0; }
	/** Everything done, to begin with the third mission. */
	void Skip() { Bow[0] = Bow[1] = Bow[2] = 1; DoneTime = 20; }
private:
	virtual TArray<FName> Names() const override { return { "m_fan", "m_blade", "m_bow0", "m_bow1", "m_bow2", "m_string0", "m_string1", "m_string2", "m_little" }; }
	bool InWind(const AHero* H) const;
	UPROPERTY() TArray<TObjectPtr<AActor>> Scraps; UPROPERTY() TObjectPtr<class UAudioComponent> Hum;
	FVector FanAt, BowHome[3], Perch, BirdAt; float Shove = 0, Speed = 0, Power = 0, Glide = 0, Turned = 0, Bow[3] = {}; bool Blew = false;
};

/** The third: three lanterns show the small bird the way back. New rule: the bear is heavy and the fox is light, and a ruler lies over an eraser.
 *  1 she stands on the low end, he jumps on the high one, she flies. 2 a higher fall, a higher flight. 3 the last pull needs his weight: she pushes an iron weight down, and he flies. */
UCLASS()
class ALanternMission : public AMission
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	virtual int Near(const AHero* H, float More = 0) const override;
	virtual FVector Stand(int Hold, const AHero* H) const override; virtual float Look(int Hold, const AHero* H) const override { return 0; }
	virtual float Rolls(int Hold) const override { return Rolling; } virtual bool Behind(int Hold) const override { return true; }
	virtual FString Goal() const override; virtual FString Word(const AHero* H) const override;
	virtual int Count() const override { return (Lit[0] > 0) + (Lit[1] > 0) + (Lit[2] > 0); } virtual int Total() const override { return 3; }
	virtual bool Next(const AHero* H, FVector& At) const override;
	virtual void Drive(AHero* H, bool& Up, bool& Act) override; virtual bool Solo() const override;
	/** The seesaw, the books and the lanterns come out. Nobody stands where they lie. */
	void Lay();
	/** The pieces are out. */
	bool IsOut() const { return Out; }
	/** Everything done, to begin with the fourth mission. */
	void Skip() { Lay(); Lit[0] = Lit[1] = Lit[2] = 9; Eve = 1; Evening(); if (DoneTime < 0) DoneTime = 20; }
	/** The seesaw is put away. The lanterns and the birds stay. */
	void Away();
	/** The birds go round the window, 0 to 1; the last one is not with them. */
	float Gather = 0; bool Missing = false;
private:
	UPROPERTY() TObjectPtr<class ACameraActor> Stage[2]; float StageTime = -9;      // one for each screen
	virtual TArray<FName> Names() const override { return { "m_ruler", "m_eraser", "m_low", "m_mid", "m_high", "m_weight", "m_pull", "m_lit0", "m_lit1", "m_lit2", "m_unlit0", "m_unlit1", "m_unlit2", "m_glow0", "m_glow1", "m_glow2", "m_guest0", "m_guest1", "m_guest2", "m_guest3", "m_little", "m_sun", "m_sky", "m_dome" }; }
	/** What the seesaw knows about each hero: 0 the fox, 1 the bear. */
	struct FRider { bool Air = false, On = false, Glide = false; float From = 0, Top = 0, Still = 0, Fly = -1, Long = 1, Hang = -1, Mouse = 0, Caught = 0, Stay = 0; bool Staged = false; float Lens = 90; FVector Eye = FVector::ZeroVector; int Aim = -1; FVector Start, To, Seen = FVector::ZeroVector; FQuat Lean = FQuat::Identity; FVector Body; FQuat Turn = FQuat::Identity; };
	FRider R[2]; AHero* Who[2] = {};
	float Surface(float X) const;                                       // how high the top of the ruler is
	bool Seated(int i) const;                                           // stands still on the low end
	int Floor(const AHero* H) const;                                    // 0 desk, 1 first book, 2 second, 3 the top
	void Slam(int i, float Drop); void Fling(int i, int Power); void Flight(int i, float Dt); void Light(int i); void Guide(int i, float Dt); void Evening(); void Guests(float Dt); void Hung(float Dt); void End(float Dt);
	float Lit[3] = {}, Tilt = 0, TiltTo = 0, Quick = 0, Eve = 0, Sun = 0, Sky = 0, Glow = 0, Pulled = 0, Sway = 0; bool Out = false, Scared = false, Gone = false;
	int Iron = 0; float IronX = 0, IronTime = 0, Rolling = 0, Scrape = 0; FVector IronAt; UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Dome;      // the weight: 0 at home, 1 over the edge, 2 on the ruler, 3 on its way back
	FVector BotTo[2]; bool Tried[4] = {}; float BotTime = 0;
};

/** The fourth: a tired bird sits at the far end of the desk, and a toy train can bring it to the window. New rule: the fox winds the key of the bear, and for some seconds he is strong.
 *  1 wound up, he pushes the train onto its rail. 2 he pushes it along, she winds him again and pulls ribbons off the rail. 3 the train has a key too: she winds him while he winds the train. Then all of them ride. */
UCLASS()
class ATrainMission : public AMission
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void Tick(float Dt) override;
	enum { Spring, Train, Big, Ribbon };      // the key of the bear, the train, the key of the train, and from here on the ribbons
	virtual int Near(const AHero* H, float More = 0) const override;
	virtual FVector Stand(int Hold, const AHero* H) const override; virtual float Look(int Hold, const AHero* H) const override;
	virtual void Push(int Hold, FVector Way) override; virtual float Rolls(int Hold) const override; virtual bool Behind(int Hold) const override { return Hold == Train; }
	virtual bool Free(int Hold) const override { return Hold >= Ribbon; } virtual int Hands(int Hold) const override { return Hold == Train ? 1 : 2; }
	virtual const TCHAR* Line(int N) const override { return N == 1 ? TEXT("strong") : N == 2 ? TEXT("little_one") : nullptr; } virtual bool Both() const override { return Phase == Chain; }
	virtual FString Goal() const override; virtual FString Word(const AHero* H) const override;
	virtual int Count() const override { return Phase == Off ? 0 : Phase == Along ? 1 : Phase == Chain ? 2 : 3; } virtual int Total() const override { return 3; }
	virtual bool Next(const AHero* H, FVector& At) const override;
	virtual void Drive(AHero* H, bool& Up, bool& Act) override; virtual bool Solo() const override;
	/** The rail, the train and the bird come out. Nobody stands where they are. */
	void Lay(); bool IsOut() const { return Out; }
private:
	virtual TArray<FName> Names() const override;
	enum { Off, Along, Chain, Hop, Ride, There } Phase = Off;
	FVector At(float S) const; FTransform Car(bool Wagon) const; FVector KeyAt() const; float Flat(const FVector& P, float& S) const;      // the way of the rail, where engine and wagon stand, the key on the bear, how far a place is from the rail
	void Winding(float Dt); void Rolling(float Dt); void Ribbons(float Dt); void Place(float Dt); void Riders(float Dt); void Views(float Dt); void Night(float Dt); void Birds(float Dt);
	struct FRibbon { TArray<FVector> J; float S = 0, Gone = 0; bool Tied = false; }; FRibbon Rib[2]; UPROPERTY() TArray<TObjectPtr<class USplineMeshComponent>> Cloth;
	struct FRider { FVector From = FVector::ZeroVector; float Mouse = 0, Turn = 0, Back = 0, Face = 0, Side = 0, SideTime = 0, Tilt = 0, Bad = 0; int Kind = 0; bool Swung = false, On = false; }; FRider R[2]; AHero* Who[2] = {};      // Kind: 0 the own camera, 1 the face of the bear, 2 two keys, 3 the hop
	/** A short look at the face of the bear, when he runs down and when she wakes him: once each in every step. */
	void Look(int What); float LookTime = 0, LookYaw = 0, LookFar = 0, LookOff = 0, Doze = 0; bool Looked[4][2] = {}; float Sight(const AHero* H, FRotator N, float& Hidden, float Ahead = 0) const; FRotator FreeSide(const AHero* H, float Yaw) const;
	UPROPERTY() TObjectPtr<ACameraActor> Stage[2]; UPROPERTY() TObjectPtr<class UAudioComponent> Wheels; UPROPERTY() TObjectPtr<class UAudioComponent> Whirr; UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Dome; UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Shine;
	TArray<FVector> Way; float Long = 0, Stop = 0, Last = 0;      // the rail in small steps, and three places on it: its end, the tired bird, the window
	float Wind = 0, KeyTurn = 0, KeyStep = 0, Tooth = 0, Live = 0;      // seconds of strength in the bear, and his key
	float On = 0, S = 0, Speed = 0, Shove = 0, Rolled = 0, Shake = 0, Squeak = 0, Full = 0, KeyBig = 0, HopTime = 0, RideTime = 0, Dusk = 0, BirdTime = 0; bool Out = false, Winds = false, Turns = false, Asked = false; FVector BirdAt, Perch;
	float Sun = 0, Sky = 0, Lamp = 0; bool Tried[4] = {}; float BotTime = 0; FVector BotTo[2];
};
