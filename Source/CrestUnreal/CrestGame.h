#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CrestSave.h"
#include "CrestWeather.h"
#include "Components/SynthComponent.h"
#include "GameFramework/Pawn.h"
#include "Sim/Body.h"
#include "Sim/Human.h"
#include "Sim/Camera.h"
#include "Sim/Sound.h"
#include "Sim/Spray.h"
#include "Sim/Tricks.h"
#include "CrestGame.generated.h"

class UCameraComponent;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class UStaticMeshComponent;
class UTexture2D;

UCLASS()
class ACrestGameMode : public AGameModeBase
{
	GENERATED_BODY()
public:
	ACrestGameMode();
};

enum class EScreen : uint8 { Play, Main, Settings, Pause, Result };
enum class EMode : uint8 { Free, Contest, Tutorial };
enum class EItem : uint8 { Free, Contest, Tutorial, Weather, Wave, Side, Settings, Quit, Language, Assist, Camera, Picture, Music, Sea, Mouse, Back, Resume, Again, ToMenu, Board };

/** Строка меню. Value есть у настроек: их крутят влево и вправо */
struct FCrestItem { EItem Id; FString Label, Value, Note; };
/** Надпись о трюке посреди экрана */
struct FCrestPopup { FString Name; double Points = 0; float Age = 100; };

/** Звук: шум волны, ветра и доски создаётся на лету, см. Sim/Sound.h */
UCLASS()
class UCrestSound : public USynthComponent
{
	GENERATED_BODY()
public:
	crest::Synth Synth;
protected:
	virtual bool Init(int32& SampleRate) override;
	virtual int32 OnGenerateAudio(float* OutAudio, int32 NumSamples) override;
};

/**
 * Заезд целиком: шаг физики 120 Гц (папка Sim), управление, камера и передача состояния на видеокарту.
 * Форму воды считает шейдер по текстуре State, поэтому сетка волны не пересылается.
 */
UCLASS()
class ACrestSurfer : public APawn
{
	GENERATED_BODY()
public:
	ACrestSurfer();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	const crest::Session& Ride() const { return Session; }
	const crest::Surfboard& Board() const { return Surf; }
	bool IsReady() const { return bReady; }
	bool ShowsHud() const { return !bTest; }

	// Для экрана: CrestHud.cpp рисует, CrestMenu.cpp решает
	EScreen Screen() const { return Shown; }
	EMode Mode() const { return Playing; }
	const FCrestSave& Saved() const { return Save; }
	const crest::Score& Tally() const { return Score; }
	const crest::Tutor& Lessons() const { return Tutor; }
	const crest::Commands& Pressed() const { return Input; }
	const FCrestPopup& Popup() const { return Note; }
	const TArray<FCrestItem>& Items() const { return Menu; }
	int32 FocusedItem() const { return Focused; }
	int32 Round() const { return Wave3; }
	double RoundScore(int32 i) const { return Rounds[i]; }
	double ContestTotal() const { return Rounds[0] + Rounds[1] + Rounds[2]; }
	bool IsRecord() const { return bRecord; }
	bool UsesPad() const { return bPad; }
	bool TubeRecent() const { return TubeShown > 0; }
	/** Затемнение при смене заезда, 0–1 */
	float Veil() const { return bReady ? FMath::Clamp(Curtain / 0.45f, 0.f, 1.f) : 1; }
	const TCHAR* L(const TCHAR* Ru, const TCHAR* En) const { return Save.bRussian ? Ru : En; }
	const TCHAR* TrickName(crest::Trick T) const;
	const TCHAR* EndText() const;
	const TCHAR* EndTip() const;
	/** Экран сообщает, где нарисована строка: по этому прямоугольнику ловится мышь */
	void Place(int32 Index, const FBox2D& Where, float ValueMiddle) const;

private:
	static constexpr double Step = 1.0 / 120;
	static constexpr int32 WakeSize = 1024;
	static constexpr double WakeSpan = 128;

	UPROPERTY() TObjectPtr<UStaticMeshComponent> Water;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> BoardMesh;
	UPROPERTY() TArray<TObjectPtr<UStaticMesh>> BoardModels; // короткая, «рыба», лонгборд
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Mist;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Drops;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Rain;
	UPROPERTY() TObjectPtr<UPoseableMeshComponent> Body;
	UPROPERTY() TObjectPtr<UCameraComponent> Eye;
	UPROPERTY() TObjectPtr<UCrestSound> Sound;
	UPROPERTY() TObjectPtr<UTexture2D> StateTex;
	UPROPERTY() TObjectPtr<UTexture2D> WakeTex;
	UPROPERTY() TObjectPtr<UTexture2D> SprayTex;

	crest::WaveModel Wave{crest::WaveParams::Giant(9)};
	crest::Surfboard Surf;
	crest::Session Session{Wave, Surf};
	crest::Commands Input;
	crest::Animator Anim;
	crest::Ragdoll Doll;
	crest::Human Flesh;
	/** Проверка рук: -CrestRise — подъём по долям, -CrestTube — бот держится у обрушения, снимки в трубе */
	bool bRise = false, bTube = false;
	crest::DemoRider TubeRider;
	double CloseUp = 0, CloseTurn = 0, FallAt = 0, FallShot = 0.5;
	crest::ChaseCamera Camera;
	crest::Spray Foam;
	crest::V3 Focus, FocusVelocity;

	double Time = 0, Rest = 0, Begin = 0, CrestStart = 0, Side = 1, Slow = 1, SlowLeft = 0, EndWait = 0;
	bool bFallen = false, bFlying = false, bPressed = false, bReady = false, bMute = false, bNoMusic = false, bFirstFrame = true;
	double Loading = 0;

	// Меню и режимы
	FCrestSave Save;
	FCrestWeather Weather;
	FVector LastEye = FVector::ZeroVector;
	crest::TrickDetector Detector;
	crest::Score Score;
	crest::Tutor Tutor;
	FCrestPopup Note;
	EScreen Shown = EScreen::Main, Before = EScreen::Main;
	EMode Playing = EMode::Free;
	TArray<FCrestItem> Menu;
	struct FSpot { FBox2D Box; float Middle; };
	mutable TArray<FSpot> Spots;
	FVector2D LastMouse = FVector2D(-1, -1);
	int32 Focused = 0, Wave3 = 0;
	double Rounds[3] = {}, ScreenAge = 0, TubeShown = 0;
	float Curtain = 0;
	float NormalPicture = 0;
	bool bRecord = false, bPad = false;

	bool IsHeld() const { return Shown == EScreen::Pause || (Shown == EScreen::Settings && Before == EScreen::Pause); }
	bool IsDemo() const { return Shown == EScreen::Main || (Shown == EScreen::Settings && Before == EScreen::Main); }
	void Show(EScreen To);
	void BuildMenu();
	void MenuInput(double Dt);
	void Press(EItem Id);
	void Shift(EItem Id, int32 By);
	void ApplySettings();
	void ToMenu();
	void Play(EMode How);
	void Launch();
	void FinishRide();
	void Judge(double Dt);
	void Follow(double Dt);
	void Announce(const FString& Name, double Points);

	TArray<FTransform> BoneRest;
	TArray<FName> BoneNames;
	FVector4f State[8][32];
	TArray<FVector4f> SprayData;
	TArray<float> WakeMap;

	// Проверка без человека: -CrestBot едет сам, -CrestShots снимает кадры по списку, -CrestFps пишет время кадра
	bool bBot = false, bTest = false, bFps = false, bWatch = false, bUi = false;
	int32 UiStep = 0;
	double UiTime = 0;
	double WatchTime = 0;
	double BotReady = 0, BotKey = 0, RunTime = 0;
	int32 Shot = 0, Warm = 0;
	TArray<float> Frames;

	void StartRide(double Height, double ToSide);
	void ReadInput(double Dt);
	void BotInput(double Dt);
	void SimStep();
	void Render(double Alpha, double FrameDt, double SimDt);
	void StampWake(const crest::V3& At, double Radius, double Power);
	void SendWave(double RenderTime);
	void SendSpray(double RenderTime);
	void SendPose(const crest::V3& Center, double Dt);
	void SendSound();
	void RunChecks(double FrameDt);
	void RunUi(double FrameDt);

	/** Метры игры → сантиметры сцены. Берег стоит, а начало отсчёта едет за волной на 3/4 пути, чтобы она не врезалась в пляж */
	FVector ToScene(const crest::V3& P) const;
	double SceneShift = 0;
};
