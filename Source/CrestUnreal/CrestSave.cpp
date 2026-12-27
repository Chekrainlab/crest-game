#include "CrestSave.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/FileHelper.h"

bool FCrestSave::Parse(const FString& Text)
{
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	if (Lines.Num() < 2 || Lines.Last().TrimStartAndEnd() != TEXT("end")) return false; // файл записан не до конца
	TMap<FString, FString> Map;
	for (const FString& L : Lines) { FString K, V; if (L.Split(TEXT("="), &K, &V)) Map.Add(K.TrimStartAndEnd(), V.TrimStartAndEnd()); }
	auto Int = [&Map](const FString& Key, int32& Out, int32 Lo, int32 Hi) { if (const FString* V = Map.Find(Key); V && V->IsNumeric()) Out = FMath::Clamp(FCString::Atoi(**V), Lo, Hi); };
	auto Flag = [&Int](const TCHAR* Key, bool& Out) { int32 V = Out; Int(Key, V, 0, 1); Out = V != 0; };
	auto Real = [&Map](const FString& Key, double& Out) { if (const FString* V = Map.Find(Key); V && V->IsNumeric()) Out = FMath::Clamp(FCString::Atod(**V), 0.0, 1000.0); };
	Flag(TEXT("russian"), bRussian); Flag(TEXT("learned"), bLearned); Flag(TEXT("fast"), bFast);
	Int(TEXT("weather"), Weather, 0, 2);
	Int(TEXT("wave"), Wave, 0, 2); Int(TEXT("side"), Side, -1, 1); if (Side == 0) Side = 1;
	Int(TEXT("assist"), Assist, 0, 2); Int(TEXT("camera"), Camera, 0, 2);
	Int(TEXT("music"), Music, 0, 10); Int(TEXT("sea"), Sea, 0, 10); Int(TEXT("mouse"), Mouse, 1, 10); Int(TEXT("board"), Board, 0, 2);
	for (int32 i = 0; i < 3; i++)
	{
		Int(FString::Printf(TEXT("score%d"), i), Records[i].Score, 0, 100000000);
		Int(FString::Printf(TEXT("contest%d"), i), Records[i].Contest, 0, 100000000);
		Real(FString::Printf(TEXT("tube%d"), i), Records[i].Tube);
		Real(FString::Printf(TEXT("speed%d"), i), Records[i].Speed);
	}
	return true;
}

void FCrestSave::Load(const FString& Path)
{
	*this = FCrestSave();
	File = Path;
	const FString Lang = FInternationalization::Get().GetDefaultLanguage()->GetTwoLetterISOLanguageName();
	static const TCHAR* Near[] = {TEXT("ru"), TEXT("uz"), TEXT("uk"), TEXT("be"), TEXT("kk"), TEXT("ky"), TEXT("tg"), TEXT("tk")};
	bRussian = false;
	for (const TCHAR* L : Near) bRussian |= Lang == L;
	FString Text;
	for (const FString& Name : {File, File + TEXT(".bak")})
		if (FFileHelper::LoadFileToString(Text, *Name, FFileHelper::EHashOptions::None, FILEREAD_Silent) && Parse(Text)) return;
}

void FCrestSave::Store() const
{
	if (File.IsEmpty()) return;
	FString T = FString::Printf(TEXT("russian=%d\nlearned=%d\nfast=%d\nweather=%d\nwave=%d\nside=%d\nassist=%d\ncamera=%d\nmusic=%d\nsea=%d\nmouse=%d\nboard=%d\n"), bRussian, bLearned, bFast, Weather, Wave, Side, Assist, Camera, Music, Sea, Mouse, Board);
	for (int32 i = 0; i < 3; i++) T += FString::Printf(TEXT("score%d=%d\ncontest%d=%d\ntube%d=%.2f\nspeed%d=%.2f\n"), i, Records[i].Score, i, Records[i].Contest, i, Records[i].Tube, i, Records[i].Speed);
	T += TEXT("end\n");
	const FTCHARToUTF8 Bytes(*T);
	IPlatformFile& Disk = FPlatformFileManager::Get().GetPlatformFile();
	Disk.CreateDirectoryTree(*FPaths::GetPath(File));
	const FString Fresh = File + TEXT(".new");
	{
		TUniquePtr<IFileHandle> H(Disk.OpenWrite(*Fresh));
		if (!H || !H->Write(reinterpret_cast<const uint8*>(Bytes.Get()), Bytes.Length()) || !H->Flush(true)) return;
	}
	IFileManager& M = IFileManager::Get();
	if (M.FileExists(*File)) M.Move(*(File + TEXT(".bak")), *File, true, true, false, true);
	M.Move(*File, *Fresh, true, true, false, true);
}
