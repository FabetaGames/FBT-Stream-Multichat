; FBT Stream Multichat - instalador para Windows (NSIS 3)
;
; Funciona com o OBS instalado e com o OBS portátil, no layout novo de plugins
; do OBS 33 (pasta "plugins\<id>") e no layout antigo (obs-plugins\64bit).
;
; Gerado pelo GitHub Actions:
;   makensis /DVERSION=0.1.0 /DVI_VERSION=0.1.0.0 /DSRC=<pasta com bin e data> /DOUTFILE=<saida.exe> installer.nsi

Unicode true
ManifestDPIAware true

!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"

!ifndef VERSION
  !define VERSION "0.0.0"
!endif
!ifndef VI_VERSION
  !define VI_VERSION "0.0.0.0"
!endif
!ifndef SRC
  !error "Defina /DSRC=<pasta que contém bin\64bit e data>"
!endif
!ifndef OUTFILE
  !define OUTFILE "fbt-stream-multichat-installer.exe"
!endif

!define NAME "FBT Stream Multichat"
!define ID "fbt-stream-multichat"
!define PUBLISHER "Fabetargt"
!define URL "https://github.com/FabetaGames/FBT-Stream-Multichat"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${ID}"
; Tamanho de "\data\obs-plugins\fbt-stream-multichat", para achar a pasta do OBS a partir do desinstalador
!define DATA_SUFFIX_LEN 38

Name "${NAME} ${VERSION}"
OutFile "${OUTFILE}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
; The trailing backslash stops NSIS from appending "obs-studio" to a folder chosen with Browse.
InstallDir "$PROGRAMFILES64\obs-studio\"
BrandingText "${NAME} ${VERSION}"
ShowInstDetails show
ShowUninstDetails show

VIProductVersion "${VI_VERSION}"
VIAddVersionKey /LANG=0 "ProductName" "${NAME}"
VIAddVersionKey /LANG=0 "ProductVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileVersion" "${VERSION}"
VIAddVersionKey /LANG=0 "FileDescription" "Instalador do plugin ${NAME} para OBS Studio"
VIAddVersionKey /LANG=0 "CompanyName" "${PUBLISHER}"
VIAddVersionKey /LANG=0 "LegalCopyright" "GPL-3.0"

; ---------------------------------------------------------------- páginas

!define MUI_ABORTWARNING

!define MUI_WELCOMEPAGE_TITLE "Instalar o ${NAME}"
!define MUI_WELCOMEPAGE_TEXT "Este assistente instala o plugin ${NAME} ${VERSION} no OBS Studio.$\r$\n$\r$\nFunciona com o OBS instalado e com o OBS portátil.$\r$\n$\r$\nFeche o OBS antes de continuar."
!insertmacro MUI_PAGE_WELCOME

!define MUI_DIRECTORYPAGE_TEXT_TOP "Escolha a pasta do OBS Studio: a que contém as pastas bin e data.$\r$\n$\r$\nO OBS instalado já foi detectado automaticamente. Para o OBS portátil, clique em Procurar e escolha a pasta dele."
!define MUI_DIRECTORYPAGE_TEXT_DESTINATION "Pasta do OBS Studio"
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE DirLeave
!insertmacro MUI_PAGE_DIRECTORY

!insertmacro MUI_PAGE_INSTFILES

!define MUI_FINISHPAGE_TITLE "Pronto!"
!define MUI_FINISHPAGE_TEXT "O ${NAME} foi instalado.$\r$\n$\r$\nAbra o OBS e vá em Ferramentas > ${NAME}: Configurações para adicionar suas plataformas.$\r$\n$\r$\nPara desinstalar, use Configurações do Windows > Aplicativos."
!define MUI_FINISHPAGE_LINK "Página do projeto"
!define MUI_FINISHPAGE_LINK_LOCATION "${URL}"
!insertmacro MUI_PAGE_FINISH

!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES

!insertmacro MUI_LANGUAGE "PortugueseBR"

; ---------------------------------------------------------------- OBS aberto?

!macro CHECK_OBS_CLOSED UN
Function ${UN}CheckObsClosed
  check:
    nsExec::ExecToStack '"$SYSDIR\cmd.exe" /c tasklist /FI "IMAGENAME eq obs64.exe" /NH | "$SYSDIR\find.exe" /I "obs64.exe"'
    Pop $0 ; código de saída: 0 = encontrou o processo
    Pop $1
    ${If} $0 == 0
      MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "O OBS Studio está aberto.$\r$\n$\r$\nFeche o OBS e clique em Repetir." IDRETRY check
      Abort
    ${EndIf}
FunctionEnd
!macroend
!insertmacro CHECK_OBS_CLOSED ""
!insertmacro CHECK_OBS_CLOSED "un."

; ---------------------------------------------------------------- instalação

; Where this OBS loads third-party plugins from:
;   OBS 33+ instalado : C:\ProgramData\obs-studio\plugins\<id>\<id>.dll  + ...\<id>\data
;   OBS 33+ portátil  : <OBS>\plugins\<id>\<id>.dll                       + ...\<id>\data
;   OBS 32 e anteriores: <OBS>\obs-plugins\64bit\<id>.dll + <OBS>\data\obs-plugins\<id>
; OBS 33 only loads its own plugins from "core", so nothing of ours may go there.
Var DllDir
Var DataDir
Var UninstDir
Var ObsExe
Var NewLayout
Var Portable

Function .onInit
  SetRegView 64
  SetShellVarContext all
  ; O instalador oficial do OBS grava a pasta aqui.
  ReadRegStr $0 HKLM "Software\OBS Studio" ""
  ${If} $0 != ""
  ${AndIf} ${FileExists} "$0\bin\64bit\obs64.exe"
    StrCpy $INSTDIR $0
  ${EndIf}
FunctionEnd

Function FoundObsExe
  StrCpy $ObsExe $R9
  Push "StopLocate"
FunctionEnd

Function FindLayout
  StrCpy $ObsExe ""
  ${If} ${FileExists} "$INSTDIR\bin\64bit\obs64.exe"
    StrCpy $ObsExe "$INSTDIR\bin\64bit\obs64.exe"
  ${Else}
    ${Locate} "$INSTDIR" "/L=F /M=obs64.exe /G=1" "FoundObsExe"
  ${EndIf}

  ; Portátil: tem a pasta config ou um arquivo de modo portátil na raiz.
  StrCpy $Portable 0
  ${If} ${FileExists} "$INSTDIR\config\*.*"
  ${OrIf} ${FileExists} "$INSTDIR\portable_mode.txt"
  ${OrIf} ${FileExists} "$INSTDIR\obs_portable_mode.txt"
  ${OrIf} ${FileExists} "$INSTDIR\portable_mode"
  ${OrIf} ${FileExists} "$INSTDIR\obs_portable_mode"
    StrCpy $Portable 1
  ${EndIf}

  ; OBS 33+: os plugins do próprio OBS ficam em "core".
  StrCpy $NewLayout 0
  ${If} ${FileExists} "$INSTDIR\core\*.*"
    StrCpy $NewLayout 1
  ${EndIf}

  ${If} $NewLayout == 1
    ${If} $Portable == 1
      StrCpy $UninstDir "$INSTDIR\plugins\${ID}"
    ${Else}
      StrCpy $UninstDir "$COMMONAPPDATA\obs-studio\plugins\${ID}"
    ${EndIf}
    StrCpy $DllDir "$UninstDir"
    StrCpy $DataDir "$UninstDir\data"
  ${Else}
    StrCpy $DllDir "$INSTDIR\obs-plugins\64bit"
    StrCpy $DataDir "$INSTDIR\data\obs-plugins\${ID}"
    StrCpy $UninstDir "$DataDir"
  ${EndIf}
FunctionEnd

Function DirLeave
  Call FindLayout
  ${If} $ObsExe == ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "Não encontrei o OBS Studio nesta pasta:$\r$\n$INSTDIR$\r$\n$\r$\nEscolha a pasta principal do OBS (a que tem as pastas bin e data)."
    Abort
  ${EndIf}
  Call CheckObsClosed
FunctionEnd

; Removes copies left by older installers or manual installs in places OBS 33 ignores
; or flags as legacy, so only one copy of the plugin exists.
Function CleanOldCopies
  ; 0.1.1 put the dll next to obs-browser.dll; read where from its uninstall.ini.
  ReadINIStr $0 "$INSTDIR\data\obs-plugins\${ID}\uninstall.ini" "paths" "dll"
  ${If} $0 != ""
  ${AndIf} $0 != $DllDir
    Delete "$0\${ID}.dll"
    Delete "$0\${ID}.pdb"
  ${EndIf}
  Delete "$INSTDIR\core\obs-browser\${ID}.dll"
  Delete "$INSTDIR\core\obs-browser\${ID}.pdb"
  Delete "$INSTDIR\bin\64bit\${ID}.dll"
  Delete "$INSTDIR\bin\64bit\${ID}.pdb"
  ${If} $NewLayout == 1
    Delete "$INSTDIR\obs-plugins\64bit\${ID}.dll"
    Delete "$INSTDIR\obs-plugins\64bit\${ID}.pdb"
    RMDir /r "$INSTDIR\data\obs-plugins\${ID}"
    ; Portátil ignora ProgramData, e o instalado ignora <OBS>\plugins: não mexe na outra cópia.
  ${Else}
    ; OBS antigo: uma cópia manual em ProgramData seria carregada duas vezes.
    ${If} ${FileExists} "$COMMONAPPDATA\obs-studio\plugins\${ID}\*.*"
      MessageBox MB_YESNO|MB_ICONQUESTION "Encontrei outra cópia do plugin em:$\r$\n$COMMONAPPDATA\obs-studio\plugins\${ID}$\r$\n$\r$\nRemover essa cópia antiga para não carregar o plugin duas vezes?" IDNO keep_old
      RMDir /r "$COMMONAPPDATA\obs-studio\plugins\${ID}"
    keep_old:
    ${EndIf}
  ${EndIf}
FunctionEnd

Section "Plugin" SecMain
  SectionIn RO
  Call CleanOldCopies
  DetailPrint "Plugin: $DllDir\${ID}.dll"
  DetailPrint "Dados: $DataDir"

  ; Plugin
  SetOutPath "$DllDir"
  File "${SRC}\bin\64bit\${ID}.dll"
  File /nonfatal "${SRC}\bin\64bit\${ID}.pdb"

  ; Dados: limpa a versão anterior para não sobrar arquivo antigo
  RMDir /r "$DataDir\locale"
  RMDir /r "$DataDir\scrapers"
  RMDir /r "$DataDir\web"
  SetOutPath "$DataDir"
  File /r "${SRC}\data\*.*"

  ; Desinstalador: guarda onde cada parte foi instalada
  WriteINIStr "$UninstDir\uninstall.ini" "paths" "obs" "$INSTDIR"
  WriteINIStr "$UninstDir\uninstall.ini" "paths" "dll" "$DllDir"
  WriteINIStr "$UninstDir\uninstall.ini" "paths" "data" "$DataDir"
  WriteUninstaller "$UninstDir\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${NAME} (plugin do OBS)"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "${URL}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$ObsExe"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$UninstDir\uninstall.exe"'
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${UNINST_KEY}" "NoRepair" 1
SectionEnd

; ---------------------------------------------------------------- desinstalação

Function un.onInit
  SetRegView 64
  SetShellVarContext all
FunctionEnd

Section "Uninstall"
  Call un.CheckObsClosed

  ; O desinstalador fica na pasta de dados do plugin, junto com uninstall.ini
  ReadINIStr $0 "$INSTDIR\uninstall.ini" "paths" "obs"
  ReadINIStr $1 "$INSTDIR\uninstall.ini" "paths" "dll"
  ${If} $1 == ""
    ; Instalações antigas (sem uninstall.ini): layout clássico
    StrCpy $0 "$INSTDIR" -${DATA_SUFFIX_LEN}
    StrCpy $1 "$0\obs-plugins\64bit"
  ${EndIf}

  ReadINIStr $3 "$INSTDIR\uninstall.ini" "paths" "data"

  Delete "$1\${ID}.dll"
  Delete "$1\${ID}.pdb"
  SetOutPath "$TEMP"
  ${If} $3 != ""
    RMDir /r "$3"
  ${EndIf}
  RMDir /r "$INSTDIR"

  ; Só apaga o registro se ele aponta para esta mesma pasta (pode haver OBS portátil + instalado)
  ReadRegStr $2 HKLM "${UNINST_KEY}" "InstallLocation"
  ${If} $2 == $0
    DeleteRegKey HKLM "${UNINST_KEY}"
  ${EndIf}
SectionEnd
