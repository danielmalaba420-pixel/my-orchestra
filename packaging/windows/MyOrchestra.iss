; My Orchestra by Danova — installateur Windows (Inno Setup 6)
; Construit par GitHub Actions :  ISCC /DAppVersion=1.3.1 /DArtDir=<artefacts My Orchestra> /DKeysDir=<artefacts KEYS> /DOutDir=<dist> MyOrchestra.iss

#ifndef Suffix
  #define Suffix ""
#endif
#ifndef AppVersion
  #define AppVersion "1.3.2"
#endif

[Setup]
AppId={{7E3A1C52-9B4D-4F21-A8C6-2D5E9F0B1A73}
AppName=My Orchestra
AppVersion={#AppVersion}
AppVerName=My Orchestra {#AppVersion}
AppPublisher=Danova
AppPublisherURL=https://www.tiktok.com/@danielmalaba420
DefaultDirName={autopf}\Danova\My Orchestra
DefaultGroupName=Danova
DisableProgramGroupPage=yes
DisableDirPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir={#OutDir}
OutputBaseFilename=My-Orchestra-{#AppVersion}{#Suffix}-Windows-Setup
SetupIconFile=icon.ico
UninstallDisplayIcon={app}\icon.ico
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
LicenseFile=LICENCE-MY-ORCHESTRA.txt
UninstallDisplayName=My Orchestra by Danova
CloseApplications=yes

[Languages]
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#ArtDir}\VST3\My Orchestra.vst3\*"; DestDir: "{commoncf64}\VST3\My Orchestra.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#KeysDir}\VST3\My Orchestra KEYS.vst3\*"; DestDir: "{commoncf64}\VST3\My Orchestra KEYS.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "icon.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "LICENCE-MY-ORCHESTRA.txt"; DestDir: "{app}"; DestName: "LICENCE.txt"; Flags: ignoreversion
Source: "LISEZ-MOI-Windows.txt"; DestDir: "{app}"; DestName: "LISEZ-MOI.txt"; Flags: ignoreversion isreadme

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\My Orchestra.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\My Orchestra KEYS.vst3"
