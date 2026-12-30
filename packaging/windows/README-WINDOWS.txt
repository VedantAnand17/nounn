Nounn for Windows x64

1. Extract the entire ZIP to a folder in your user profile.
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

Quit Nounn and delete its folder. Delete %LOCALAPPDATA%\Nounn too.
It holds your settings, history and downloaded models.

Requirements

A 64-bit Windows 10 or 11. The Microsoft Visual C++ runtime is included.
Whisper uses the graphics card through Vulkan if its driver offers it, and the processor otherwise.
Whisper needs a processor with AVX2, FMA, BMI2 and F16C.
Model downloads use the curl.exe supplied with Windows.
