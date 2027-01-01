Nounn for Windows x64

1. Run the setup EXE to install Nounn for your account without administrator access.
   It adds Nounn to the Start menu. For a portable copy, extract the whole ZIP instead.
2. Start nounn.exe. Keep the other files and folders beside it.
   Windows SmartScreen may stop a build that is not signed. Choose "More info", then "Run anyway".
   On Windows 11, Smart App Control may block it too, and cannot allow a single app.
   To see whether this build is signed, right-click nounn.exe and open Properties, Digital Signatures.
3. In Models, download a speech model and select it.
4. Allow desktop microphone access in Windows privacy settings.
5. Focus a text field, hold your dictation shortcut while speaking, then release it.

The tray icon

Nounn runs in the system tray, beside the clock. Windows may hide the icon behind the ^ arrow.
Right-click it for "Start or stop dictation", "Settings..." and "Quit Nounn".
Double-click it, or run nounn.exe again, to open Settings.

Right Alt and AltGr

The shortcut is Right Alt. On some keyboard layouts that key is AltGr and types characters,
for example the "ENG IN" layout with the rupee sign, and most European layouts.
Nounn then leaves the key alone, tells you once, and shows "Your key" as blocked in Settings, Advanced.
Choose F8 or Right Ctrl in Settings, General instead, or switch to the US layout.

From a terminal

nounn.exe --help lists the commands. nounn.exe --quit stops Nounn.

To remove Nounn

Quit Nounn and uninstall it from Settings, Apps. For a portable copy, delete its folder.
Your settings, history and downloaded models remain in %LOCALAPPDATA%\Nounn.
Delete that folder only if you want to erase them.

Requirements

Nounn, Parakeet and Moonshine run on Windows 10 or 11 with an x86-64-v2 processor (including SSE4.2).
The Microsoft Visual C++ runtime is included.
Whisper also requires AVX2, FMA, BMI2 and F16C.
Whisper uses the graphics card through Vulkan if its driver offers it, and the processor otherwise.
Model downloads use the curl.exe supplied with Windows.
