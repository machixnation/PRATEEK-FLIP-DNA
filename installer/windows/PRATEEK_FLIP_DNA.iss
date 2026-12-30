; ============================================================================
; PRATEEK FLIP DNA v1.2.0 — All-in-One Windows x64 Setup Wizard (Inno Setup 6)
; Bundles: 64-bit VST3 Plug-in + Standalone App + Documentation
; Produces: dist\PRATEEK_FLIP_DNA_1.2.0_Windows_Setup.exe
; ============================================================================

#define AppName      "PRATEEK FLIP DNA"
#define AppVersion   "1.2.0"
#define AppPublisher "Prateek Audio Labs"
#define AppExeName   "PRATEEK FLIP DNA.exe"

#ifndef BuildDir
  #define BuildDir "..\..\build"
#endif

#define ArtefactsDir BuildDir + "\PrateekFlipDNA_artefacts\Release"

[Setup]
AppId={{F91D4C2A-8B53-4E91-A742-0000464C4950}
AppName={#AppName}
AppVersion={#AppVersion}
AppVerName={#AppName} {#AppVersion}
AppPublisher={#AppPublisher}
DefaultDirName={autopf}\{#AppPublisher}\{#AppName}
DefaultGroupName={#AppPublisher}\{#AppName}
OutputDir=..\..\dist
OutputBaseFilename=PRATEEK_FLIP_DNA_{#AppVersion}_Windows_Setup
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
DisableProgramGroupPage=yes
UninstallDisplayName={#AppName} ({#AppVersion})

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "Full Installation (VST3 Plug-in + Standalone App + Docs)"
Name: "vst3only"; Description: "VST3 Plug-in Only"
Name: "custom"; Description: "Custom Installation"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 Instrument Plug-in (64-bit — FL Studio, Ableton Live, Cubase, Studio One, REAPER)"; Types: full vst3only custom
Name: "standalone"; Description: "Standalone Application (64-bit .exe)"; Types: full custom
Name: "docs"; Description: "Documentation & Licensing Notes"; Types: full vst3only custom

[Tasks]
Name: "desktopicon"; Description: "Create a &Desktop shortcut for the Standalone App"; GroupDescription: "Additional shortcuts:"; Components: standalone; Flags: unchecked

[Files]
Source: "{#ArtefactsDir}\VST3\PRATEEK FLIP DNA.vst3\*"; DestDir: "{code:GetVst3Dir}\PRATEEK FLIP DNA.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#ArtefactsDir}\Standalone\{#AppExeName}"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "..\..\README.md"; DestDir: "{app}"; Components: docs; Flags: ignoreversion
Source: "..\..\docs\*"; DestDir: "{app}\docs"; Components: docs; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Components: standalone
Name: "{group}\Uninstall {#AppName}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#AppName}"; Filename: "{app}\{#AppExeName}"; Components: standalone; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Launch {#AppName} Standalone"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked

[Code]
function GetVst3Dir(Param: String): String;
begin
  if IsAdminInstallMode then
    Result := ExpandConstant('{commoncf64}\VST3')
  else
    Result := ExpandConstant('{localappdata}\Programs\Common\VST3');
end;
