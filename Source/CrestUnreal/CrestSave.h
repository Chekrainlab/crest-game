#pragma once
#include "CoreMinimal.h"

/** Рекорды одной волны */
struct FCrestRecord { int32 Score = 0, Contest = 0; double Tube = 0, Speed = 0; };

/** Настройки и рекорды. Обычный текстовый файл с запасной копией: выключение света посреди записи его не портит */
struct FCrestSave
{
	static constexpr int32 Usual = 7; // громкость, при которой всё звучит как задумано
	bool bRussian = true, bLearned = false, bFast = false;
	int32 Weather = 0, Wave = 2, Side = 1, Assist = 1, Camera = 0, Music = Usual, Sea = Usual, Mouse = 5, Board = 0;
	FCrestRecord Records[3];

	double Height() const { static const double H[] = {6, 7.5, 9}; return H[Wave]; }
	void Load(const FString& Path);
	void Store() const;
private:
	FString File;
	bool Parse(const FString& Text);
};
