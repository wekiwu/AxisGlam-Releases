; AxisGlam Inno Setup installer
; Build the app first: cmake --build build --config Release

#define MyAppName "AxisGlam"
#define MyAppExeName "AxisGlam.exe"
#define MyAppVersion "1.0.0"
#define MyBuildDir "build\\Release"

[Setup]
AppId={{E6F2D1AF-9D4A-4AEF-9C2E-4E1D2B3E6C10}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppName}
DefaultDirName={autopf}\\{#MyAppName}
DefaultGroupName={#MyAppName}
OutputDir=installer
OutputBaseFilename=AxisGlamSetup
SetupIconFile=AxisGlam\AxisGlam256x256.ico
UninstallDisplayIcon={app}\\{#MyAppExeName}
ArchitecturesAllowed=x64
ArchitecturesInstallIn64BitMode=x64
Compression=lzma
SolidCompression=yes
DisableProgramGroupPage=yes
WizardStyle=modern
ChangesAssociations=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a &desktop icon"; GroupDescription: "Additional icons:"; Flags: unchecked

[Files]
Source: "{#MyBuildDir}\\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion; Excludes: "*.pdb,*.ilk,*.exp,*.lib,*.obj,Addr2Sym.exe,DumpAnalyze.exe,GcodeParserTests.exe,GrblControllerTests.exe,SanityExport.exe,_package_staging"
Source: "docs\\qfd_mesh_system\\*"; DestDir: "{app}\\docs\\qfd_mesh_system"; Flags: recursesubdirs createallsubdirs ignoreversion skipifsourcedoesntexist
Source: "licenses\\THIRD_PARTY_LICENSES.txt"; DestDir: "{app}\\licenses"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\\{#MyAppName}"; Filename: "{app}\\{#MyAppExeName}"
Name: "{autodesktop}\\{#MyAppName}"; Filename: "{app}\\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\\{#MyAppExeName}"; Description: "Launch {#MyAppName}"; Flags: nowait postinstall skipifsilent

[Registry]
Root: HKCR; Subkey: ".axisglam"; ValueType: string; ValueName: ""; ValueData: "AxisGlam.Project"; Flags: uninsdeletevalue
Root: HKCR; Subkey: ".laserapp"; ValueType: string; ValueName: ""; ValueData: "AxisGlam.Project"; Flags: uninsdeletevalue

Root: HKCR; Subkey: "AxisGlam.Project"; ValueType: string; ValueName: ""; ValueData: "AxisGlam Project"; Flags: uninsdeletekey
Root: HKCR; Subkey: "AxisGlam.Project\DefaultIcon"; ValueType: string; ValueName: ""; ValueData: "{app}\\{#MyAppExeName},0"
Root: HKCR; Subkey: "AxisGlam.Project\shell\open\command"; ValueType: string; ValueName: ""; ValueData: """{app}\\{#MyAppExeName}"" ""%1"""
Root: HKCR; Subkey: "AxisGlam.Project\shellex\{{e357fccd-a995-4576-b01f-234630154e96}}"; ValueType: string; ValueName: ""; ValueData: "{{2F45117C-8E78-4A78-BF67-2A2C7ABAF001}}"

Root: HKCR; Subkey: "CLSID\{{2F45117C-8E78-4A78-BF67-2A2C7ABAF001}}"; ValueType: string; ValueName: ""; ValueData: "AxisGlam Thumbnail Provider"; Flags: uninsdeletekey
Root: HKCR; Subkey: "CLSID\{{2F45117C-8E78-4A78-BF67-2A2C7ABAF001}}\InprocServer32"; ValueType: string; ValueName: ""; ValueData: "{app}\\AxisGlamThumbnailProvider.dll"
Root: HKCR; Subkey: "CLSID\{{2F45117C-8E78-4A78-BF67-2A2C7ABAF001}}\InprocServer32"; ValueType: string; ValueName: "ThreadingModel"; ValueData: "Apartment"
