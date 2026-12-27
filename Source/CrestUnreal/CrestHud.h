#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "CrestHud.generated.h"

class ACrestSurfer;
class UFont;

/** Всё, что нарисовано поверх игры: скорость, очки, подсказки, меню, пауза, итоги */
UCLASS()
class ACrestHud : public AHUD
{
	GENERATED_BODY()
public:
	virtual void DrawHUD() override;
private:
	enum class EAt { Left, Center, Right };
	/** Canvas рисует только шрифты-ассеты: с шрифтом из FCoreStyle текст молча пропадает */
	UPROPERTY() TObjectPtr<UFont> Face;
	float K = 1; // пикселей в одной единице макета высотой 1080
	const ACrestSurfer* P = nullptr;

	float Wide() const;
	void Text(const FString& Line, float X, float Y, int32 Size, const FLinearColor& Color, EAt At = EAt::Left, const TCHAR* Weight = TEXT("Regular"));
	void Box(float X, float Y, float W, float H, const FLinearColor& Color);
	void Shade(float From, float To, float Power);
	/** Прямоугольник с цветом в каждом углу: A B сверху, C D снизу */
	void Veil(FVector2D A, FVector2D B, FVector2D C, FVector2D D, FLinearColor Ca, FLinearColor Cb, FLinearColor Cc, FLinearColor Cd);
	void Ride();
	void Items(float X, float Y, float ValueX, float Step = 56);
	void Main();
	void Settings();
	void Pause();
	void Result();
};
