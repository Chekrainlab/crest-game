// Меню, режимы, очки заезда и уроки: всё, что решает, на каком экране игра и что засчитано.
#include "CrestGame.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

using namespace crest;

DEFINE_LOG_CATEGORY_STATIC(LogCrestMenu, Log, All);

// ---------------------------------------------------------------- Слова

const TCHAR* ACrestSurfer::TrickName(Trick T) const
{
	switch (T)
	{
	case Trick::Bottom: return L(TEXT("Поворот у подошвы"), TEXT("Bottom turn"));
	case Trick::Cutback: return L(TEXT("Катбэк"), TEXT("Cutback"));
	case Trick::Lip: return L(TEXT("Удар в гребень"), TEXT("Off the lip"));
	case Trick::Floater: return L(TEXT("Флоатер"), TEXT("Floater"));
	case Trick::Tube: return L(TEXT("Проезд в трубе"), TEXT("Tube ride"));
	case Trick::Air: return L(TEXT("Вылет"), TEXT("Air"));
	case Trick::Air180: return L(TEXT("Вылет 180"), TEXT("Air 180"));
	case Trick::Air360: return L(TEXT("Вылет 360"), TEXT("Air 360"));
	default: return TEXT("");
	}
}

const TCHAR* ACrestSurfer::EndText() const
{
	switch (Session.reason)
	{
	case EndReason::Lip: return L(TEXT("Накрыла губа волны"), TEXT("Caught by the lip"));
	case EndReason::Nose: return L(TEXT("Зарылся нос доски"), TEXT("Nose dive"));
	case EndReason::Balance: return L(TEXT("Потеряно равновесие"), TEXT("Lost balance"));
	case EndReason::Impact: return L(TEXT("Слишком жёсткий удар"), TEXT("Hard landing"));
	case EndReason::Lost: return L(TEXT("Волна ушла вперёд"), TEXT("The wave left you"));
	case EndReason::Missed: return L(TEXT("Волна прошла мимо"), TEXT("The wave passed by"));
	case EndReason::Exit: return L(TEXT("Вылет за волну"), TEXT("Out over the back"));
	case EndReason::Finish: return L(TEXT("Волна пройдена до конца!"), TEXT("Rode it to the end!"));
	default: return L(TEXT("Заезд окончен"), TEXT("Ride over"));
	}
}

const TCHAR* ACrestSurfer::EndTip() const
{
	switch (Session.reason)
	{
	case EndReason::Lip: return L(TEXT("Держись дальше от обрушения или приседай раньше."), TEXT("Keep further from the break or crouch earlier."));
	case EndReason::Nose: return L(TEXT("На крутом спуске переноси вес назад: клавиша S."), TEXT("Shift your weight back on steep drops: the S key."));
	case EndReason::Balance: return L(TEXT("Отпускай наклон, пока доска не легла на борт."), TEXT("Ease the lean before the board tips onto its side."));
	case EndReason::Impact: return L(TEXT("Перед приземлением отпусти наклон, доска выровняется."), TEXT("Let go of the lean before landing to level the board."));
	case EndReason::Lost: return L(TEXT("На ровной воде скорости нет: возвращайся на стенку."), TEXT("Flat water has no speed: go back to the face."));
	case EndReason::Missed: return L(TEXT("Греби, пока волна не поднимет хвост доски, потом вставай."), TEXT("Paddle until the wave lifts the tail, then stand up."));
	case EndReason::Exit: return L(TEXT("Поворачивай вниз, не доезжая до гребня."), TEXT("Turn down before you reach the crest."));
	default: return L(TEXT("Чистая работа."), TEXT("Clean work."));
	}
}

// ---------------------------------------------------------------- Экраны

void ACrestSurfer::Show(EScreen To)
{
	if (To == EScreen::Settings) Before = Shown;
	const bool bWasMenu = Shown != EScreen::Play;
	Shown = To;
	ScreenAge = 0;
	Focused = 0;
	Spots.Reset();
	BuildMenu();
	if (To == EScreen::Main && !Save.bLearned) Focused = Menu.IndexOfByPredicate([](const FCrestItem& I) { return I.Id == EItem::Tutorial; });
	if (APlayerController* C = Cast<APlayerController>(GetController()))
	{
		const bool bMenu = To != EScreen::Play;
		if (bMenu != bWasMenu || C->bShowMouseCursor != bMenu)
		{
			C->bShowMouseCursor = bMenu;
			if (bMenu) { FInputModeGameAndUI M; M.SetHideCursorDuringCapture(false); C->SetInputMode(M); }
			else C->SetInputMode(FInputModeGameOnly());
		}
		double X, Y;
		LastMouse = C->GetMousePosition(X, Y) ? FVector2D(X, Y) : FVector2D(-1, -1);
	}
	UE_LOG(LogCrestMenu, Display, TEXT("CREST экран %d режим %d"), int32(Shown), int32(Playing));
}

void ACrestSurfer::BuildMenu()
{
	Menu.Reset();
	auto Add = [this](EItem Id, const TCHAR* Label, const FString& Value = FString(), const FString& Tip = FString()) { Menu.Add({Id, Label, Value, Tip}); };
	auto Level = [](int32 V) { return FString::Printf(TEXT("%d"), V); };
	switch (Shown)
	{
	case EScreen::Main:
	{
		static const TCHAR* Ru[] = {TEXT("6 метров"), TEXT("7,5 метра"), TEXT("9 метров")};
		static const TCHAR* En[] = {TEXT("6 metres"), TEXT("7.5 metres"), TEXT("9 metres")};
		Add(EItem::Free, L(TEXT("На волну"), TEXT("Ride")));
		Add(EItem::Contest, L(TEXT("Соревнование, 3 волны"), TEXT("Contest, 3 waves")));
		Add(EItem::Tutorial, L(TEXT("Обучение"), TEXT("Tutorial")), FString(), Save.bLearned ? FString() : FString(L(TEXT("лучше начать отсюда"), TEXT("best place to start"))));
		static const TCHAR* SkyRu[] = {TEXT("солнечный день"), TEXT("закат"), TEXT("шторм, очки +25%")};
		static const TCHAR* SkyEn[] = {TEXT("sunny day"), TEXT("sunset"), TEXT("storm, points +25%")};
		Add(EItem::Weather, L(TEXT("Погода"), TEXT("Weather")), L(SkyRu[Save.Weather], SkyEn[Save.Weather]));
		Add(EItem::Wave, L(TEXT("Высота волны"), TEXT("Wave height")), L(Ru[Save.Wave], En[Save.Wave]));
		static const TCHAR* BoardRu[] = {TEXT("короткая"), TEXT("«рыба»"), TEXT("лонгборд")};
		static const TCHAR* BoardEn[] = {TEXT("shortboard"), TEXT("fish"), TEXT("longboard")};
		static const TCHAR* AboutRu[] = {TEXT("Короткая: ровная во всём, на ней проще всего учиться."), TEXT("«Рыба»: широкая и вертлявая. Поворачивает охотнее всех, но и опрокинуть её легче."), TEXT("Лонгборд: длинный и спокойный. Поворачивает не спеша, зато дольше держится на волне.")};
		static const TCHAR* AboutEn[] = {TEXT("Shortboard: good at everything and the easiest to learn on."), TEXT("Fish: wide and lively. The quickest to turn, and the easiest to tip over."), TEXT("Longboard: long and calm. Turns slowly but stays on the wave for longer.")};
		Add(EItem::Board, L(TEXT("Доска"), TEXT("Board")), L(BoardRu[Save.Board], BoardEn[Save.Board]), L(AboutRu[Save.Board], AboutEn[Save.Board]));
		Add(EItem::Side, L(TEXT("Куда ехать"), TEXT("Direction")), Save.Side > 0 ? L(TEXT("вправо"), TEXT("right")) : L(TEXT("влево"), TEXT("left")));
		Add(EItem::Language, L(TEXT("Язык"), TEXT("Language")), Save.bRussian ? TEXT("Русский") : TEXT("English"));
		Add(EItem::Settings, L(TEXT("Настройки"), TEXT("Settings")));
		Add(EItem::Quit, L(TEXT("Выйти из игры"), TEXT("Quit")));
		break;
	}
	case EScreen::Settings:
	{
		static const TCHAR* HelpRu[] = {TEXT("нет"), TEXT("обычная"), TEXT("полная")};
		static const TCHAR* HelpEn[] = {TEXT("off"), TEXT("normal"), TEXT("full")};
		static const TCHAR* FarRu[] = {TEXT("далеко"), TEXT("ближе"), TEXT("совсем близко")};
		static const TCHAR* FarEn[] = {TEXT("far"), TEXT("closer"), TEXT("very close")};
		Add(EItem::Assist, L(TEXT("Помощь в равновесии"), TEXT("Balance assist")), L(HelpRu[Save.Assist], HelpEn[Save.Assist]), L(TEXT("Чем больше помощь, тем труднее упасть. Действует со следующего заезда."), TEXT("More assist makes it harder to fall. Applies from the next ride.")));
		Add(EItem::Camera, L(TEXT("Камера"), TEXT("Camera")), L(FarRu[Save.Camera], FarEn[Save.Camera]), L(TEXT("Издалека волна кажется больше, вблизи лучше видно сёрфера."), TEXT("From afar the wave looks bigger, up close you see the surfer better.")));
		Add(EItem::Picture, L(TEXT("Картинка"), TEXT("Picture")), Save.bFast ? L(TEXT("быстрая"), TEXT("fast")) : L(TEXT("красивая"), TEXT("beautiful")), L(TEXT("Быстрая чуть мягче, зато плавнее на слабом компьютере."), TEXT("Fast is a little softer but smoother on a weaker computer.")));
		Add(EItem::Music, L(TEXT("Музыка"), TEXT("Music")), Level(Save.Music), L(TEXT("Клавиша M выключает и включает музыку прямо на волне."), TEXT("The M key switches the music off and on during a ride.")));
		Add(EItem::Sea, L(TEXT("Шум моря"), TEXT("Sea sound")), Level(Save.Sea), L(TEXT("Клавиша N выключает и включает море прямо на волне."), TEXT("The N key switches the sea off and on during a ride.")));
		Add(EItem::Mouse, L(TEXT("Скорость мыши"), TEXT("Mouse speed")), Level(Save.Mouse), L(TEXT("Насколько быстро мышь поворачивает камеру."), TEXT("How fast the mouse turns the camera.")));
		Add(EItem::Language, L(TEXT("Язык"), TEXT("Language")), Save.bRussian ? TEXT("Русский") : TEXT("English"));
		Add(EItem::Back, L(TEXT("Назад"), TEXT("Back")));
		break;
	}
	case EScreen::Pause:
		Add(EItem::Resume, L(TEXT("Продолжить"), TEXT("Resume")));
		Add(EItem::Again, Playing == EMode::Contest ? L(TEXT("Начать соревнование заново"), TEXT("Restart the contest")) : L(TEXT("Заново"), TEXT("Restart")));
		Add(EItem::Settings, L(TEXT("Настройки"), TEXT("Settings")));
		Add(EItem::ToMenu, L(TEXT("В меню"), TEXT("Main menu")));
		break;
	case EScreen::Result:
		if (Playing == EMode::Tutorial) Add(EItem::Free, L(TEXT("На волну"), TEXT("Ride")));
		else Add(EItem::Again, Playing == EMode::Free ? L(TEXT("Ещё волну"), TEXT("Another wave")) : Wave3 < 2 ? L(TEXT("Следующая волна"), TEXT("Next wave")) : L(TEXT("Ещё одно соревнование"), TEXT("Another contest")));
		Add(EItem::ToMenu, L(TEXT("В меню"), TEXT("Main menu")));
		break;
	default: break;
	}
	Focused = FMath::Clamp(Focused, 0, FMath::Max(0, Menu.Num() - 1));
}

void ACrestSurfer::Place(int32 Index, const FBox2D& Where, float ValueMiddle) const
{
	if (Spots.Num() <= Index) Spots.SetNum(Index + 1);
	Spots[Index] = {Where, ValueMiddle};
}

void ACrestSurfer::MenuInput(double Dt)
{
	const APlayerController* C = Cast<APlayerController>(GetController());
	if (!C || !Menu.Num()) return;
	ScreenAge += Dt;
	auto Hit = [C](std::initializer_list<FKey> Keys) { for (const FKey& K : Keys) if (C->WasInputKeyJustPressed(K)) return true; return false; };
	const EScreen Now = Shown;
	const int32 Move = Hit({EKeys::Down, EKeys::S, EKeys::Gamepad_DPad_Down}) - Hit({EKeys::Up, EKeys::W, EKeys::Gamepad_DPad_Up});
	if (Move) Focused = (Focused + Move + Menu.Num()) % Menu.Num();
	const bool bValue = !Menu[Focused].Value.IsEmpty();
	const int32 Side1 = Hit({EKeys::Right, EKeys::D, EKeys::Gamepad_DPad_Right}) - Hit({EKeys::Left, EKeys::A, EKeys::Gamepad_DPad_Left});
	if (Side1 && bValue) { Shift(Menu[Focused].Id, Side1); return; }

	double X, Y;
	if (C->GetMousePosition(X, Y))
	{
		const FVector2D At(X, Y);
		const bool bMoved = !At.Equals(LastMouse, 0.5), bClick = Hit({EKeys::LeftMouseButton});
		LastMouse = At;
		if (bMoved || bClick) for (int32 i = 0; i < Spots.Num() && i < Menu.Num(); i++)
		{
			if (!Spots[i].Box.IsInside(At)) continue;
			Focused = i;
			if (!bClick) break;
			// По подписи и правой половине значения — вперёд, по левой половине — назад
			if (Menu[i].Value.IsEmpty()) Press(Menu[i].Id);
			else Shift(Menu[i].Id, X < Spots[i].Middle && X > Spots[i].Middle - 0.9 * (Spots[i].Box.Max.X - Spots[i].Middle) ? -1 : 1);
			return;
		}
	}
	if (Hit({EKeys::Escape, EKeys::Gamepad_FaceButton_Right}))
	{
		if (Now == EScreen::Settings) Press(EItem::Back);
		else if (Now == EScreen::Pause) Press(EItem::Resume);
		else if (Now == EScreen::Result) Press(EItem::ToMenu);
		return;
	}
	if (Hit({EKeys::Gamepad_Special_Right}) && Now == EScreen::Pause) { Press(EItem::Resume); return; }
	if (Now == EScreen::Result && ScreenAge > 0.3 && Hit({EKeys::R}) && Playing != EMode::Tutorial) { Press(EItem::Again); return; }
	// В конце заезда игрок ещё жмёт Пробел: первые полсекунды он ничего не выбирает
	if (Hit({EKeys::Enter, EKeys::SpaceBar, EKeys::Gamepad_FaceButton_Bottom}) && (Now != EScreen::Result || ScreenAge > 0.6))
	{
		if (Menu[Focused].Value.IsEmpty()) Press(Menu[Focused].Id); else Shift(Menu[Focused].Id, 1);
	}
}

void ACrestSurfer::Press(EItem Id)
{
	Sound->Synth.Chime(0);
	switch (Id)
	{
	case EItem::Free: Play(EMode::Free); break;
	case EItem::Contest: Play(EMode::Contest); break;
	case EItem::Tutorial: Play(EMode::Tutorial); break;
	case EItem::Settings: Show(EScreen::Settings); break;
	case EItem::Quit: FPlatformMisc::RequestExit(false); break;
	case EItem::Back:
	{
		Save.Store();
		Show(Before);
		const int32 At = Menu.IndexOfByPredicate([](const FCrestItem& I) { return I.Id == EItem::Settings; });
		Focused = FMath::Max(0, At);
		break;
	}
	case EItem::Resume: Show(EScreen::Play); break;
	case EItem::Again:
		if (Shown == EScreen::Result && Playing == EMode::Contest && Wave3 < 2) { Wave3++; Launch(); Show(EScreen::Play); }
		else Play(Playing);
		break;
	case EItem::ToMenu: ToMenu(); break;
	default: break;
	}
}

void ACrestSurfer::Shift(EItem Id, int32 By)
{
	auto Turn = [By](int32& V, int32 Count) { V = (V + By + Count) % Count; };
	switch (Id)
	{
	case EItem::Weather: Turn(Save.Weather, 3); Launch(); break;
	case EItem::Wave: Turn(Save.Wave, 3); Launch(); break;
	case EItem::Board: Turn(Save.Board, 3); Launch(); break;
	case EItem::Side: Save.Side = -Save.Side; Launch(); break;
	case EItem::Language: Save.bRussian = !Save.bRussian; break;
	case EItem::Assist: Turn(Save.Assist, 3); break;
	case EItem::Camera: Turn(Save.Camera, 3); break;
	case EItem::Picture: Save.bFast = !Save.bFast; break;
	case EItem::Music: Save.Music = FMath::Clamp(Save.Music + By, 0, 10); bNoMusic = false; break;
	case EItem::Sea: Save.Sea = FMath::Clamp(Save.Sea + By, 0, 10); bMute = false; break;
	case EItem::Mouse: Save.Mouse = FMath::Clamp(Save.Mouse + By, 1, 10); break;
	default: return;
	}
	ApplySettings();
	Save.Store();
	BuildMenu();
	UE_LOG(LogCrestMenu, Display, TEXT("CREST настройка %d: погода %d волна %d сторона %d русский %d помощь %d камера %d быстро %d музыка %d море %d доска %d"), int32(Id), Save.Weather, Save.Wave, Save.Side, Save.bRussian, Save.Assist, Save.Camera, Save.bFast, Save.Music, Save.Sea, Save.Board);
}

void ACrestSurfer::ApplySettings()
{
	static const double Zoom[] = {1, 0.75, 0.55};
	Camera.zoom = Zoom[Save.Camera];
	if (IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
		if (const float Want = Save.bFast ? 67.f : NormalPicture; V->GetFloat() != Want) V->Set(Want, ECVF_SetByCode);
}

// ---------------------------------------------------------------- Режимы

void ACrestSurfer::ToMenu()
{
	Playing = EMode::Free;
	Show(EScreen::Main);
	Launch();
}

void ACrestSurfer::Play(EMode How)
{
	Playing = How;
	Wave3 = 0;
	Rounds[0] = Rounds[1] = Rounds[2] = 0;
	Tutor.Reset();
	Show(EScreen::Play);
	Launch();
}

/** Новый заезд для нынешнего экрана: игрок, урок на малой волне или показ за меню */
void ACrestSurfer::Launch()
{
	static const double Help[] = {0, 0.5, 1};
	const bool bLesson = !IsDemo() && Playing == EMode::Tutorial;
	bRecord = false;
	StartRide(bLesson ? 6 : Save.Height(), Save.Side);
	Surf.tuning.assist = IsDemo() ? 0.5 : bLesson ? FMath::Max(0.8, Help[Save.Assist]) : Help[Save.Assist];
}

void ACrestSurfer::FinishRide()
{
	Score.Close();
	if (Playing == EMode::Tutorial) Save.bLearned = true;
	else
	{
		FCrestRecord& R = Save.Records[Save.Wave];
		const int32 Got = FMath::RoundToInt(Score.total);
		bRecord = Got > R.Score;
		R.Score = FMath::Max(R.Score, Got);
		R.Tube = FMath::Max(R.Tube, Score.tubeTime);
		R.Speed = FMath::Max(R.Speed, Score.topSpeed);
		if (Playing == EMode::Contest)
		{
			Rounds[Wave3] = Got;
			if (Wave3 == 2)
			{
				const int32 Sum = FMath::RoundToInt(ContestTotal());
				bRecord = Sum > R.Contest;
				R.Contest = FMath::Max(R.Contest, Sum);
			}
		}
	}
	Save.Store();
	UE_LOG(LogCrestMenu, Display, TEXT("CREST итог: %.0f очков, трюков %d, труба %.1f с, рекорд %d"), Score.total, Score.tricks, Score.tubeTime, int32(bRecord));
	Show(EScreen::Result);
}

void ACrestSurfer::Announce(const FString& Name, double Points)
{
	Note.Name = Name;
	Note.Points = Points;
	Note.Age = 0;
}

/** Каждый шаг физики: трюки и уроки */
void ACrestSurfer::Judge(double Dt)
{
	WaveSample At;
	Wave.Sample(Surf.position, Time, At);
	for (const TrickDetector::Found& F : Detector.Update(Dt, Surf, Session, At.u))
	{
		const double Got = Score.Add(F.id, F.quality);
		const bool bBig = F.id == Trick::Lip || F.id >= Trick::Tube;
		UE_LOG(LogCrestMenu, Display, TEXT("CREST трюк %s +%.0f"), TrickName(F.id), Got);
		if (Shown != EScreen::Play || bBot || Got < 1 || Playing == EMode::Tutorial) continue;
		Announce(TrickName(F.id), Got);
		Sound->Synth.Chime(bBig ? 7 : 3);
		if (bBig) SlowLeft = 0.75;
	}
	if (Shown == EScreen::Play && !bBot && Playing == EMode::Tutorial && Tutor.Update(Dt, Session, Input))
	{
		static const TCHAR* Ru[] = {TEXT("Волна поймана"), TEXT("Стоишь!"), TEXT("Высота набрана"), TEXT("Хороший спуск"), TEXT("Разгон есть"), TEXT("Отлично!")};
		static const TCHAR* En[] = {TEXT("Wave caught"), TEXT("You are up!"), TEXT("Nice climb"), TEXT("Good drop"), TEXT("Faster!"), TEXT("Great!")};
		const int32 Done = FMath::Clamp(int32(Tutor.lesson) - 1, 0, 5);
		Announce(L(Ru[Done], En[Done]), 0);
		Sound->Synth.Chime(4);
		UE_LOG(LogCrestMenu, Display, TEXT("CREST урок %d"), int32(Tutor.lesson));
	}
}

/** Каждый кадр: замедление на трюках, конец заезда, повтор показа за меню */
void ACrestSurfer::Follow(double Dt)
{
	Curtain = FMath::Max(0.f, Curtain - float(Dt));
	Note.Age += Dt;
	TubeShown = Session.inTube ? 2 : FMath::Max(0.0, TubeShown - Dt);
	if (bBot) return;
	SlowLeft = FMath::Max(0.0, SlowLeft - Dt);
	const double Want = Shown == EScreen::Play && (SlowLeft > 0 || Detector.flying) ? 0.6 : 1;
	Slow += (Want - Slow) * (1 - FMath::Exp(-Dt / 0.12));
	const bool bOver = Session.phase == Phase::Done || (Session.phase == Phase::Fall && Session.phaseTime > 1.6);
	if (IsDemo()) { if (bOver && (EndWait += Dt) > 0.6) Launch(); }
	else if (Shown == EScreen::Play)
	{
		const bool bTaught = Playing == EMode::Tutorial && Tutor.lesson == Lesson::Done;
		if (!bTaught && !bOver) return;
		EndWait += Dt;
		if (bTaught) { if (EndWait > 1.8) FinishRide(); }
		else if (EndWait > (Session.phase == Phase::Fall ? 0.2 : 0.9)) { if (Playing == EMode::Tutorial) Launch(); else FinishRide(); }
	}
}

// ---------------------------------------------------------------- Проверка: -CrestUi обходит все экраны и снимает их

void ACrestSurfer::RunUi(double FrameDt)
{
	if (!bReady) return;
	UiTime += FrameDt;
	auto Next = [this] { UiStep++; UiTime = 0; };
	auto Snap = [this](const TCHAR* Name) {
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / FString::Printf(TEXT("Shots/ui_%s.png"), Name)), false, false);
		UE_LOG(LogCrestMenu, Display, TEXT("CREST снимок %s"), Name);
	};
	auto After = [&](double Wait, const TCHAR* Name) { if (UiTime < Wait) return false; Snap(Name); Next(); return true; };
	switch (UiStep)
	{
	case 0: Save.bRussian = true; Save.bLearned = false; Save.Wave = 2; Save.Side = 1; ToMenu(); Next(); break;
	case 1: After(7.5, TEXT("1main_ru")); break;
	case 2: if (UiTime > 0.1) { Save.bRussian = false; Save.bLearned = true; Save.Weather = 2; Save.Board = 2; ToMenu(); Focused = 5; Next(); } break;
	case 3: After(5, TEXT("2main_en")); break;
	case 4: if (UiTime > 0.1) { Save.bRussian = true; Show(EScreen::Settings); Next(); } break;
	case 5: After(0.2, TEXT("3settings")); break;
	case 6: if (UiTime > 0.1) { Press(EItem::Back); Save.Weather = 1; Save.Board = 1; Play(EMode::Free); Next(); } break;
	case 7: if (Session.canStand) After(0, TEXT("4stand")); break;
	case 8: if (Note.Age > 0.4 && Note.Age < 1) After(0, TEXT("5trick")); else if (Shown == EScreen::Result) Next(); break;
	case 9: if (UiTime > 0.1) { Show(EScreen::Pause); Next(); } break;
	case 10: After(0.2, TEXT("6pause")); break;
	case 11: if (UiTime > 0.1) { Press(EItem::Resume); Next(); } break;
	case 12: if (Session.phase == Phase::Ride && Session.rideTime > 8.5) Session.Fall(EndReason::Nose); if (Shown == EScreen::Result) After(0.5, TEXT("7result")); break;
	case 13: if (UiTime > 0.1) { Play(EMode::Contest); Next(); } break;
	case 14: // три настоящие волны подряд, каждая обрывается падением
		if (Session.phase == Phase::Ride && Session.rideTime > 1.5 + 1.5 * Wave3) Session.Fall(EndReason::Balance);
		if (Shown == EScreen::Result) { if (Wave3 < 2) Press(EItem::Again); else Next(); }
		break;
	case 15: After(0.3, TEXT("8contest")); break;
	case 16: if (UiTime > 0.1) { Play(EMode::Tutorial); Next(); } break;
	case 17: if (Session.rideTime > 1) After(0, TEXT("9lesson")); break;
	case 18: if (UiTime > 0.1) { while (Tutor.lesson != Lesson::Done) Tutor.lesson = Lesson(int32(Tutor.lesson) + 1); Next(); } break;
	case 19: if (Shown == EScreen::Result) After(0.3, TEXT("a_learned")); break;
	case 20: if (UiTime > 0.5) { UE_LOG(LogCrestMenu, Display, TEXT("CREST экраны пройдены")); FPlatformMisc::RequestExit(false); Next(); } break;
	default: break;
	}
}
