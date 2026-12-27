#pragma once
#include "CoreMinimal.h"

class UDirectionalLightComponent;
class UExponentialHeightFogComponent;
class UMaterialInstanceDynamic;
class USkyLightComponent;
class USkyAtmosphereComponent;
class UStaticMeshComponent;
class UVolumetricCloudComponent;
class APostProcessVolume;

enum class EWeather : uint8 { Day, Sunset, Storm };

/**
 * Погода: солнце, тучи, туман, плёнка, дождь и молнии. День — ровно то, что собрано в уровне Scripts/build.py,
 * остальное меняется поверх него на ходу. Воде, брызгам и дождю погода передаётся через строку State, см. Shaders/Weather.ush.
 */
struct FCrestWeather
{
	EWeather Kind = EWeather::Day;
	/** Раскаты: громкость и через сколько секунд после вспышки */
	TFunction<void(double Power)> OnThunder;
	/** Проверка: вспышка не гаснет */
	bool bHoldFlash = false;

	void Find(AActor* Owner);
	/** RideSide: +1 едут вправо. Закатное солнце стоит в той стороне, куда едут */
	void Set(EWeather To, double RideSide);
	/** View — куда смотрит камера, CameraMove — её скорость, м/с, оси сцены */
	void Tick(double Dt, const FVector& Eye, const FVector& View, const FVector& CameraMove);
	/** Строки 25–27 текстуры State */
	void Write(FVector4f* Row) const;

	double Wind() const { return Kind == EWeather::Storm ? 9 : 3; }
	double Bonus() const { return Kind == EWeather::Storm ? 1.25 : 1; }
	double Rain() const { return Kind == EWeather::Storm ? 1 : 0; }

private:
	struct FLook
	{
		FRotator Sun; float Power = 0, Warmth = 0, Sky = 0, Fog = 0, Falloff = 0, Exposure = 0, Cover = 0, Density = 0, Storm = 0, Base = 0;
		FLinearColor Gain = FLinearColor::White, Saturation = FLinearColor::White, Contrast = FLinearColor::White;
	};
	FLook Day;
	TWeakObjectPtr<UDirectionalLightComponent> Sun, Flash;
	TWeakObjectPtr<USkyLightComponent> Sky;
	TWeakObjectPtr<UExponentialHeightFogComponent> Fog;
	TWeakObjectPtr<UVolumetricCloudComponent> Clouds;
	TWeakObjectPtr<UMaterialInstanceDynamic> CloudLook, BoltLook;
	TWeakObjectPtr<APostProcessVolume> Film;
	TWeakObjectPtr<UStaticMeshComponent> Bolt;
	FRandomStream Dice{1207};
	FVector Drift = FVector::ZeroVector, Fall = FVector::ZeroVector;
	double NextStrike = 4, Age = 100, Wait = -1, Far = 1;
	float Bright = 0;

	void Strike(const FVector& Eye, const FVector& View);
};
