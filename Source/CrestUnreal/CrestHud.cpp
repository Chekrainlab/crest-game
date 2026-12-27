#include "CrestHud.h"
#include "CrestGame.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"

using namespace crest;

namespace
{
	const FLinearColor White(1, 1, 1, 0.96f), Soft(0.80f, 0.89f, 0.95f, 0.82f), Warm(1, 0.72f, 0.28f, 1), Dim(0.70f, 0.80f, 0.88f, 0.55f);
	constexpr float Edge = 110;

	/** Подставляет строки вместо %s по порядку: перевод выбирается на ходу, поэтому Printf не подходит */
	FString Fill(const TCHAR* Line, std::initializer_list<FString> Parts)
	{
		FString S = Line;
		for (const FString& One : Parts)
			if (const int32 At = S.Find(TEXT("%s"), ESearchCase::CaseSensitive); At != INDEX_NONE) S = S.Left(At) + One + S.Mid(At + 2);
		return S;
	}
	FString Whole(double V) { return FString::FromInt(int32(FMath::RoundToInt(V))); }
	FString Number(double V)
	{
		FString S = Whole(V);
		for (int32 i = S.Len() - 3; i > 0; i -= 3) S.InsertAt(i, TEXT(' '));
		return S;
	}
	FString Real(double V, bool bRussian)
	{
		FString S = FString::Printf(TEXT("%.1f"), V);
		if (S.EndsWith(TEXT(".0"))) S.LeftChopInline(2);
		if (bRussian) S.ReplaceCharInline(TEXT('.'), TEXT(','));
		return S;
	}
	FLinearColor Fade(FLinearColor C, float A) { C.A *= A; return C; }
}

float ACrestHud::Wide() const { return Canvas->SizeX / K; }

void ACrestHud::Text(const FString& Line, float X, float Y, int32 Size, const FLinearColor& Color, EAt At, const TCHAR* Weight)
{
	const FSlateFontInfo Font(Face, FMath::Max(7, FMath::RoundToInt(Size * K)), FName(Weight));
	float Px = X * K;
	if (At != EAt::Left)
	{
		const float W = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Line, Font).X;
		Px -= At == EAt::Center ? W / 2 : W;
	}
	FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(Px), FMath::RoundToFloat(Y * K)), FText::FromString(Line), Font, Color);
	Item.EnableShadow(FLinearColor(0, 0.02f, 0.05f, 0.55f * Color.A));
	Canvas->DrawItem(Item);
}

void ACrestHud::Box(float X, float Y, float W, float H, const FLinearColor& Color)
{
	FCanvasTileItem Item(FVector2D(X, Y) * K, FVector2D(W, H) * K, Color);
	Item.BlendMode = SE_BLEND_Translucent;
	Canvas->DrawItem(Item);
}

/** Тёмная вуаль, которая тает от From к To: текст читается, волна видна */
void ACrestHud::Shade(float From, float To, float Power)
{
	const FLinearColor Dark(0.004f, 0.018f, 0.04f, Power), Clear(0.004f, 0.018f, 0.04f, 0);
	const double A = From * K, B = To * K, H = Canvas->SizeY;
	Veil({A, 0}, {B, 0}, {A, H}, {B, H}, Dark, Clear, Dark, Clear);
}

void ACrestHud::Veil(FVector2D A, FVector2D B, FVector2D C, FVector2D D, FLinearColor Ca, FLinearColor Cb, FLinearColor Cc, FLinearColor Cd)
{
	auto Tri = [this](FVector2D P0, FVector2D P1, FVector2D P2, FLinearColor C0, FLinearColor C1, FLinearColor C2) {
		FCanvasTriangleItem T(P0, P1, P2, GWhiteTexture);
		T.TriangleList[0].V0_Color = C0; T.TriangleList[0].V1_Color = C1; T.TriangleList[0].V2_Color = C2;
		T.BlendMode = SE_BLEND_Translucent;
		Canvas->DrawItem(T);
	};
	Tri(A, B, C, Ca, Cb, Cc);
	Tri(B, D, C, Cb, Cd, Cc);
}

void ACrestHud::DrawHUD()
{
	Super::DrawHUD();
	P = Cast<ACrestSurfer>(GetOwningPawn());
	if (!P || !Canvas || !P->ShowsHud()) return;
	if (!Face) Face = LoadObject<UFont>(nullptr, TEXT("/Engine/EngineFonts/Roboto.Roboto"));
	if (!Face) return;
	K = Canvas->SizeY / 1080.f;
	if (const float Veil = P->Veil(); Veil > 0) Box(0, 0, Wide() + 1, 1081, FLinearColor(0.004f, 0.018f, 0.04f, Veil));
	if (!P->IsReady())
	{
		Text(P->L(TEXT("ГРЕБЕНЬ"), TEXT("CREST")), Wide() / 2, 420, 72, White, EAt::Center, TEXT("Light"));
		Text(P->L(TEXT("Готовлю волну. Первый запуск дольше обычного"), TEXT("Getting the wave ready. The first launch takes longer")), Wide() / 2, 570, 20, Soft, EAt::Center);
		return;
	}
	switch (P->Screen())
	{
	case EScreen::Play: Ride(); break;
	case EScreen::Main: Main(); break;
	case EScreen::Settings: Settings(); break;
	case EScreen::Pause: Pause(); break;
	case EScreen::Result: Result(); break;
	}
}

void ACrestHud::Items(float X, float Y, float ValueX, float Step)
{
	const TArray<FCrestItem>& List = P->Items();
	for (int32 i = 0; i < List.Num(); i++, Y += Step)
	{
		const FCrestItem& It = List[i];
		const bool bOn = i == P->FocusedItem();
		const FLinearColor C = bOn ? White : Soft;
		if (bOn) { Box(X - 26, Y - 7, ValueX + 330 - X, 48, FLinearColor(0.16f, 0.42f, 0.55f, 0.30f)); Box(X - 26, Y - 7, 4, 48, Warm); }
		Text(It.Label, X, Y, 23, C, EAt::Left, bOn ? TEXT("Bold") : TEXT("Regular"));
		if (!It.Value.IsEmpty())
		{
			Text(It.Value, ValueX + 145, Y, 23, C, EAt::Center);
			Text(TEXT("‹"), ValueX, Y - 2, 25, bOn ? Warm : Dim, EAt::Center);
			Text(TEXT("›"), ValueX + 290, Y - 2, 25, bOn ? Warm : Dim, EAt::Center);
		}
		else if (!It.Note.IsEmpty()) Text(It.Note, ValueX - 14, Y + 5, 17, Warm);
		P->Place(i, FBox2D(FVector2D(X - 26, Y - 9) * K, FVector2D(ValueX + 304, Y + Step - 9) * K), (ValueX + 145) * K);
	}
}

void ACrestHud::Main()
{
	Shade(0, 1180, 0.86f);
	Text(P->L(TEXT("ГРЕБЕНЬ"), TEXT("CREST")), Edge - 5, 96, 74, White, EAt::Left, TEXT("Light"));
	Text(P->L(TEXT("Одна большая волна"), TEXT("One big wave")), Edge, 218, 20, Soft);
	Items(Edge, 290, 480, 49);
	const TArray<FCrestItem>& List = P->Items();
	if (List.IsValidIndex(P->FocusedItem()) && !List[P->FocusedItem()].Value.IsEmpty()) Text(List[P->FocusedItem()].Note, Edge, 880, 18, Soft);
	const FCrestRecord& R = P->Saved().Records[P->Saved().Wave];
	const bool bRu = P->Saved().bRussian;
	FString Best = P->L(TEXT("На этой волне рекорда ещё нет"), TEXT("No record on this wave yet"));
	if (R.Score > 0) Best = Fill(P->L(TEXT("Рекорд: %s     скорость %s км/ч     труба %s с"), TEXT("Best: %s     speed %s km/h     tube %s s")), {Number(R.Score), Whole(R.Speed * 3.6), Real(R.Tube, bRu)});
	Text(Best, Edge, 800, 19, R.Score > 0 ? Warm : Soft);
	if (R.Contest > 0) Text(Fill(P->L(TEXT("Соревнование: %s"), TEXT("Contest: %s")), {Number(R.Contest)}), Edge, 834, 19, Warm);
	Text(P->L(TEXT("Стрелки или мышь: выбор     Enter: начать     F11: окно или весь экран"), TEXT("Arrows or mouse: choose     Enter: start     F11: window or full screen")), Edge, 990, 16, Dim);
}

void ACrestHud::Settings()
{
	Shade(0, 1180, 0.86f);
	Text(P->L(TEXT("Настройки"), TEXT("Settings")), Edge - 3, 150, 48, White, EAt::Left, TEXT("Light"));
	Items(Edge, 290, 480);
	const TArray<FCrestItem>& List = P->Items();
	if (List.IsValidIndex(P->FocusedItem())) Text(List[P->FocusedItem()].Note, Edge, 820, 18, Soft);
}

void ACrestHud::Pause()
{
	Shade(0, 1180, 0.86f);
	Text(P->L(TEXT("Пауза"), TEXT("Paused")), Edge - 3, 150, 48, White, EAt::Left, TEXT("Light"));
	Items(Edge, 290, 480);
	const TCHAR* Keys[][4] = {
		{TEXT("D / A"), TEXT("вверх и вниз по волне, когда едешь вправо (влево — наоборот)"), TEXT("D / A"), TEXT("up and down the wave when riding right (swapped when riding left)")},
		{TEXT("W / S"), TEXT("вес вперёд: быстрее; назад: нос не зароется"), TEXT("W / S"), TEXT("weight forward: faster; back: the nose stays up")},
		{TEXT("Пробел"), TEXT("грести, встать, присесть и оттолкнуться"), TEXT("Space"), TEXT("paddle, stand up, crouch and push off")},
		{TEXT("Shift"), TEXT("присесть и вести рукой по стенке, так едут в трубе"), TEXT("Shift"), TEXT("crouch with a hand in the wall, the way to ride a tube")},
		{TEXT("Мышь"), TEXT("повернуть камеру, правая кнопка возвращает её"), TEXT("Mouse"), TEXT("turn the camera, right button puts it back")},
		{TEXT("M / N"), TEXT("музыка и шум моря"), TEXT("M / N"), TEXT("music and sea sound")},
	};
	float Y = 640;
	for (auto& Row : Keys) { Text(P->L(Row[0], Row[2]), Edge, Y, 18, White, EAt::Left, TEXT("Bold")); Text(P->L(Row[1], Row[3]), Edge + 130, Y, 18, Soft); Y += 38; }
}

void ACrestHud::Result()
{
	Shade(0, 1180, 0.88f);
	const bool bRu = P->Saved().bRussian;
	if (P->Mode() == EMode::Tutorial)
	{
		Text(P->L(TEXT("Обучение пройдено"), TEXT("Tutorial complete")), Edge - 3, 150, 48, White, EAt::Left, TEXT("Light"));
		Text(P->L(TEXT("Ты умеешь всё, что нужно. Теперь попробуй проехать дольше"), TEXT("You know all you need. Now try to stay on for longer")), Edge, 250, 20, Soft);
		Text(P->L(TEXT("и повернуть у самого гребня: там больше очков."), TEXT("and turn right under the crest: that is where the points are.")), Edge, 282, 20, Soft);
		Items(Edge, 390, 480);
		return;
	}
	const Score& S = P->Tally();
	const bool bContest = P->Mode() == EMode::Contest, bLast = bContest && P->Round() == 2;
	Text(bLast ? P->L(TEXT("Соревнование окончено"), TEXT("Contest finished")) : P->EndText(), Edge - 2, 120, 40, White, EAt::Left, TEXT("Light"));
	Text(Number(bLast ? P->ContestTotal() : S.total), Edge - 6, 186, 92, White, EAt::Left, TEXT("Light"));
	const FString Under = bLast ? P->L(TEXT("очков за три волны"), TEXT("points over three waves")) : bContest ? Fill(P->L(TEXT("очков, волна %s из 3"), TEXT("points, wave %s of 3")), {Whole(P->Round() + 1)}) : FString(P->L(TEXT("очков"), TEXT("points")));
	Text(Under, Edge, 326, 20, Soft);
	if (P->IsRecord()) Text(P->L(TEXT("Новый рекорд!"), TEXT("New record!")), Edge + 300, 322, 24, Warm, EAt::Left, TEXT("Bold"));
	float Y = 388;
	auto Row = [&](const FString& Name, const FString& Value) { Text(Name, Edge, Y, 20, Soft); Text(Value, Edge + 330, Y, 20, White); Y += 38; };
	if (bLast) for (int32 i = 0; i < 3; i++) Row(Fill(P->L(TEXT("Волна %s"), TEXT("Wave %s")), {Whole(i + 1)}), Number(P->RoundScore(i)));
	Row(P->L(TEXT("Лучший трюк"), TEXT("Best trick")), S.best == Trick::None ? FString(P->L(TEXT("пока нет"), TEXT("none yet"))) : FString::Printf(TEXT("%s, %s"), P->TrickName(S.best), *Number(S.bestPoints)));
	Row(P->L(TEXT("На ногах"), TEXT("Time standing")), Real(P->Ride().rideTime, bRu) + P->L(TEXT(" с"), TEXT(" s")));
	Row(P->L(TEXT("В трубе"), TEXT("In the tube")), Real(S.tubeTime, bRu) + P->L(TEXT(" с"), TEXT(" s")));
	Row(P->L(TEXT("Скорость до"), TEXT("Top speed")), Whole(S.topSpeed * 3.6) + TEXT(" ") + P->L(TEXT("км/ч"), TEXT("km/h")));
	if (!bLast) Text(P->EndTip(), Edge, Y + 16, 19, Warm);
	Items(Edge, Y + 80, 480);
}

void ACrestHud::Ride()
{
	const Session& S = P->Ride();
	const bool bRu = P->Saved().bRussian, bPad = P->UsesPad(), bLesson = P->Mode() == EMode::Tutorial;
	const FLinearColor Dark(0.004f, 0.018f, 0.04f, 0.5f), Clear(0.004f, 0.018f, 0.04f, 0); // цифры читаются и на светлом небе
	const float W = Canvas->SizeX, H = 230 * K;
	Veil({0, 0}, {W, 0}, {0, H}, {W, H}, Dark, Dark, Clear, Clear);
	Text(Whole(P->Board().velocity.Len() * 3.6), 60, 40, 44, White, EAt::Left, TEXT("Light"));
	Text(P->L(TEXT("км/ч"), TEXT("km/h")), 62, 112, 17, Soft);
	if (S.inTube || P->TubeRecent()) Text(P->L(TEXT("Труба "), TEXT("Tube ")) + Real(P->Tally().tubeTime, bRu) + P->L(TEXT(" с"), TEXT(" s")), 62, 142, 19, Warm);
	if (!bLesson)
	{
		Text(Number(P->Tally().total), Wide() - 60, 40, 44, White, EAt::Right, TEXT("Light"));
		Text(P->Mode() == EMode::Contest ? Fill(P->L(TEXT("волна %s из 3"), TEXT("wave %s of 3")), {Whole(P->Round() + 1)}) : FString(P->L(TEXT("очки"), TEXT("points"))), Wide() - 62, 112, 17, Soft, EAt::Right);
	}
	else Text(Fill(P->L(TEXT("Приём %s из 6"), TEXT("Skill %s of 6")), {Whole(FMath::Min(6, int32(P->Lessons().lesson) + 1))}), Wide() - 62, 52, 22, White, EAt::Right);

	if (const FCrestPopup& T = P->Popup(); T.Age < 1.9f)
	{
		const float A = FMath::Clamp(T.Age / 0.12f, 0.f, 1.f) * FMath::Clamp((1.9f - T.Age) / 0.5f, 0.f, 1.f), Rise = 14 * (1 - FMath::Clamp(T.Age / 0.25f, 0.f, 1.f));
		Text(T.Name, Wide() / 2, 150 + Rise, 38, Fade(White, A), EAt::Center, TEXT("Bold"));
		if (T.Points > 0) Text(TEXT("+") + Number(T.Points), Wide() / 2, 214 + Rise, 28, Fade(Warm, A), EAt::Center, TEXT("Bold"));
	}

	const FString Act = bPad ? TEXT("A") : P->L(TEXT("ПРОБЕЛ"), TEXT("SPACE"));
	if (S.phase == Phase::Paddle)
	{
		if (S.canStand) Text(Fill(P->L(TEXT("%s: вставай!"), TEXT("%s: stand up!")), {Act}), Wide() / 2, 790, 40, Warm, EAt::Center, TEXT("Bold"));
		else if (!P->Pressed().action) Text(Fill(P->L(TEXT("Держи %s и греби, волна подходит сзади"), TEXT("Hold %s to paddle, the wave is coming from behind")), {Act}), Wide() / 2, 800, 25, White, EAt::Center);
		else Text(P->L(TEXT("Греби дальше и жди толчка волны"), TEXT("Keep paddling and wait for the push")), Wide() / 2, 800, 25, White, EAt::Center);
		return;
	}
	if (S.phase == Phase::Fall && S.phaseTime > 0.4) { Text(P->EndText(), Wide() / 2, 420, 36, White, EAt::Center, TEXT("Light")); return; }
	if (S.phase != Phase::Ride) return;
	if (bLesson)
	{
		const bool bRight = S.side > 0;
		const FString Up = bPad ? (bRight ? P->L(TEXT("Стик вправо"), TEXT("Stick right")) : P->L(TEXT("Стик влево"), TEXT("Stick left"))) : bRight ? TEXT("D") : TEXT("A");
		const FString Down = bPad ? (bRight ? P->L(TEXT("Стик влево"), TEXT("Stick left")) : P->L(TEXT("Стик вправо"), TEXT("Stick right"))) : bRight ? TEXT("A") : TEXT("D");
		FString Line, Why;
		switch (P->Lessons().lesson)
		{
		case Lesson::Climb: Line = Up + P->L(TEXT(": наклонись к волне и поднимись выше"), TEXT(": lean into the wave and climb")); Why = P->L(TEXT("Высота — это запас скорости"), TEXT("Height is speed in store")); break;
		case Lesson::Drop: Line = Down + P->L(TEXT(": поверни вниз"), TEXT(": turn down the face")); Why = P->L(TEXT("На спуске доска разгоняется"), TEXT("The board speeds up on the way down")); break;
		case Lesson::Pump: Line = Act + P->L(TEXT(": нажми и отпусти два раза"), TEXT(": press and release twice")); Why = P->L(TEXT("Присел и оттолкнулся — доска поехала быстрее"), TEXT("Crouch and push off to gain speed")); break;
		case Lesson::Crouch: Line = (bPad ? FString(TEXT("RT")) : FString(TEXT("SHIFT"))) + P->L(TEXT(": держи секунду, рука в стенке"), TEXT(": hold for a second, hand in the wall")); Why = P->L(TEXT("Так едут внутри трубы"), TEXT("This is how you ride inside a tube")); break;
		case Lesson::Done: Line = P->L(TEXT("Отлично, всё получилось!"), TEXT("Great, you did it all!")); break;
		default: break;
		}
		Text(Line, Wide() / 2, 790, 32, P->Lessons().lesson == Lesson::Done ? Warm : White, EAt::Center, TEXT("Bold"));
		Text(Why, Wide() / 2, 846, 20, Soft, EAt::Center);
	}
	else if (S.rideTime < 5 && P->Mode() == EMode::Free)
		Text(S.side > 0 ? P->L(TEXT("D: вверх по волне     A: вниз     ПРОБЕЛ: оттолкнуться     SHIFT: присесть     T: погода     B: доска     R: заново     Esc: пауза"), TEXT("D: up the wave     A: down     SPACE: push off     SHIFT: crouch     T: weather     B: board     R: restart     Esc: pause"))
			: P->L(TEXT("A: вверх по волне     D: вниз     ПРОБЕЛ: оттолкнуться     SHIFT: присесть     T: погода     B: доска     R: заново     Esc: пауза"), TEXT("A: up the wave     D: down     SPACE: push off     SHIFT: crouch     T: weather     B: board     R: restart     Esc: pause")),
			Wide() / 2, 1006, 17, Fade(Soft, FMath::Clamp(5 - S.rideTime, 0.0, 1.0)), EAt::Center);
}
