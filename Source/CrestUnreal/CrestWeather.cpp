#include "CrestWeather.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogCrestWeather, Display, All);

namespace
{
	const FVector RainBox(26, 26, 18); // то же число в Shaders/Weather.ush
	const FName Cover(TEXT("Cloud_GlobalCoverage")), Density(TEXT("Cloud_GlobalDensity")), StormName(TEXT("StormClouds"));

	template <class T> T* First(UWorld* World)
	{
		for (TActorIterator<AActor> It(World); It; ++It) if (T* C = It->FindComponentByClass<T>()) return C;
		return nullptr;
	}
	/** Направление на солнце в осях игры (x — к берегу, y — вверх, z — вдоль гребня) → поворот источника */
	FRotator SunFrom(double X, double Y, double Z) { return (-FVector(X, Z, Y)).Rotation(); }
}

void FCrestWeather::Find(AActor* Owner)
{
	UWorld* World = Owner->GetWorld();
	Sun = First<UDirectionalLightComponent>(World);
	Sky = First<USkyLightComponent>(World);
	Fog = First<UExponentialHeightFogComponent>(World);
	Clouds = First<UVolumetricCloudComponent>(World);
	for (TActorIterator<APostProcessVolume> It(World); It; ++It) Film = *It;
	if (Sun.IsValid()) { Day.Sun = Sun->GetComponentRotation(); Day.Power = Sun->Intensity; Day.Warmth = Sun->Temperature; }
	if (Sky.IsValid()) Day.Sky = Sky->Intensity;
	if (Fog.IsValid()) { Day.Fog = Fog->FogDensity; Day.Falloff = Fog->FogHeightFalloff; }
	if (Film.IsValid()) Day.Exposure = Film->Settings.AutoExposureBias;
	if (Clouds.IsValid() && Clouds->GetMaterial())
	{
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Clouds->GetMaterial(), Owner);
		M->GetScalarParameterValue(Cover, Day.Cover);
		M->GetScalarParameterValue(Density, Day.Density);
		M->GetScalarParameterValue(StormName, Day.Storm);
		Day.Base = Clouds->LayerBottomAltitude;
		Clouds->SetMaterial(M);
		CloudLook = M;
	}
	// Свет вспышки: без теней, поэтому почти ничего не стоит
	UDirectionalLightComponent* L = NewObject<UDirectionalLightComponent>(Owner);
	L->SetMobility(EComponentMobility::Movable);
	L->SetUsingAbsoluteRotation(true);
	L->SetCastShadows(false);
	L->SetAtmosphereSunLight(false);
	L->SetLightColor(FLinearColor(0.62f, 0.74f, 1));
	L->SetIntensity(0);
	L->ForwardShadingPriority = -1;
	L->SetupAttachment(Owner->GetRootComponent());
	L->RegisterComponent();
	L->SetVisibility(false);
	Flash = L;
	UStaticMeshComponent* B = NewObject<UStaticMeshComponent>(Owner);
	B->SetMobility(EComponentMobility::Movable);
	B->SetUsingAbsoluteLocation(true);
	B->SetUsingAbsoluteRotation(true);
	B->SetUsingAbsoluteScale(true);
	B->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	B->SetCastShadow(false);
	B->bAffectDynamicIndirectLighting = false;
	B->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Plane.Plane")));
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Mat/M_Bolt.M_Bolt")))
	{
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(M, Owner);
		B->SetMaterial(0, D);
		BoltLook = D;
	}
	B->SetupAttachment(Owner->GetRootComponent());
	B->RegisterComponent();
	B->SetVisibility(false);
	Bolt = B;
}

void FCrestWeather::Set(EWeather To, double RideSide)
{
	Kind = To;
	FLook L = Day;
	if (To == EWeather::Sunset)
	{
		L.Sun = SunFrom(-0.42, 0.095, RideSide * 0.90);
		L.Power = 15;
		L.Warmth = 4700;
		L.Sky = 1.9f;
		L.Fog = Day.Fog * 1.5f;
		L.Exposure = Day.Exposure + 0.8f;
		L.Cover = Day.Cover + 0.06f;
		L.Gain = FLinearColor(1.05f, 0.985f, 1.02f);
		L.Saturation = FLinearColor(1.14f, 1.14f, 1.14f);
	}
	else if (To == EWeather::Storm)
	{
		L.Sun = SunFrom(-0.60, 0.62, RideSide * 0.35);
		L.Power = 4;
		L.Warmth = 7200;
		L.Sky = 2.1f;
		L.Fog = Day.Fog * 3;
		L.Falloff = Day.Falloff * 0.7f;
		L.Exposure = Day.Exposure + 0.55f;
		L.Cover = 0.18f;
		L.Density = 0.03f;
		L.Storm = 1;
		L.Base = 0.9f;
		L.Gain = FLinearColor(0.95f, 1.03f, 0.97f); // без сиреневого оттенка
		L.Saturation = FLinearColor(0.72f, 0.78f, 0.66f);
		L.Contrast = FLinearColor(1.05f, 1.05f, 1.05f);
	}
	if (Sun.IsValid()) { Sun->SetWorldRotation(L.Sun); Sun->SetIntensity(L.Power); Sun->SetTemperature(L.Warmth); }
	if (Sky.IsValid()) Sky->SetIntensity(L.Sky);
	if (Fog.IsValid()) { Fog->SetFogDensity(L.Fog); Fog->SetFogHeightFalloff(L.Falloff); }
	if (Clouds.IsValid()) Clouds->SetLayerBottomAltitude(L.Base);
	if (CloudLook.IsValid())
	{
		CloudLook->SetScalarParameterValue(Cover, L.Cover);
		CloudLook->SetScalarParameterValue(Density, L.Density);
		CloudLook->SetScalarParameterValue(StormName, L.Storm);
	}
	if (Film.IsValid())
	{
		FPostProcessSettings& F = Film->Settings;
		F.bOverride_AutoExposureBias = F.bOverride_ColorGain = F.bOverride_ColorSaturation = F.bOverride_ColorContrast = true;
		F.AutoExposureBias = L.Exposure;
		F.ColorGain = FVector4(L.Gain.R, L.Gain.G, L.Gain.B, 1);
		F.ColorSaturation = FVector4(L.Saturation.R, L.Saturation.G, L.Saturation.B, 1);
		F.ColorContrast = FVector4(L.Contrast.R, L.Contrast.G, L.Contrast.B, 1);
	}
	NextStrike = 3.5;
	Age = 100;
	Wait = -1;
	Bright = 0;
	if (Flash.IsValid()) Flash->SetVisibility(false);
	if (Bolt.IsValid()) Bolt->SetVisibility(false);
}

void FCrestWeather::Strike(const FVector& Eye, const FVector& View)
{
	// Бьёт над морем, чаще там, куда смотрит камера
	const double Ahead = FMath::Atan2(View.Y, View.X) + Dice.FRandRange(-0.42f, 0.42f);
	Far = Dice.FRandRange(900, 2600);
	const FVector To(FMath::Cos(Ahead), FMath::Sin(Ahead), 0), Across(-To.Y, To.X, 0);
	const double Tall = 1150, Broad = 900;
	if (Bolt.IsValid())
	{
		Bolt->SetWorldTransform(FTransform(FRotationMatrix::MakeFromXY(Across, FVector(0, 0, -1)).ToQuat(), FVector(Eye.X, Eye.Y, 0) + To * Far * 100 + FVector(0, 0, Tall * 50), FVector(Broad, Tall, 1)));
		if (BoltLook.IsValid()) BoltLook->SetScalarParameterValue(TEXT("Seed"), FMath::Floor(Dice.FRandRange(1, 900)));
	}
	if (Flash.IsValid()) Flash->SetWorldRotation((-To * 0.8 - FVector(0, 0, 0.6)).Rotation());
	Age = 0;
	Wait = FMath::Clamp(Far / 343, 2.2, 6.0);
	NextStrike = Dice.FRandRange(8, 17);
	UE_LOG(LogCrestWeather, Display, TEXT("CREST молния: %.0f м, гром через %.1f с"), Far, Wait);
}

void FCrestWeather::Tick(double Dt, const FVector& Eye, const FVector& View, const FVector& CameraMove)
{
	if (Kind != EWeather::Storm || Dt <= 0) return;
	// Дождь несёт ветром с берега; капли стоят в мире, а мимо камеры проносятся
	const FVector Drop(-5.0, 1.5, -11.0);
	Fall = Drop - CameraMove;
	Drift += Fall * Dt;
	for (int32 i = 0; i < 3; i++) Drift[i] = FMath::Fmod(Drift[i], RainBox[i]);
	if ((NextStrike -= Dt) <= 0) Strike(Eye, View);
	Age += Dt;
	if (Wait > 0 && (Wait -= Dt) <= 0 && OnThunder)
	{
		OnThunder(FMath::Clamp(1.25 - Far / 2600, 0.3, 0.9));
		UE_LOG(LogCrestWeather, Display, TEXT("CREST гром"));
	}
	// Два-три мягких всплеска и плавный спад, без резкого мигания
	const double T = Age, Rise = FMath::Min(1.0, T / 0.05);
	Bright = bHoldFlash ? 0.8f : T > 1.2 ? 0 : float(Rise * (FMath::Exp(-T * 6) + 0.55 * FMath::Exp(-FMath::Square((T - 0.24) / 0.07)) + 0.25 * FMath::Exp(-FMath::Square((T - 0.46) / 0.1))));
	const bool bLit = Bright > 0.01f;
	if (Flash.IsValid()) { Flash->SetVisibility(bLit); if (bLit) Flash->SetIntensity(3.5f * Bright * float(FMath::Clamp(1500 / Far, 0.6, 1.3))); }
	if (Bolt.IsValid()) { Bolt->SetVisibility(bLit); if (bLit && BoltLook.IsValid()) BoltLook->SetScalarParameterValue(TEXT("Power"), 7 * Bright); }
}

void FCrestWeather::Write(FVector4f* Row) const
{
	Row[25] = FVector4f(Kind == EWeather::Storm, Kind == EWeather::Sunset, Rain(), Bright);
	Row[26] = FVector4f(Drift.X, Drift.Y, Drift.Z, 0);
	Row[27] = FVector4f(Fall.X, Fall.Y, Fall.Z, 0);
}
