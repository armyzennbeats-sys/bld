; BLD Windows installer (Inno Setup 6): BLD (instrument) and BLD FX (live-input effect), both VST3.
#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif

[Setup]
AppId={{4D1B7C2E-9A3F-4E61-B8D5-6F0A2C9E1B73}
AppName=BLD
AppVersion={#AppVersion}
AppPublisher=World Is Bond
AppPublisherURL=https://github.com/armyzennbeats-sys/bld
DefaultDirName={autopf}\World Is Bond\BLD
DisableDirPage=yes
DisableProgramGroupPage=yes
UninstallDisplayName=BLD (World Is Bond)
UninstallDisplayIcon={app}\bld.ico
OutputDir=..\dist
OutputBaseFilename=BLD-Windows-Setup
Compression=lzma2
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
WizardStyle=modern
SetupIconFile=bld.ico
CloseApplications=yes

[Messages]
WelcomeLabel2=This installs BLD by World Is Bond into C:\Program Files\Common Files\VST3, where Cubase, FL Studio, Ableton Live, Studio One, Reaper and Bitwig find it:%n%n- BLD: the granular instrument (put it on an instrument track)%n- BLD FX: the same engine on live audio (put it on an audio track or a send)%n%nClose your DAW before continuing.

[InstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\BLD.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\BLD FX.vst3"

[Files]
Source: "..\dist\BLD\BLD.vst3\*"; DestDir: "{commoncf64}\VST3\BLD.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\BLD\BLD FX.vst3\*"; DestDir: "{commoncf64}\VST3\BLD FX.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\dist\BLD\INSTALL.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "bld.ico"; DestDir: "{app}"; Flags: ignoreversion

[UninstallDelete]
Type: filesandordirs; Name: "{commoncf64}\VST3\BLD.vst3"
Type: filesandordirs; Name: "{commoncf64}\VST3\BLD FX.vst3"
