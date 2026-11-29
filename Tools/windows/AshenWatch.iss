; Defines supplied by package.ps1. Only the verified UAT archive is included.
[Setup]
AppId={{80EAB7AF-BF11-46A6-BC66-083200CC9190}
AppName=Ashen Watch
AppVersion={#Revision}
DefaultDirName={localappdata}\Programs\Ashen Watch
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
DisableProgramGroupPage=yes
UninstallDisplayIcon={app}\AshenWatch.exe
WizardStyle=modern
OutputDir={#InstallerDir}
OutputBaseFilename=AshenWatch-Win64-{#Revision}-Setup
; The bulk of the game is already compressed by Unreal's cooker.
Compression=none
#ifdef SplitPayload
DiskSpanning=yes
DiskSliceSize=1500000000
#endif

[Files]
Source: "{#GameDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
; The UE bootstrap, not the inner Shipping binary, handles platform prerequisites.
Name: "{autoprograms}\Ashen Watch"; Filename: "{app}\AshenWatch.exe"; WorkingDir: "{app}"
