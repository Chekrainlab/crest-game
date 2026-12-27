#include "CrestGame.h"
#include "CrestHud.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#else
#include "PipelineStateCache.h"
#endif

using namespace crest;

DEFINE_LOG_CATEGORY_STATIC(LogCrest, Log, All);

namespace
{
	FVector Axis(const V3& V) { return FVector(V.x, V.z, V.y); }
	/** Оси Y и Z меняются местами — отражение, поэтому поворот идёт в обратную сторону */
	FQuat Turn(const Quat& Q) { return FQuat(-Q.x, -Q.z, -Q.y, Q.w); }

	UTexture2D* MakeTexture(int32 W, int32 H, EPixelFormat Format, TextureFilter Filter)
	{
		UTexture2D* T = UTexture2D::CreateTransient(W, H, Format);
		T->SRGB = false;
		T->Filter = Filter;
		T->AddressX = T->AddressY = TA_Wrap;
		T->NeverStream = true;
		FByteBulkData& Bulk = T->GetPlatformData()->Mips[0].BulkData;
		FMemory::Memzero(Bulk.Lock(LOCK_READ_WRITE), Bulk.GetBulkDataSize());
		Bulk.Unlock();
		T->UpdateResource();
		return T;
	}

	/** Отправляет прямоугольник на видеокарту; Data освобождает поток рендера */
	void Upload(UTexture2D* T, int32 X, int32 Y, int32 W, int32 H, int32 Bpp, uint8* Data)
	{
		T->UpdateTextureRegions(0, 1, new FUpdateTextureRegion2D(X, Y, 0, 0, W, H), W * Bpp, Bpp, Data, [](uint8* D, const FUpdateTextureRegion2D* R) { FMemory::Free(D); delete R; });
	}

	template <class T> T* Asset(const TCHAR* Path)
	{
		T* A = LoadObject<T>(nullptr, Path);
		if (!A) UE_LOG(LogCrest, Error, TEXT("нет файла %s — запустите Scripts/build.sh"), Path);
		return A;
	}
}

ACrestGameMode::ACrestGameMode()
{
	DefaultPawnClass = ACrestSurfer::StaticClass();
	HUDClass = ACrestHud::StaticClass();
}

bool UCrestSound::Init(int32& SampleRate)
{
	NumChannels = 2;
	Synth.Start(SampleRate);
	UE_LOG(LogCrest, Display, TEXT("CREST звук включён, %d Гц"), SampleRate);
	return true;
}

int32 UCrestSound::OnGenerateAudio(float* OutAudio, int32 NumSamples)
{
	Synth.Generate(OutAudio, NumSamples / 2);
	return NumSamples;
}

// ---------------------------------------------------------------- Заезд

ACrestSurfer::ACrestSurfer()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	auto Part = [this](const TCHAR* Name) {
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetupAttachment(RootComponent);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetUsingAbsoluteLocation(true);
		C->SetUsingAbsoluteRotation(true);
		return C;
	};
	Water = Part(TEXT("Water"));
	Water->SetCastShadow(false);
	BoardMesh = Part(TEXT("Board"));
	Mist = Part(TEXT("Mist"));
	Drops = Part(TEXT("Drops"));
	Rain = Part(TEXT("Rain"));
	for (UStaticMeshComponent* C : {Mist.Get(), Drops.Get(), Rain.Get()})
	{
		C->SetCastShadow(false);
		C->bAffectDynamicIndirectLighting = false;
		C->SetBoundsScale(400);
	}
	Mist->TranslucencySortPriority = 2;
	Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetUsingAbsoluteLocation(true);
	Body->SetUsingAbsoluteRotation(true);
	Body->SetBoundsScale(4);
	Eye = CreateDefaultSubobject<UCameraComponent>(TEXT("Eye"));
	Eye->SetupAttachment(RootComponent);
	Eye->SetUsingAbsoluteLocation(true);
	Eye->SetUsingAbsoluteRotation(true);
	Eye->bConstrainAspectRatio = false;
	Sound = CreateDefaultSubobject<UCrestSound>(TEXT("Sound"));
	Sound->SetupAttachment(RootComponent);
	Sound->bAllowSpatialization = false;
	SpawnCollisionHandlingMethod = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	FMemory::Memzero(State, sizeof(State));
}

void ACrestSurfer::BeginPlay()
{
	Super::BeginPlay();
	const TCHAR* Cmd = FCommandLine::Get();
	bTest = FParse::Param(Cmd, TEXT("CrestShots"));
	bFps = FParse::Param(Cmd, TEXT("CrestFps"));
	// «Высокое» качество света вместо «максимального»: на GTX 1660 Super это 60 кадров вместо 52
	for (const TCHAR* Name : { TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.ShadowQuality") })
		if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name)) V->Set(2, ECVF_SetByCode);
	Sound->Start();
	bWatch = FParse::Param(Cmd, TEXT("CrestWatch"));
	bBot = bTest || bFps || FParse::Param(Cmd, TEXT("CrestBot"));

	StateTex = MakeTexture(32, 16, PF_A32B32G32R32F, TF_Nearest);
	WakeTex = MakeTexture(WakeSize, WakeSize, PF_R16F, TF_Bilinear);
	SprayTex = MakeTexture(256, Spray::Max / 128, PF_A32B32G32R32F, TF_Nearest);
	WakeMap.SetNumZeroed(WakeSize * WakeSize);
	SprayData.SetNumZeroed(256 * Spray::Max / 128);

	auto Dress = [this](UStaticMeshComponent* C, const TCHAR* Mesh, const TCHAR* Material) {
		C->SetStaticMesh(Asset<UStaticMesh>(Mesh));
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Asset<UMaterialInterface>(Material), this);
		M->SetTextureParameterValue(TEXT("State"), StateTex);
		M->SetTextureParameterValue(TEXT("Wake"), WakeTex);
		M->SetTextureParameterValue(TEXT("Data"), SprayTex);
		C->SetMaterial(0, M);
	};
	Dress(Water, TEXT("/Game/Play/Grid.Grid"), TEXT("/Game/Mat/M_Water.M_Water"));
	Dress(Mist, TEXT("/Game/Play/Quads.Quads"), TEXT("/Game/Mat/M_Mist.M_Mist"));
	Dress(Drops, TEXT("/Game/Play/Quads.Quads"), TEXT("/Game/Mat/M_Drops.M_Drops"));
	Dress(Rain, TEXT("/Game/Play/Quads.Quads"), TEXT("/Game/Mat/M_Rain.M_Rain"));
	Rain->TranslucencySortPriority = 3;
	Weather.Find(this);
	Weather.bHoldFlash = FParse::Param(Cmd, TEXT("CrestFlash"));
	Weather.OnThunder = [this](double Power) { Sound->Synth.Thunder(Power); };

	auto Skin = [](const FString& Slot) -> UMaterialInterface* {
		for (const TCHAR* Name : {TEXT("SkinBody"), TEXT("Skin"), TEXT("Cloth"), TEXT("Hair"), TEXT("Eye"), TEXT("Board"), TEXT("Fins")})
			if (Slot.Contains(Name) || (Slot.Contains(TEXT("Lash")) && !FCString::Strcmp(Name, TEXT("Hair")))) return Asset<UMaterialInterface>(*FString::Printf(TEXT("/Game/Mat/M_%s.M_%s"), Name, Name));
		return nullptr;
	};
	for (const TCHAR* Path : {TEXT("/Game/Play/Shortboard.Shortboard"), TEXT("/Game/Play/Fish.Fish"), TEXT("/Game/Play/Longboard.Longboard")}) BoardModels.Add(Asset<UStaticMesh>(Path));
	if (UStaticMesh* M = BoardModels[0])
	{
		BoardMesh->SetStaticMesh(M);
		for (int32 i = 0; i < M->GetStaticMaterials().Num(); i++) BoardMesh->SetMaterial(i, Skin(M->GetStaticMaterials()[i].MaterialSlotName.ToString()));
	}
	if (USkeletalMesh* M = Asset<USkeletalMesh>(TEXT("/Game/Play/SurferRig.SurferRig")))
	{
		Body->SetSkinnedAssetAndUpdate(M);
		for (int32 i = 0; i < M->GetMaterials().Num(); i++) Body->SetMaterial(i, Skin(M->GetMaterials()[i].MaterialSlotName.ToString()));
		const FReferenceSkeleton& R = M->GetRefSkeleton();
		for (int32 b = 0; b < human::BoneCount; b++)
		{
			const FName Name(*FString::Printf(TEXT("B%02d"), b));
			FTransform Rest0 = FTransform::Identity;
			int32 i = R.FindBoneIndex(Name);
			if (i == INDEX_NONE) UE_LOG(LogCrest, Error, TEXT("в скелете нет кости %s"), *Name.ToString());
			for (; i != INDEX_NONE; i = R.GetParentIndex(i)) Rest0 = Rest0 * R.GetRefBonePose()[i];
			BoneNames.Add(Name);
			BoneRest.Add(Rest0);
		}
	}
	FParse::Value(Cmd, TEXT("CrestClose="), CloseUp);
	FParse::Value(Cmd, TEXT("CrestTurn="), CloseTurn);
	FParse::Value(Cmd, TEXT("CrestFall="), FallAt);
	bRise = FParse::Param(Cmd, TEXT("CrestRise"));
	bTube = FParse::Param(Cmd, TEXT("CrestTube"));
	FParse::Value(Cmd, TEXT("CrestFallShot="), FallShot);
	bUi = FParse::Param(Cmd, TEXT("CrestUi"));
	// Проверки пишут в свой файл и не трогают рекорды игрока
	Save.Load(FPaths::ProjectSavedDir() / (bBot ? TEXT("Crest/none.txt") : bWatch || bUi ? TEXT("Crest/check.txt") : TEXT("Crest/save.txt")));
	if (const IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"))) NormalPicture = V->GetFloat();
	FParse::Value(Cmd, TEXT("CrestCam="), Save.Camera); // камера 0–2 для снимков
	Save.Camera = FMath::Clamp(Save.Camera, 0, 2);
	FParse::Value(Cmd, TEXT("CrestWeather="), Save.Weather); // 0 день, 1 закат, 2 шторм
	Save.Weather = FMath::Clamp(Save.Weather, 0, 2);
	FParse::Value(Cmd, TEXT("CrestBoard="), Save.Board); // 0 короткая, 1 «рыба», 2 лонгборд
	Save.Board = FMath::Clamp(Save.Board, 0, 2);
	ApplySettings();
	if (!bBot) { ToMenu(); return; }
	Shown = EScreen::Play;
	double Height = 9;
	FParse::Value(Cmd, TEXT("CrestHeight="), Height);
	StartRide(Height, FParse::Param(Cmd, TEXT("CrestLeft")) ? -1 : 1);
}

void ACrestSurfer::StartRide(double Height, double ToSide)
{
	// Учатся всегда днём
	Weather.Set(Playing == EMode::Tutorial && Shown == EScreen::Play ? EWeather::Day : EWeather(Save.Weather), ToSide);
	Rain->SetVisibility(Weather.Rain() > 0);
	WaveParams Want = WaveParams::Giant(Height);
	Want.wind = bTube ? 9 : Weather.Wind(); // сильный ветер поднимает рябь, доску трясёт сильнее
	if (Wave.params.height != Want.height || Wave.params.wind != Want.wind) Wave.SetParams(Want);
	Side = ToSide;
	Surf = Surfboard();
	// Учатся всегда на короткой доске
	const int32 Kind = Playing == EMode::Tutorial && Shown == EScreen::Play ? 0 : Save.Board;
	Surf.SetBoard(BoardParams::Of(Kind));
	if (BoardModels[Kind]) BoardMesh->SetStaticMesh(BoardModels[Kind]); // части у всех одни: доска и плавники, материалы остаются
	Time = Begin = Session.Start(Side);
	Rest = 0;
	CrestStart = Wave.state.crestX;
	Input = Commands();
	bFallen = bFlying = bPressed = false;
	BotReady = BotKey = SlowLeft = EndWait = TubeShown = 0;
	Slow = 1;
	Detector.Reset();
	Score.Reset();
	Score.bonus = Weather.Bonus();
	Note.Age = 100;
	Curtain = bBot ? 0 : 0.45f;
	Anim.Reset();
	Flesh.Reset();
	Camera.Reset();
	Foam.Clear();
	FMemory::Memzero(WakeMap.GetData(), WakeMap.Num() * sizeof(float));
	uint8* Clean = static_cast<uint8*>(FMemory::MallocZeroed(WakeSize * WakeSize * 2));
	Upload(WakeTex, 0, 0, WakeSize, WakeSize, 2, Clean);
	Focus = Surf.position;
	bFirstFrame = true;
	UE_LOG(LogCrest, Display, TEXT("CREST старт: волна %.1f м, сторона %d погода %d доска %d"), Height, int32(Side), int32(Weather.Kind), Kind);
}

FVector ACrestSurfer::ToScene(const V3& P) const { return FVector(P.x - SceneShift, P.z, P.y) * 100; }

void ACrestSurfer::ReadInput(double Dt)
{
	const APlayerController* C = Cast<APlayerController>(GetController());
	if (!C) return;
	auto Down = [C](const FKey& A, const FKey& B) { return C->IsInputKeyDown(A) || C->IsInputKeyDown(B); };
	auto Stick = [C](const FKey& K) { const double V = C->GetInputAnalogKeyState(K); return FMath::Abs(V) < 0.14 ? 0.0 : V; };
	auto Hit = [C](const FKey& K) { return C->WasInputKeyJustPressed(K); };
	if (Hit(EKeys::Escape) || Hit(EKeys::Gamepad_Special_Right)) { Show(EScreen::Pause); return; }
	// Переключился в другое окно — игра ждёт
	if (!bWatch && FSlateApplication::IsInitialized() && !FSlateApplication::Get().IsActive()) { Show(EScreen::Pause); return; }
	const bool bJump = Hit(EKeys::SpaceBar) || Hit(EKeys::Gamepad_FaceButton_Bottom);
	if (Playing != EMode::Contest && (Hit(EKeys::R) || Hit(EKeys::Gamepad_FaceButton_Top))) { Launch(); return; }
	if (Playing == EMode::Free)
	{
		const FCrestSave Old = Save;
		if (Hit(EKeys::One)) Save.Wave = 0;
		if (Hit(EKeys::Two)) Save.Wave = 1;
		if (Hit(EKeys::Three)) Save.Wave = 2;
		if (Hit(EKeys::T)) Save.Weather = (Save.Weather + 1) % 3;
		if (Hit(EKeys::E)) Save.Side = -Save.Side;
		if (Hit(EKeys::B)) Save.Board = (Save.Board + 1) % 3;
		if (Save.Wave != Old.Wave || Save.Side != Old.Side || Save.Weather != Old.Weather || Save.Board != Old.Board) { Save.Store(); Launch(); return; }
	}

	const double S = 1 - FMath::Exp(-Dt / 0.04);
	const double Lean = Down(EKeys::D, EKeys::Right) - Down(EKeys::A, EKeys::Left) + Stick(EKeys::Gamepad_LeftX);
	const double Trim = Down(EKeys::W, EKeys::Up) - Down(EKeys::S, EKeys::Down) + Stick(EKeys::Gamepad_LeftY);
	Input.lean += (Clamp(Lean, -1, 1) - Input.lean) * S;
	Input.trim += (Clamp(Trim, -1, 1) - Input.trim) * S;
	Input.action = Down(EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom);
	Input.crouch = Down(EKeys::LeftShift, EKeys::RightShift) || C->IsInputKeyDown(EKeys::Gamepad_RightTrigger);
	bPressed |= bJump;
	if (bJump || FMath::Abs(Lean) > 0.3) bPad = C->IsInputKeyDown(EKeys::Gamepad_FaceButton_Bottom) || Stick(EKeys::Gamepad_LeftX) != 0;

	float X = 0, Y = 0;
	C->GetInputMouseDelta(X, Y);
	const double Hand = 0.045 * Save.Mouse / 5;
	Camera.Turn(X * Hand + Stick(EKeys::Gamepad_RightX) * 2.4 * Dt, -Y * Hand - Stick(EKeys::Gamepad_RightY) * 1.6 * Dt);
	if (C->WasInputKeyJustPressed(EKeys::RightMouseButton) || C->WasInputKeyJustPressed(EKeys::Gamepad_RightThumbstick)) Camera.Straighten();
}

/** Жмёт те же «клавиши», что и человек: вверх, вниз, Пробел */
void ACrestSurfer::BotInput(double Dt)
{
	if (bTube) { Surf.tuning.assist = 0.5; TubeRider.Drive(Dt, Surf, Wave, Session, Input); bPressed = Input.pressed; return; }
	if (Session.canStand) BotReady += Dt;
	const double H = Session.heightOnWave + Surf.velocity.y * 0.15 / Wave.params.height;
	if (H > 0.62) BotKey = -Side; else if (H < 0.25) BotKey = Side;
	if (Session.phase != Phase::Ride) BotKey = 0;
	Input.lean += (BotKey - Input.lean) * (1 - FMath::Exp(-Dt / 0.04));
	Input.trim = 0;
	Input.crouch = false;
	Input.action = Session.phase == Phase::Paddle;
	bPressed = BotReady > 0.15;
}

void ACrestSurfer::SimStep()
{
	const double Before = Time;
	Wave.SetTime(Before);
	if (bBot || IsDemo() || bUi) BotInput(Step);
	if (FallAt > 0 && Session.rideTime > FallAt) Session.Fall(EndReason::Balance); // проверка падения
	Input.pressed = bPressed;
	bPressed = false;
	Session.Control(Input);
	Surf.Step(Wave, Before, Step);
	Time += Step;
	const Phase Old = Session.phase;
	const bool bReadyBefore = Session.canStand;
	Session.Update(Time, Step);
	if (Session.canStand && !bReadyBefore) Sound->Synth.Chime(0);
	if (Session.phase != Old && Session.phase == Phase::Done && Session.reason == EndReason::Finish) Sound->Synth.Chime(7);
	if (Session.phase != Old || Session.canStand != bReadyBefore) UE_LOG(LogCrest, Display, TEXT("CREST фаза %d можно встать %d причина %d на ногах %.1f с высота %.2f H"), int32(Session.phase), int32(Session.canStand), int32(Session.reason), Session.rideTime, Session.heightOnWave);

	if (Session.phase == Phase::Fall && !bFallen)
	{
		bFallen = true;
		Doll.Start(Anim.pose, Surf.velocity, Surf.omega, Surf.position);
		Foam.Burst(Surf.position, Surf.velocity, Time, 240, 3.6);
		Sound->Synth.Splash(1.3);
	}
	if (bFallen) Doll.Step(Wave, Time, Step, Surf.position - Surf.forward * (Surf.board.length * 0.45), Surf.leash);

	const bool bRiding = Session.phase == Phase::Ride || Session.phase == Phase::Popup;
	if (bRiding) Score.Ride(Step, Surf.velocity.Len(), Session.gap, Wave.params.height, Session.inTube);
	Judge(Step);
	Foam.calm = Session.inTube;
	Foam.Step(Wave, Time, Step, Surf, Surf.position.z);
	if (Surf.airTime > 0.15) bFlying = true;
	else if (bFlying && Surf.wetted > 0)
	{
		bFlying = false;
		if (!bFallen)
		{
			Foam.Burst(Surf.position, Surf.velocity, Time, 90, 2.6);
			Sound->Synth.Splash(0.7);
		}
	}
	if (Surf.wetted > 0.02 && Surf.airTime == 0)
	{
		const double Hard = FMath::Min(1.0, FMath::Abs(Surf.Roll()) * Surf.load * 0.6);
		StampWake(Surf.position - Surf.forward * (Surf.board.length * 0.4), 0.36 + 0.28 * Hard, FMath::Min(1.0, Surf.waterSpeed / 6));
	}
	if (bFallen && Doll.headDepth > 0) StampWake(Doll.Center(), 0.9, 0.5);
}

/** След доски — отпечаток в координатах самой воды: вода уносит его вверх по стенке без всякого пересчёта */
void ACrestSurfer::StampWake(const V3& At, double Radius, double Power)
{
	WaveSample S;
	Wave.Sample(At, Time, S);
	const double Cell = WakeSpan / WakeSize, U = (S.along + Wave.state.crestX) / Cell, V = S.point.z / Cell, R = Radius / Cell;
	// Затухание exp(−0.25·t) вынесено в шейдер: здесь отпечаток записан с обратным множителем
	const double Gain = 1.25 * Power * FMath::Exp(0.25 * (Time - Begin));
	const int32 N = FMath::Min(24, FMath::CeilToInt(R * 2)), Cu = FMath::FloorToInt(U), Cv = FMath::FloorToInt(V), Size = 2 * N + 1;
	for (int32 j = -N; j <= N; j++)
		for (int32 i = -N; i <= N; i++)
		{
			const double Dx = Cu + i + 0.5 - U, Dy = Cv + j + 0.5 - V;
			float& Cell0 = WakeMap[((Cv + j) & (WakeSize - 1)) * WakeSize + ((Cu + i) & (WakeSize - 1))];
			Cell0 = FMath::Max(Cell0, float(Gain * FMath::Exp(-(Dx * Dx + Dy * Dy) / (R * R))));
		}
	// Прямоугольник может пересечь край текстуры: тогда шлём до четырёх частей
	const int32 X0 = (Cu - N) & (WakeSize - 1), Y0 = (Cv - N) & (WakeSize - 1);
	for (int32 Py = 0; Py < Size;)
	{
		const int32 Y = (Y0 + Py) & (WakeSize - 1), Hh = FMath::Min(Size - Py, WakeSize - Y);
		for (int32 Px = 0; Px < Size;)
		{
			const int32 X = (X0 + Px) & (WakeSize - 1), Ww = FMath::Min(Size - Px, WakeSize - X);
			FFloat16* Data = static_cast<FFloat16*>(FMemory::Malloc(Ww * Hh * 2));
			for (int32 j = 0; j < Hh; j++) for (int32 i = 0; i < Ww; i++) Data[j * Ww + i] = FFloat16(WakeMap[(Y + j) * WakeSize + X + i]);
			Upload(WakeTex, X, Y, Ww, Hh, 2, reinterpret_cast<uint8*>(Data));
			Px += Ww;
		}
		Py += Hh;
	}
}

void ACrestSurfer::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Dt = FMath::Min(0.1, double(DeltaSeconds));
	if (!bReady)
	{
		// Пока собираются шейдеры, волна ждёт: иначе заезд начнётся без воды
		bool bBusy = false;
#if WITH_EDITOR
		bBusy = GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
#else
		// В собранной игре видеокарта готовит шейдеры при первом запуске; ждём, иначе картинка дёргается
		Loading += DeltaSeconds;
		bBusy = Loading < 60 && PipelineStateCache::NumActivePrecacheRequests() > 0;
		if (int32(Loading) != int32(Loading - DeltaSeconds)) UE_LOG(LogCrest, Display, TEXT("CREST шейдеров в очереди %u"), PipelineStateCache::NumActivePrecacheRequests());
#endif
		Warm = bBusy ? 0 : Warm + 1;
		bReady = Warm > (bTest ? 90 : 20);
		if (bReady)
		{
			if (!bBot) Show(Shown); // в BeginPlay игрок ещё не подключён, и курсор включается только здесь
			UE_LOG(LogCrest, Display, TEXT("CREST готово, загрузка %.1f с"), Loading);
		}
	}
	if (const APlayerController* C = Cast<APlayerController>(GetController()); C && !bBot && !bUi && C->WasInputKeyJustPressed(EKeys::F10)) { FPlatformMisc::RequestExit(false); return; }
	if (!bBot && bReady && !bUi)
	{
		const APlayerController* C = Cast<APlayerController>(GetController());
		if (C && C->WasInputKeyJustPressed(EKeys::M)) bNoMusic = !bNoMusic;
		if (C && C->WasInputKeyJustPressed(EKeys::N)) bMute = !bMute;
		if (Shown == EScreen::Play) ReadInput(Dt); else MenuInput(Dt);
	}
	if (bWatch && bReady)
	{
		// Проверка управления: K двигает мышь тем же путём, что и система, а состояние пишется в журнал
		const APlayerController* C = Cast<APlayerController>(GetController());
		if (C && C->IsInputKeyDown(EKeys::K)) FSlateApplication::Get().OnRawMouseMove(12, 0);
		WatchTime += Dt;
		if (WatchTime > 0.2)
		{
			WatchTime = 0;
			UE_LOG(LogCrest, Display, TEXT("CREST ввод: наклон %.2f вес %.2f крен %.0f высота %.2f H пауза %d камера %.2f время %.2f звук %.2f"), Input.lean, Input.trim, Surf.Roll() * 57.3, Session.heightOnWave, int32(IsHeld()), Camera.Yaw(), Time, Sound->Synth.Peak());
		}
	}
	double SimDt = 0;
	if (bReady && !IsHeld())
	{
		SimDt = Dt * Slow;
		Rest += SimDt;
		while (Rest >= Step) { Rest -= Step; SimStep(); }
		Follow(Dt);
	}
	Render(Rest / Step, Dt, SimDt);
	SendSound();
	RunChecks(DeltaSeconds);
	if (bUi) RunUi(Dt);
}

void ACrestSurfer::SendSound()
{
	// Волна ломается позади сёрфера: звук идёт с той стороны экрана, где это видно
	const V3 Right = Cross((Camera.aim - Camera.eye).Unit(), V3(0, 1, 0)).Unit();
	Soundscape Now = Synth::Hear(Session, Surf, Wave.params.height, bFallen ? Doll.headDepth : -1, -Side * Right.z, !bReady || IsHeld() || bMute ? 0 : double(Save.Sea) / FCrestSave::Usual * (IsDemo() ? 0.6 : 1), bNoMusic ? 0 : double(Save.Music) / FCrestSave::Usual);
	Now.v[Soundscape::Rain] = float(Weather.Rain());
	Sound->Synth.Set(Now);
}

// ---------------------------------------------------------------- Картинка

void ACrestSurfer::Render(double Alpha, double FrameDt, double SimDt)
{
	const double Now = FMath::Max(0.0, Time - Step + Alpha * Step);
	Wave.SetTime(Now);
	SceneShift = CrestStart + 0.75 * (Wave.state.crestX - CrestStart) - 40;
	V3 Center;
	Quat Q;
	Surf.Interpolate(Alpha, Center, Q);
	if (bFallen)
	{
		Doll.Write(Anim.pose);
		Focus = Mix(Focus, Doll.Center(), 1 - FMath::Exp(-SimDt / 0.18));
		Focus.y = FMath::Max(Focus.y, 0.2);
		FocusVelocity *= FMath::Exp(-SimDt / 0.5);
	}
	else
	{
		// Лёжа 78 кг топят короткую доску; на картинке приподнимаем её, физика не меняется
		Center.y += 0.2 * (1 - Surf.stance) * FMath::Min(1.0, Surf.wetted);
		Anim.Update(SimDt, Surf, Center, Q, Session, Wave, Now);
		Focus = Center;
		FocusVelocity = Surf.velocity;
	}
	BoardMesh->SetWorldLocationAndRotation(ToScene(Center), Turn(Q));
	SendPose(Focus, SimDt);
	Camera.Update(SimDt, Focus, FocusVelocity, Session, Wave, Now);
	Wave.SetTime(Now);
	FVector From = ToScene(Camera.eye), To = ToScene(Camera.aim);
	if (CloseUp > 0) // проверка сёрфера вблизи: -CrestClose=расстояние
	{
		To = ToScene((Anim.pose.joints[Chest] + Anim.pose.joints[Pelvis]) * 0.5);
		From = To + (From - To).GetSafeNormal().RotateAngleAxis(CloseTurn, FVector::UpVector) * CloseUp * 100;
	}
	Eye->SetWorldLocationAndRotation(From, FRotationMatrix::MakeFromXZ(To - From, FVector::UpVector).ToQuat());
	const FVector2D View = GEngine && GEngine->GameViewport ? [] { FVector2D S; GEngine->GameViewport->GetViewportSize(S); return S; }() : FVector2D(16, 9);
	const double Aspect = View.Y > 0 ? View.X / View.Y : 16.0 / 9;
	Eye->SetFieldOfView(FMath::RadiansToDegrees(2 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Camera.fov) / 2) * Aspect)));
	// Скорость камеры — в мире, а не в сцене: начало отсчёта сцены само едет за волной
	const FVector EyeNow = From / 100 + FVector(SceneShift, 0, 0);
	if (!bFirstFrame && SimDt > 0) Weather.Tick(SimDt, From, (To - From).GetSafeNormal(), (EyeNow - LastEye) / SimDt);
	LastEye = EyeNow;
	Rain->SetWorldLocation(From);
	SendWave(Now);
	SendSpray(Now);
	if (bFirstFrame)
	{
		bFirstFrame = false;
		if (const APlayerController* C = Cast<APlayerController>(GetController()); C && C->PlayerCameraManager) C->PlayerCameraManager->SetGameCameraCutThisFrame();
	}
}

void ACrestSurfer::SendWave(double Now)
{
	using namespace crest::wave;
	const WaveState& S = Wave.state;
	const double GridStep = 0.28, CenterZ = FMath::RoundToDouble(Focus.z / GridStep) * GridStep;
	FMemory::Memcpy(State[1], State[0], sizeof(State[0]));
	FVector4f* R = State[0];
	R[0] = FVector4f(0, Wave.scaleX, S.height, S.ambient);
	R[1] = FVector4f(S.reach, ChopDampingRadius * Wave.params.height, Wave.params.height, Now - Begin);
	WaveSample At;
	Wave.Sample(Surf.position, Now, At);
	R[2] = FVector4f(CenterZ, S.crestX, Now - Begin, 1);
	for (int32 i = 0; i < Knots; i++) R[3 + i] = FVector4f(Wave.knots[i][0], Wave.knots[i][1], Wave.knots[i][2], 0);
	for (int32 i = 0; i < Waves; i++)
	{
		const double Ph = Wave.phase[i] - Wave.omega[i] * Now + Wave.kx[i] * S.crestX;
		R[10 + i] = FVector4f(Wave.kx[i], Wave.kz[i], Ph - FMath::FloorToDouble(Ph / (2 * Pi)) * 2 * Pi, Wave.amp[i]);
		R[17 + i] = FVector4f(Wave.ax[i], Wave.az[i], 0, 0);
	}
	R[24] = FVector4f(At.along + S.crestX, Surf.position.z, 0, 0);
	Weather.Write(R);
	if (bFirstFrame) FMemory::Memcpy(State[1], State[0], sizeof(State[0]));
	for (int32 k = 0; k < Stages; k++) for (int32 i = 0; i < Points; i++) State[2 + k][i] = FVector4f(Wave.table[k][i][0], Wave.table[k][i][1], Wave.table[k][i][2], 0);
	uint8* Data = static_cast<uint8*>(FMemory::Malloc(sizeof(State)));
	FMemory::Memcpy(Data, State, sizeof(State));
	Upload(StateTex, 0, 0, 32, 8, sizeof(FVector4f), Data);
	Water->SetWorldLocation(ToScene({S.crestX, 0, CenterZ}));
}

void ACrestSurfer::SendPose(const V3& Center, double Dt)
{
	if (BoneRest.Num() != human::BoneCount) return;
	Body->SetWorldLocation(ToScene(Center));
	Flesh.Solve(Anim.pose, Dt, (V3(0, 0.6, 0) + Surf.orientation.Rotate({0, 0.4, 0})).Unit());
	for (int32 b = 0; b < human::BoneCount; b++)
	{
		const Human::Joint3& J = Flesh.bones[b];
		const V3 Shift = J.at - Center - J.turn.Rotate(human::Rest[b]);
		Body->SetBoneTransformByName(BoneNames[b], BoneRest[b] * FTransform(Turn(J.turn), Axis(Shift) * 100), EBoneSpaces::ComponentSpace);
	}
}

void ACrestSurfer::SendSpray(double Now)
{
	struct FItem { float Depth; int32 Id; };
	static TArray<FItem> Order;
	static TArray<FVector4f> Ready;
	Order.Reset();
	Ready.Reset();
	const V3 View = (Camera.aim - Camera.eye).Unit(), Right = Cross(View, V3(0, 1, 0)).Unit(), Above = Cross(Right, View);
	for (const Particle& P : Foam.items)
	{
		V3 At;
		double Size, Alpha, K;
		if (!Spray::At(P, Now, Wave.params.wind, At, Size, Alpha, K)) continue;
		double Turned = P.seed, Long = K;
		V3 Next;
		double S1, A1, K1;
		if (P.cloud == 0 && Spray::At(P, Now + 0.01, Wave.params.wind, Next, S1, A1, K1))
		{
			// Камера едет за сёрфером, поэтому смаз капли — по скорости относительно него
			const V3 Move = Next - At - Surf.velocity * 0.01;
			const double X = Dot(Move, Right), Y = Dot(Move, Above);
			Turned = FMath::Atan2(Y, X);
			Long = FMath::Clamp(1 + std::hypot(X, Y) * 0.4 / FMath::Max(Size, 0.01), 1.0, 4.0);
		}
		At -= Camera.eye;
		const double Depth = Dot(At, View), C = P.cloud;
		Alpha *= Smooth(Mix(0.35, 2, C), Mix(1.3, 5.5, C), Depth);
		if (Alpha <= 0.002) continue;
		Order.Add({float(Depth), Ready.Num()});
		Ready.Add(FVector4f(At.x * 100, At.z * 100, At.y * 100, Size * (C > 0 ? 0.55 : 0.5) * 100));
		Ready.Add(FVector4f(Alpha, Turned, Long, P.cloud));
	}
	// Дальние рисуются первыми, иначе клубы просвечивают неправильно
	Order.Sort([](const FItem& A, const FItem& B) { return A.Depth > B.Depth; });
	const int32 Pairs = SprayData.Num() / 2, Rows = Pairs / 128;
	for (int32 i = 0; i < Pairs; i++)
	{
		const bool bUsed = i < Order.Num();
		SprayData[i * 2] = bUsed ? Ready[Order[i].Id] : FVector4f(0, 0, 0, 0);
		SprayData[i * 2 + 1] = bUsed ? Ready[Order[i].Id + 1] : FVector4f(0, 0, 0, -1);
	}
	const int32 Bytes = SprayData.Num() * sizeof(FVector4f);
	uint8* Data = static_cast<uint8*>(FMemory::Malloc(Bytes));
	FMemory::Memcpy(Data, SprayData.GetData(), Bytes);
	Upload(SprayTex, 0, 0, 256, Rows, sizeof(FVector4f), Data);
	Mist->SetWorldLocation(ToScene(Camera.eye));
	Drops->SetWorldLocation(ToScene(Camera.eye));
}

// ---------------------------------------------------------------- Проверки

void ACrestSurfer::RunChecks(double FrameDt)
{
	if (!bBot || !bReady) return;
	RunTime += FrameDt;
	if (bFps)
	{
		if (RunTime > 6) Frames.Add(FrameDt * 1000);
		if (RunTime > 26 || (Session.phase == Phase::Done && Frames.Num() > 200))
		{
			Frames.Sort();
			UE_LOG(LogCrest, Display, TEXT("CREST fps: кадров %d, медиана %.1f мс, p95 %.1f мс, худший %.1f мс, на ногах %.1f с"), Frames.Num(), Frames[Frames.Num() / 2], Frames[Frames.Num() * 95 / 100], Frames.Last(), Session.rideTime);
			FPlatformMisc::RequestExit(false);
			bFps = bBot = false;
		}
		return;
	}
	if (!bTest) { if (Session.phase == Phase::Done && Session.phaseTime < 1) StartRide(Wave.params.height, Side); return; }
	// Моменты съёмки: гребля, подъём, секунды на ногах и конец заезда
	static const double At[] = {0.05, 1.5, 4.2, 8, 12, 17};
	constexpr int32 Count = UE_ARRAY_COUNT(At);
	const bool bOver = Session.phase == Phase::Done || (Session.phase == Phase::Fall && Session.phaseTime > FallShot);
	if (bRise || bTube)
	{
		static const double Part[] = {0.03, 0.15, 0.30, 0.50, 0.72, 0.93};
		if (Shot == 0) { Shot = 1; RunTime = 0; }
		const bool bNow = bRise ? Shot <= 6 && Session.phase != Phase::Paddle && Surf.stance > Part[Shot - 1] : Shot <= 6 && Session.tubeBlend > 0.6 && RunTime > 0.8;
		if (bNow)
		{
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Shots/play%d.png"), Shot)), false, false);
			UE_LOG(LogCrest, Display, TEXT("CREST руки %d: стойка %.2f, труба %.2f, на ногах %.1f с"), Shot, Surf.stance, Session.tubeBlend, Session.rideTime);
			Shot++;
			RunTime = 0;
		}
		if (Shot < 90 && ((Shot > 6 && RunTime > 0.4) || bOver)) { FPlatformMisc::RequestExit(false); Shot = 99; }
		return;
	}
	const bool bPaddle = Shot == 0 && Session.phase == Phase::Paddle && Session.time > 2.5;
	if (bPaddle || (Shot > 0 && Shot <= Count && Session.rideTime > At[Shot - 1]) || (Shot > 0 && Shot < 99 && bOver))
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Shots/play%d.png"), Shot));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		UE_LOG(LogCrest, Display, TEXT("CREST shot %d: фаза %d причина %d, на ногах %.2f с, скорость %.1f м/с, высота %.2f H, стадия %.2f, полётов %.2f"), Shot, int32(Session.phase), int32(Session.reason), Session.rideTime, Surf.waterSpeed, Session.heightOnWave, Session.stage, Surf.airTime);
		Shot = bOver || Shot >= Count ? 99 : Shot + 1;
		RunTime = 0;
	}
	if (Shot == 99 && RunTime > 0.4) { FPlatformMisc::RequestExit(false); Shot = 100; }
}
