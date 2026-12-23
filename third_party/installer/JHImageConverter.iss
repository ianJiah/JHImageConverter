; JHImageConverter Inno Setup 安装程序脚本
; 用法：ISCC.exe /DMyAppVersion=0.4.0 /DSourceDir=... /DOutputDir=... third_party\installer\JHImageConverter.iss

#ifndef MyAppVersion
  #define MyAppVersion "0.4.0"
#endif

#ifndef SourceDir
  #define SourceDir "..\..\build\dist\JHImageConverter-v" + MyAppVersion + "-win64"
#endif

#ifndef OutputDir
  #define OutputDir "..\..\build\dist"
#endif

#define MyAppName "JHImageConverter"
#define MyAppPublisher "JHStudio"
#define MyAppURL "https://github.com/ianJiah/JHImageConverter"
#define MyAppExeName "JHImageConverter.exe"

[Setup]
AppId={{9F2C6E4B-7A3D-4D1B-8C5E-2B8F0A6D4E19}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} v{#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}
DefaultDirName={autopf}\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes
AllowNoIcons=yes
OutputDir={#OutputDir}
OutputBaseFilename=JHImageConverter-v{#MyAppVersion}-win64-setup
SetupIconFile=..\..\resources\icons\app_icon.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent
