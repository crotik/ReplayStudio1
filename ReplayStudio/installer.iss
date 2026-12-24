[Setup]
AppName=Replay Studio
AppVersion=0.7
DefaultDirName={autopf}\ReplayStudio
DefaultGroupName=Replay Studio
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=installer
OutputBaseFilename=ReplayStudio-Setup

[Files]
Source: "build\Release\*"; DestDir: "{app}"; Flags: recursesubdirs ignoreversion

[Icons]
Name: "{group}\Replay Studio"; Filename: "{app}\ReplayStudio.exe"
Name: "{autodesktop}\Replay Studio"; Filename: "{app}\ReplayStudio.exe"
