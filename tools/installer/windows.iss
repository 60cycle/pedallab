; The Windows installer (Inno Setup 6): every lab's VST3, each one a choice, into the folder
; every host scans, with its art in it, the licences and an uninstaller. CI builds it from out/
; (build.yml, "Installer"), unsigned: SmartScreen asks once (More info, Run anyway).
;
;   iscc /DVersion=0.1.0 tools\installer\windows.iss    ->  PedalLab-Windows-Setup.exe
;
; AppId is how Windows finds an install to upgrade: never change it. A new version installs over
; the old one; each chosen lab's folder is emptied first, so no file of the old version stays.

#ifndef Version
  #error Pass the version: iscc /DVersion=x.y.z
#endif
#define Root SourcePath + "..\.."
#define Out Root + "\out"

[Setup]
AppId={{9695AE44-CC48-4F78-B0C6-08238005A602}
AppName=PedalLab
AppVersion={#Version}
AppVerName=PedalLab {#Version}
AppPublisher=60 Cycle
AppPublisherURL=https://github.com/60cycle/pedallab
AppSupportURL=https://github.com/60cycle/pedallab/issues
AppUpdatesURL=https://github.com/60cycle/pedallab/releases
VersionInfoVersion={#Version}
; the licences and the uninstaller; the plugins go where hosts look, below
DefaultDirName={commonpf64}\60 Cycle\PedalLab
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir={#Root}
OutputBaseFilename=PedalLab-Windows-Setup
UninstallDisplayName=PedalLab

[Types]
Name: "full"; Description: "Every pedal"
Name: "custom"; Description: "Choose the pedals"; Flags: iscustom

[Components]
Name: "wahlab"; Description: "WahLab: six classic wahs"; Types: full custom
Name: "fuzzlab"; Description: "FuzzLab: six classic fuzzes"; Types: full custom
Name: "phaselab"; Description: "PhaseLab: phasers, the Uni-Vibe and a tremolo"; Types: full custom
Name: "complab"; Description: "CompLab: three classic compressors"; Types: full custom
Name: "springlab"; Description: "SpringLab: classic spring reverbs"; Types: full custom
Name: "echolab"; Description: "EchoLab: classic analog echoes"; Types: full custom

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\WahLab.vst3"; Components: wahlab
Type: filesandordirs; Name: "{commoncf64}\VST3\FuzzLab.vst3"; Components: fuzzlab
Type: filesandordirs; Name: "{commoncf64}\VST3\PhaseLab.vst3"; Components: phaselab
Type: filesandordirs; Name: "{commoncf64}\VST3\CompLab.vst3"; Components: complab
Type: filesandordirs; Name: "{commoncf64}\VST3\SpringLab.vst3"; Components: springlab
Type: filesandordirs; Name: "{commoncf64}\VST3\EchoLab.vst3"; Components: echolab

[Files]
Source: "{#Out}\WahLab.vst3\*"; DestDir: "{commoncf64}\VST3\WahLab.vst3"; Components: wahlab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\FuzzLab.vst3\*"; DestDir: "{commoncf64}\VST3\FuzzLab.vst3"; Components: fuzzlab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\PhaseLab.vst3\*"; DestDir: "{commoncf64}\VST3\PhaseLab.vst3"; Components: phaselab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\CompLab.vst3\*"; DestDir: "{commoncf64}\VST3\CompLab.vst3"; Components: complab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\SpringLab.vst3\*"; DestDir: "{commoncf64}\VST3\SpringLab.vst3"; Components: springlab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\EchoLab.vst3\*"; DestDir: "{commoncf64}\VST3\EchoLab.vst3"; Components: echolab; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\licenses\*"; DestDir: "{app}\licenses"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Out}\README.md"; DestDir: "{app}"; Flags: ignoreversion
