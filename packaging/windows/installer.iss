; Inno Setup script for Resborroverb (VST3).
; Build with:
;   ISCC.exe /DAppVersion=0.1.0 /DSourceVst3=<path to Resborroverb.vst3> /DOutDir=<dir> installer.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceVst3
  #error SourceVst3 must point to the built Resborroverb.vst3 folder
#endif
#ifndef OutDir
  #define OutDir "."
#endif

[Setup]
AppId={{B7C3C0A2-5D0E-4D6B-9C1B-7A8E6A5F1C11}
AppName=Resborroverb
AppVersion={#AppVersion}
AppPublisher=Erfonico
AppPublisherURL=https://github.com/Erfonico/Resborroverb
AppSupportURL=https://github.com/Erfonico/Resborroverb/issues
DefaultDirName={commoncf64}\VST3
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
OutputDir={#OutDir}
OutputBaseFilename=Resborroverb-{#AppVersion}-windows-setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName=Resborroverb {#AppVersion}
CloseApplications=no

[Files]
Source: "{#SourceVst3}\*"; DestDir: "{commoncf64}\VST3\Resborroverb.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion

[Messages]
FinishedLabel=Resborroverb has been installed as a VST3 plug-in. Rescan your plug-ins in your DAW if it does not appear.
