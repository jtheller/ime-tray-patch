# Compact IME Indicator for Windows 10

**English** · [简体中文](README.zh-CN.md) · [Download the installer](https://github.com/jtheller/ime-tray-patch/releases/latest/download/ImeTrayPatch.exe)

Keep one taskbar slot when switching between apps that use different input methods. With Microsoft Pinyin, for example, the slot shows the native **中 / 英** mode button. Switch to an app using an English keyboard and the original clickable **ENG** selector takes its place. Windows still remembers the input method for each app.

![Before and after: Pinyin and Japanese lose their extra selector, ENG stays the same, and the volume icon lines up across all three keyboards.](docs/images/layout-en.png)

On a real Windows 10 taskbar with the patch enabled, Pinyin shows just **中** beside the touchpad icon:

![Windows 10 taskbar crop showing the touch keyboard, touchpad and native 中 mode button, with no 拼 selector.](docs/images/pinyin-taskbar.png)

**Upgrading from the original release:** Right-click the taskbar, open **Toolbars**, and clear the old **IME 单格状态** entry. Open the new installer, click **Install**, then select **Toolbars → Compact IME Indicator** on English Windows. On other display languages, select the name shown by the installer. There is no need to uninstall first.

**First install:** Open the installer, click **Install**, then enable the item shown in the taskbar's **Toolbars** menu. Use a regular Windows account and leave the Windows input indicator enabled. If you use Windhawk's original IME Tray Icon Fix, turn that mod off first.

| Input method | What you can click |
| --- | --- |
| Chinese, Japanese or Korean IME with two native buttons | The mode button (**中 / 英**, **あ / A**, **가 / A**) fills the slot. The extra selector, such as the Pinyin **拼** icon, gives up its space. |
| Another non-English IME | Gets the same treatment when Windows reports a distinct mode button occupying the extra width. If the layout is ambiguous, it keeps its original controls. |
| English or another standard keyboard | The original language selector, at its native width. A long keyboard label alone does not trigger the patch. |

Press **Win + Space** to open the input selector while the mode button occupies the slot. To restore the stock layout, clear the toolbar entry. To remove the component, then click **Uninstall** in the installer. If Explorer is still holding the DLL, sign out and back in, then click **Uninstall** again.

The installer and toolbar name follow the **Windows display language**, independently of your keyboard. Available in English, Simplified and Traditional Chinese, Japanese, Korean, German, French, Spanish, Italian, Portuguese, Russian and Arabic. The installer falls back to English and mirrors the layout for Arabic. To preview Japanese, run `ImeTrayPatch.exe --lang ja`; to read status in Traditional Chinese, run `ImeTrayPatch.exe --lang zh-Hant --status`. The override affects only that launch. The menu name in the instructions still refers to your actual taskbar.

Supports the **primary horizontal taskbar on x64 Windows 10 2004–22H2 (builds 19041–19045)**. Vertical taskbars keep their original layout. Windows 11's new taskbar is not supported.

To build and run the native and localization tests, use `./build.ps1 -Cxx 'clang++' -Test` with x64 LLVM-MinGW (including llvm-windres) and the .NET Framework 4.x compiler supplied with Windows. The [live inspector](tests/live-check.py) reads the current tray without changing the input language or installing anything when run without options. [Credits and license](NOTICE.md).
