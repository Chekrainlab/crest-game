# Проверка настоящими нажатиями: проходит обучение, меню, настройки, мышь и паузу, потом смотрит сохранение.
# Собранная игра: Scripts/keys.ps1 -Game "папка с CrestUnreal.exe" (только сборка для проверки, в ней есть журнал)
param([string]$Game = '')
[Console]::OutputEncoding = [Text.Encoding]::UTF8
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  [DllImport("user32.dll")] public static extern uint MapVirtualKey(uint c, uint t);
  [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  public struct POINT { public int X, Y; }
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, IntPtr extra);
  [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int t, uint f);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, uint x, uint y, uint d, IntPtr e);
  // Окно игры наверх и настоящий щелчок по его пустому месту; чужие окна не трогаем
  public static void Front(IntPtr h) { SetWindowPos(h, (IntPtr)(-1), 0, 0, 0, 0, 3); System.Threading.Thread.Sleep(300); POINT p; p.X = 1000; p.Y = 640; ClientToScreen(h, ref p); SetCursorPos(p.X, p.Y); System.Threading.Thread.Sleep(150); mouse_event(2, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(60); mouse_event(4, 0, 0, 0, IntPtr.Zero); System.Threading.Thread.Sleep(400); SetWindowPos(h, (IntPtr)(-2), 0, 0, 0, 0, 3); }
  public static void Click(IntPtr h, int x, int y) { POINT p; p.X = x; p.Y = y; ClientToScreen(h, ref p); SetCursorPos(p.X, p.Y); System.Threading.Thread.Sleep(150); IntPtr l = (IntPtr)((y << 16) | x); PostMessage(h, 0x200, IntPtr.Zero, l); System.Threading.Thread.Sleep(100); PostMessage(h, 0x201, (IntPtr)1, l); System.Threading.Thread.Sleep(80); PostMessage(h, 0x202, IntPtr.Zero, l); }
  public static void Key(IntPtr h, int vk, bool down) { long l = 1 | ((long)MapVirtualKey((uint)vk, 0) << 16); if (!down) l |= 0xC0000000L; PostMessage(h, down ? 0x100u : 0x101u, (IntPtr)vk, (IntPtr)l); }
}
'@
$root = Split-Path $PSScriptRoot; if ($Game) { $root = "$Game\CrestUnreal" }; $log = "$root\Saved\Logs\keys.log"; $check = "$root\Saved\Crest\check.txt"; Remove-Item $log, $check, "$check.bak" -ErrorAction SilentlyContinue
$exe = 'D:\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe'; $what = "$root\CrestUnreal.uproject /Game/Maps/Giant -game"
if ($Game) { $exe = (Get-ChildItem "$root\Binaries\Win64\*.exe")[0].FullName; $what = '' }
$p = Start-Process $exe "$what -windowed -ResX=1280 -ResY=720 -nosplash -CrestWatch -log=keys.log" -PassThru
function Lines { if (Test-Path $log) { $s = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader($s, [Text.Encoding]::UTF8); $t = $r.ReadToEnd(); $r.Close(); @($t -split "`n" | Where-Object { $_ -match 'LogCrest' }) } else { @() } }
function Wait-Line($what, $sec, $from = 0) { $end = (Get-Date).AddSeconds($sec); while ((Get-Date) -lt $end -and -not $p.HasExited) { $l = Lines; for ($i = $from; $i -lt $l.Count; $i++) { if ($l[$i] -match $what) { return $i + 1 } }; Start-Sleep -Milliseconds 60 }; return 0 }
# Shift движок сверяет с настоящей клавиатурой, поэтому сообщения окну мало
function Tap($vk, $ms = 70) {
  if ($vk -eq 0x10) { if ([W]::GetForegroundWindow() -ne $h) { 'окно игры не впереди, Shift не проверить'; Start-Sleep 1; return }; [W]::keybd_event(0xA0, 0x2A, 0, [IntPtr]::Zero); Start-Sleep -Milliseconds $ms; [W]::keybd_event(0xA0, 0x2A, 2, [IntPtr]::Zero); Start-Sleep -Milliseconds 130; return }
  [W]::Key($h, $vk, $true); Start-Sleep -Milliseconds $ms; [W]::Key($h, $vk, $false); Start-Sleep -Milliseconds 130 }
$ok = $true
function Check($name, $what, $sec = 3) { $r = Wait-Line $what $sec $script:from; if ($r) { $script:from = $r } else { $script:ok = $false }; "{0}: {1}" -f $name, $(if ($r) { 'да' } else { 'НЕТ' }) }
$from = 0
try {
  Check 'меню открылось' 'CREST готово' 60
  $p.Refresh(); $h = $p.MainWindowHandle; Start-Sleep -Milliseconds 700; if ([W]::GetForegroundWindow() -ne $h) { [W]::Front($h) }
  Tap 0x0D; Check 'Enter: обучение' 'экран 0 режим 2'
  $lesson = 0; $keys = @{ 2 = 0x44; 3 = 0x41; 4 = 0x20; 5 = 0x10 }
  for ($try = 1; $try -le 2 -and $lesson -lt 6; $try++) {
    [W]::Key($h, 0x20, $true); $r = Wait-Line 'можно встать 1' 9 $from; [W]::Key($h, 0x20, $false); if (-not $r) { break }
    $from = $r; Start-Sleep -Milliseconds 80; Tap 0x20; $r = Wait-Line 'фаза 2' 3 $from; if ($r) { $from = $r }
    while ($lesson -lt 6) {
      $l = Lines; foreach ($x in $l) { if ($x -match 'урок (\d)') { $lesson = [int]$matches[1] } }
      if (@($l[$from..($l.Count)] | Where-Object { $_ -match 'старт: волна' }).Count) { break }
      if ($keys[$lesson]) { Tap $keys[$lesson] $(if ($lesson -eq 5) { 1250 } elseif ($lesson -eq 4) { 200 } else { 420 }) } else { Start-Sleep -Milliseconds 100 }
    }
    if ($lesson -lt 6) { $from = (Lines).Count }
  }
  "уроков пройдено: $lesson из 6, попыток $($try - 1)"; if ($lesson -lt 6) { $ok = $false }
  $from = 0; Check 'итог обучения' 'экран 4 режим 2' 6
  Start-Sleep -Milliseconds 900; Tap 0x28; Tap 0x0D; Check 'в меню' 'экран 1'
  1..3 | ForEach-Object { Tap 0x28 }; Tap 0x25; Check 'погода: шторм' 'настройка 3: погода 2'
  Tap 0x28; Tap 0x25; Check 'волна 7,5 м' 'настройка 4: погода 2 волна 1'
  Tap 0x28; Tap 0x27; Check 'доска: рыба' 'доска 1'
  1..3 | ForEach-Object { Tap 0x28 }; Tap 0x0D; Check 'настройки' 'экран 2'
  Tap 0x28; Tap 0x27; Check 'камера ближе' 'камера 1'
  Tap 0x1B; Check 'Esc: назад' 'экран 1'
  [W]::Click($h, 133, 209); Check 'мышь: на волну' 'экран 0 режим 0'
  Start-Sleep -Milliseconds 400; [W]::Key($h, 0x4B, $true); Start-Sleep -Milliseconds 500; [W]::Key($h, 0x4B, $false); Check 'мышь крутит камеру' 'камера -?(0\.[1-9]|[1-9])'
  Tap 0x1B; Check 'Esc: пауза' 'экран 3'; Check 'время стоит' 'пауза 1'
  Tap 0x1B; Check 'Esc: дальше' 'экран 0'
  Tap 0x31; Check 'клавиша 1: волна 6 м' 'старт: волна 6.*погода 2'
  Tap 0x54; Check 'клавиша T: снова день' 'старт: волна 6.*погода 0'
  Tap 0x54; Check 'клавиша T: закат' 'старт: волна 6.*погода 1'
  Tap 0x42; Check 'клавиша B: лонгборд' 'старт: волна 6.*доска 2'
  Tap 0x79; "F10 закрыла игру: " + $p.WaitForExit(8000)
  $t = Get-Content $check -Raw; "сохранено: обучение $($t -match 'learned=1'), погода $($t -match 'weather=1'), волна $($t -match 'wave=0'), камера $($t -match 'camera=1'), доска $($t -match 'board=2'), файл целый $($t.TrimEnd().EndsWith('end'))"
  if ($ok) { 'OK' } else { 'FAIL' }
} finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
if (-not $ok) { Lines | Where-Object { $_ -notmatch 'ввод' } | Select-Object -Last 40 }
