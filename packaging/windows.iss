; Groove EQ. Copyright (C) 2026 Funky New Media
; SPDX-License-Identifier: AGPL-3.0-only
; Free software, with no warranty: see LICENSE.
; The Windows installer, by Inno Setup: iscc /DVersion=1.0.0 packaging\windows.iss
[Setup]
AppId=FunkyNewMedia.GrooveEQ
AppName=Groove EQ
AppVersion={#Version}
AppVerName=Groove EQ {#Version}
AppPublisher=Funky New Media
AppPublisherURL=https://funkynewmedia.com/groove
VersionInfoVersion={#Version}
SourceDir=..
OutputDir=dist
OutputBaseFilename=Groove-EQ-{#Version}-Windows-beta
DefaultDirName={commonpf64}\Funky New Media\Groove EQ
DisableDirPage=yes
DisableProgramGroupPage=yes
LicenseFile=LICENSE
InfoAfterFile=packaging\windows-done.txt
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
PrivilegesRequired=admin
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
UninstallDisplayName=Groove EQ

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\Groove EQ.vst3"

[Files]
Source: "build\GrooveEQ_artefacts\Release\VST3\Groove EQ.vst3\*"; DestDir: "{commoncf64}\VST3\Groove EQ.vst3"; Flags: recursesubdirs ignoreversion
Source: "LICENSE"; DestDir: "{app}"; DestName: "LICENSE.txt"
Source: "Fonts\OFL.txt"; DestDir: "{app}"; DestName: "Chakra Petch (OFL).txt"
