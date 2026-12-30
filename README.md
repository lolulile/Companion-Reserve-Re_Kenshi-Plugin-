# Companion Reserve (RE_Kenshi Plugin)

**Lolu_CompanionReserve · v0.0.17** · [GPL-3.0-only](LICENSE) · [Credits](NOTICE.md)

## 概要

人間や動物の仲間を近くの友好・中立分隊に預け、後から会話で再加入させる Kenshi 用プラグインです。RE_Kenshi 版のソースコードと FCS で編集できる MOD データを収録しています。コンパイル済み DLL は含みません。

1. 預けたい仲間を分隊長に近づけ、1人だけ選択して「預ける」を押します。候補が複数あれば分隊を選びます。
2. 「一覧」またはワールドマップで居場所を確認します。読み込み範囲外では所属分隊の位置か本人の最終確認地点を表示します。
3. 再加入させたい仲間に直接話しかけます。動物も同じ手順です。

オプション → MODS で預け先の条件やその場待機、ボタンの表示・位置・サイズを設定できます。

**注意**　預けると仕事や指示が解除されます。預け先での戦闘や死亡の可能性があります。インポートや MOD 削除の前には全員を戻し、別名で保存してください。旧版 CompanionReserve と同時に有効化しないでください。

## Overview

Leave human or animal companions with nearby allied or neutral squads and talk to them later to bring them back. This repository contains the RE_Kenshi plugin source and editable FCS data. Build the DLL before installing from source.

1. Move one companion near a squad leader, select that companion and click **Reserve**. Choose a squad if several are available.
2. Use **List** or the world map to locate them. Outside the loaded area, markers show the squad position or the companion’s last known location.
3. Speak directly to the companion to recruit them again. This works with animals too.

Under Options → MODS, choose eligible squads or **Stay here**, and adjust button visibility, position and size.

**Important** — Transfers clear jobs and orders. Companions may fight and die while away. Bring everyone back and make a separate save before importing or uninstalling. Do not enable the old CompanionReserve alongside this version.

## Build / ビルド

Target environment / 対象環境

- Windows x64, Steam Kenshi 1.0.65 with RE_Kenshi
- Visual Studio 2022 MSBuild with vswhere, the **v100** C++ x64 toolset and Windows SDK. The default VS 2022 compiler alone is insufficient.
- KenshiLib v0.5.0 development files including matching Ogre and MyGUI headers and x64 import libraries
- Boost 1.60.0 headers, Windows PowerShell 5.1

External tools, game files and SDKs are not bundled. The project expects these paths relative to the specified SDK roots.

    KenshiLibRoot\Include\core\Functions.h
    KenshiLibRoot\Include\kenshi\
    KenshiLibRoot\Include\mygui\
    KenshiLibRoot\Include\ogre\OgreConfig.h
    KenshiLibRoot\Libraries\KenshiLib.lib
    KenshiLibRoot\Libraries\ogre\OgreMain_x64.lib
    KenshiLibRoot\Libraries\mygui\MyGUIEngine_x64.lib
    BoostRoot\boost\version.hpp

Run in the repository root. Adjust the paths to match your environment. This builds Release x64 without installing to the game.

リポジトリ直下から実行します。パスは各自の環境に合わせて変更してください。v100 の x64 ツールセットが必要です。次のコマンドではゲームフォルダへのコピーは行いません。

~~~powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build-Install.ps1 -BuildOnly -KenshiLibRoot "C:\KenshiDev\KenshiLib_050" -BoostRoot "C:\KenshiDev\KenshiLib_Examples_deps\boost_1_60_0"
~~~

The script writes Build.log and copies the DLL into Lolu_CompanionReserve beside the .mod and RE_Kenshi.json. With Kenshi closed, copy that folder to Kenshi\mods and enable it in the launcher. Omit -BuildOnly for a fresh local installation using -KenshiRoot. Update.ps1 is optional and targets the default Steam path for an existing local install.

ビルド後は Lolu_CompanionReserve フォルダに DLL、.mod、RE_Kenshi.json がそろいます。ゲームを終了してからこのフォルダを Kenshi\mods に配置し、ランチャーで有効化します。Update.ps1 は既定の Steam パスにローカル導入済みの環境用です。

## Development / 開発

- Lolu_CompanionReserve.cpp contains the hooks, UI, tracking and localization.
- Lolu_CompanionReserve.vcxproj is the MSBuild project.
- Lolu_CompanionReserve/Lolu_CompanionReserve.mod is editable in Forgotten Construction Set. Keep the faction, squad and dialogue string IDs in sync with the C++ source. Version 0.0.17 changed their suffix to -Lolu_CompanionReserve.mod.
- RE_Kenshi.json identifies the DLL. The checksums in RELEASE-SHA256.txt identify the three original v0.0.17 distribution files. Local rebuilds may differ.

## License and acknowledgements / ライセンスと謝辞

Plugin source is distributed under GNU GPL version 3 only, without warranty. See [LICENSE](LICENSE) and [NOTICE.md](NOTICE.md) for attribution and changes.
