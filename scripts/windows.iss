; Compile with package_windows.py. Keep the ID, ProgID and mutex stable across releases.
#define Product "YY Markdown Reader"
#define ProductId "YYDaniel.YYMarkdownReader"
#define ProgId "YYMarkdownReader.Markdown"
#define ExeName "YYMarkdownReader.exe"
#define UninstallPath "Software\Microsoft\Windows\CurrentVersion\Uninstall\" + ProductId + "_is1"

[Setup]
AppId={#ProductId}
AppName={#Product}
AppVersion={#AppVersion}
AppPublisher=YYDaniel
VersionInfoVersion={#AppVersion}.0
VersionInfoProductVersion={#AppVersion}.0
VersionInfoTextVersion={#AppVersion}
VersionInfoProductTextVersion={#AppVersion}
VersionInfoProductName={#Product}
VersionInfoDescription={#Product} Setup
SetupIconFile=..\assets\InkPage.ico
MinVersion=10.0
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
DefaultDirName={commonpf64}\{#Product}
DisableDirPage=auto
DisableProgramGroupPage=yes
UsePreviousAppDir=yes
UsePreviousTasks=yes
UninstallDisplayName={#Product}
UninstallDisplayIcon={app}\{#ExeName}
SetupMutex={#ProductId}.Setup,Global\{#ProductId}.Setup
AppMutex={#ProductId}.Running
CloseApplications=no
RestartApplications=no
ChangesAssociations=yes
WizardStyle=modern
Compression=lzma2/normal
SolidCompression=yes

[Tasks]
Name: "desktopicon"; Description: "在公共桌面创建快捷方式"; Flags: unchecked

[Files]
Source: "{#StageDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{commonprograms}\{#Product}"; Filename: "{app}\{#ExeName}"; WorkingDir: "{app}"
Name: "{commondesktop}\{#Product}"; Filename: "{app}\{#ExeName}"; WorkingDir: "{app}"; Tasks: desktopicon

[InstallDelete]
Type: files; Name: "{commondesktop}\{#Product}.lnk"; Tasks: not desktopicon; Check: PreviouslyCreatedIcon

[Registry]
; Remove only keys owned by this app and named values in shared keys.
Root: HKLM; Subkey: "Software\Classes\{#ProgId}"; ValueType: string; ValueData: "Markdown 文档"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\{#ProgId}\DefaultIcon"; ValueType: string; ValueData: """{app}\{#ExeName}"",0"
Root: HKLM; Subkey: "Software\Classes\{#ProgId}\shell\open\command"; ValueType: string; ValueData: """{app}\{#ExeName}"" ""%1"""
Root: HKLM; Subkey: "Software\Classes\Applications\{#ExeName}"; ValueType: string; ValueName: "FriendlyAppName"; ValueData: "{#Product}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\Classes\Applications\{#ExeName}\shell\open\command"; ValueType: string; ValueData: """{app}\{#ExeName}"" ""%1"""
Root: HKLM; Subkey: "Software\RegisteredApplications"; ValueType: string; ValueName: "{#Product}"; ValueData: "Software\{#ProductId}\Capabilities"; Flags: uninsdeletevalue
Root: HKLM; Subkey: "Software\{#ProductId}"; Flags: uninsdeletekeyifempty
Root: HKLM; Subkey: "Software\{#ProductId}\Capabilities"; ValueType: string; ValueName: "ApplicationName"; ValueData: "{#Product}"; Flags: uninsdeletekey
Root: HKLM; Subkey: "Software\{#ProductId}\Capabilities"; ValueType: string; ValueName: "ApplicationIcon"; ValueData: """{app}\{#ExeName}"",0"
Root: HKLM; Subkey: "Software\{#ProductId}\Capabilities"; ValueType: string; ValueName: "ApplicationDescription"; ValueData: "阅读和编辑 Markdown 文档"

#define Ext
#sub RegisterExtension
Root: HKLM; Subkey: "Software\{#ProductId}\Capabilities\FileAssociations"; ValueType: string; ValueName: "{#Ext}"; ValueData: "{#ProgId}"
Root: HKLM; Subkey: "Software\Classes\Applications\{#ExeName}\SupportedTypes"; ValueType: string; ValueName: "{#Ext}"; ValueData: ""
Root: HKLM; Subkey: "Software\Classes\{#Ext}\OpenWithProgids"; ValueType: string; ValueName: "{#ProgId}"; ValueData: ""; Flags: uninsdeletevalue uninsdeletekeyifempty
#endsub
#expr Ext = ".md", RegisterExtension
#expr Ext = ".markdown", RegisterExtension
#expr Ext = ".mdown", RegisterExtension
#expr Ext = ".mkd", RegisterExtension

[Run]
Filename: "{app}\{#ExeName}"; Description: "启动 YY Markdown阅读器"; Flags: postinstall runasoriginaluser nowait skipifsilent
Filename: "ms-settings:defaultapps?registeredAppMachine=YY%20Markdown%20Reader"; Description: "打开 Windows 默认应用设置"; Flags: shellexec postinstall runasoriginaluser nowait skipifsilent unchecked

[Code]
function PreviouslyCreatedIcon(): Boolean;
begin
  Result := GetPreviousData('DesktopIcon', '0') = '1';
end;

procedure RegisterPreviousData(PreviousDataKey: Integer);
begin
  if WizardIsTaskSelected('desktopicon') then
    SetPreviousData(PreviousDataKey, 'DesktopIcon', '1')
  else
    SetPreviousData(PreviousDataKey, 'DesktopIcon', '0');
end;

function InitializeSetup(): Boolean;
var
  OldText: String;
  Installed, Incoming: Int64;
begin
  Result := True;
  if RegQueryStringValue(HKLM64, '{#UninstallPath}',
    'DisplayVersion', OldText) and StrToVersion(OldText, Installed)
    and StrToVersion('{#AppVersion}', Incoming) then
  begin
    if ComparePackedVersion(Installed, Incoming) > 0 then
    begin
      SuppressibleMsgBox('已安装更高版本 ' + OldText + '，无法安装 {#AppVersion}。', mbError, MB_OK, IDOK);
      Result := False;
    end;
  end;
end;

function HasLegacyInstall(): Boolean;
var
  Code: Integer;
begin
  // UAC may use a different account. Query the initiating user's registration
  // without ever running an uninstall command from a user-writable key as admin.
  if ExecAsOriginalUser(ExpandConstant('{sys}\reg.exe'),
    'query "HKCU\{#UninstallPath}" /v UninstallString /reg:64', '',
    SW_HIDE, ewWaitUntilTerminated, Code) then
    Result := Code = 0
  else
    Result := RegValueExists(HKCU, '{#UninstallPath}', 'UninstallString');
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := '';
  if not RegKeyExists(HKLM64, '{#UninstallPath}') and HasLegacyInstall() then
    Result := '检测到仅为当前用户安装的旧版。请在 Windows“已安装的应用”中卸载旧版，再重新运行安装程序。文档和个人设置会保留。';
end;

[LangOptions]
LanguageName=简体中文
LanguageID=$0804

[Messages]
SetupAppTitle=安装
SetupWindowTitle=安装 %1
NameAndVersion=%1 %2
SetupAlreadyRunning=安装程序已在运行。
UninstallAppTitle=卸载
UninstallAppFullTitle=卸载 %1
ConfirmTitle=确认
ErrorTitle=错误
SetupAppRunningError=请先保存文档并关闭所有 %1 窗口，然后点击“确定”继续安装。
UninstallAppRunningError=请先保存文档并关闭所有 %1 窗口，然后点击“确定”继续卸载。
ExitSetupTitle=退出安装
ExitSetupMessage=安装尚未完成，确定退出吗？
ButtonBack=上一步(&B)
ButtonNext=下一步(&N)
ButtonInstall=安装(&I)
ButtonCancel=取消
ButtonFinish=完成(&F)
ButtonBrowse=浏览(&B)…
ButtonWizardBrowse=浏览(&R)…
ButtonNewFolder=新建文件夹(&M)
ButtonOK=确定
ButtonYes=是(&Y)
ButtonNo=否(&N)
BrowseDialogTitle=选择文件夹
BrowseDialogLabel=请选择安装目录。
WizardSelectDir=安装位置
SelectDirDesc=选择安装目录
SelectDirLabel3=[name] 将安装到以下文件夹，供所有用户使用。
SelectDirBrowseLabel=点击“浏览”可更改位置。
DiskSpaceGBLabel=需要至少 [gb] GB 可用空间。
DiskSpaceMBLabel=需要至少 [mb] MB 可用空间。
DirExistsTitle=文件夹已存在
DirExists=以下文件夹已存在，继续安装吗？%n%n%1
WizardSelectTasks=快捷方式
SelectTasksDesc=选择快捷方式
SelectTasksLabel2=所有用户的开始菜单中都会添加应用快捷方式。
WizardReady=准备安装
ReadyLabel1=即将安装 [name/ver]。
ReadyLabel2a=点击“安装”继续，或返回修改设置。
ReadyLabel2b=点击“安装”继续。
ReadyMemoDir=安装目录
ReadyMemoTasks=快捷方式
WizardPreparing=正在准备安装
PreparingDesc=正在准备安装 [name]。
WizardInstalling=正在安装
InstallingLabel=正在安装 [name]，请稍候。
StatusCreateDirs=正在创建目录…
StatusExtractFiles=正在复制文件…
StatusCreateIcons=正在创建快捷方式…
StatusCreateRegistryEntries=正在注册应用…
StatusSavingUninstall=正在保存卸载信息…
StatusRunProgram=正在完成安装…
StatusRollback=正在撤销更改…
FinishedHeadingLabel=安装完成
FinishedLabelNoIcons=已安装 [name/ver]。
FinishedLabel=已安装 [name/ver]，可从开始菜单启动。
ClickFinish=点击“完成”退出安装程序。
ConfirmUninstall=确定为所有用户卸载 %1 吗？文档和个人设置将保留。
WizardUninstalling=正在卸载
UninstallStatusLabel=正在卸载 %1，请稍候。
StatusUninstalling=正在卸载 %1…
UninstalledAll=已卸载 %1。
UninstalledMost=已卸载 %1。部分文件仍在使用，请关闭相关程序后再检查。
