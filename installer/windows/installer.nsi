; FBT Stream Multichat - instalador para Windows (NSIS 3)
;
; Funciona com o OBS instalado e com o OBS portátil: copia o plugin para dentro
; da pasta do OBS escolhida (layout "obs-plugins\64bit" + "data\obs-plugins\<id>"),
; que as duas versões carregam.
;
; Gerado pelo GitHub Actions:
;   makensis /DVERSION=0.1.0 /DVI_VERSION=0.1.0.0 /DSRC=<pasta com bin e data> /DOUTFILE=<saida.exe> installer.nsi

Unicode true
ManifestDPIAware true

!include "MUI2.nsh"
!include "LogicLib.nsh"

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
!define URL "https://github.com/Fabetargt/FBT-Stream-Multichat"
!define UNINST_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\${ID}"
; Tamanho de "\data\obs-plugins\fbt-stream-multichat", para achar a pasta do OBS a partir do desinstalador
!define DATA_SUFFIX_LEN 38

Name "${NAME} ${VERSION}"
OutFile "${OUTFILE}"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
InstallDir "$PROGRAMFILES64\obs-studio"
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

!define MUI_DIRECTORYPAGE_TEXT_TOP "Escolha a pasta do OBS Studio: a que contém as pastas bin, data e obs-plugins.$\r$\n$\r$\nO OBS instalado já foi detectado automaticamente. Para o OBS portátil, clique em Procurar e escolha a pasta dele."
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

Function DirLeave
  ${IfNot} ${FileExists} "$INSTDIR\bin\64bit\obs64.exe"
    MessageBox MB_OK|MB_ICONEXCLAMATION "Não encontrei o OBS Studio nesta pasta:$\r$\n$INSTDIR$\r$\n$\r$\nEscolha a pasta que contém bin\64bit\obs64.exe."
    Abort
  ${EndIf}
  Call CheckObsClosed
FunctionEnd

Section "Plugin" SecMain
  SectionIn RO

  ; Plugin
  SetOutPath "$INSTDIR\obs-plugins\64bit"
  File "${SRC}\bin\64bit\${ID}.dll"
  File /nonfatal "${SRC}\bin\64bit\${ID}.pdb"

  ; Dados: limpa a versão anterior para não sobrar arquivo antigo
  RMDir /r "$INSTDIR\data\obs-plugins\${ID}\locale"
  RMDir /r "$INSTDIR\data\obs-plugins\${ID}\scrapers"
  RMDir /r "$INSTDIR\data\obs-plugins\${ID}\web"
  SetOutPath "$INSTDIR\data\obs-plugins\${ID}"
  File /r "${SRC}\data\*.*"

  ; Uma cópia instalada manualmente em ProgramData seria carregada duas vezes.
  ${If} ${FileExists} "$COMMONAPPDATA\obs-studio\plugins\${ID}\*.*"
    MessageBox MB_YESNO|MB_ICONQUESTION "Encontrei outra cópia do plugin em:$\r$\n$COMMONAPPDATA\obs-studio\plugins\${ID}$\r$\n$\r$\nRemover essa cópia antiga para não carregar o plugin duas vezes?" IDNO keep_old
    RMDir /r "$COMMONAPPDATA\obs-studio\plugins\${ID}"
  keep_old:
  ${EndIf}

  ; Desinstalador
  WriteUninstaller "$INSTDIR\data\obs-plugins\${ID}\uninstall.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayName" "${NAME} (plugin do OBS)"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKLM "${UNINST_KEY}" "Publisher" "${PUBLISHER}"
  WriteRegStr HKLM "${UNINST_KEY}" "URLInfoAbout" "${URL}"
  WriteRegStr HKLM "${UNINST_KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${UNINST_KEY}" "DisplayIcon" "$INSTDIR\bin\64bit\obs64.exe"
  WriteRegStr HKLM "${UNINST_KEY}" "UninstallString" '"$INSTDIR\data\obs-plugins\${ID}\uninstall.exe"'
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

  ; O desinstalador fica em <OBS>\data\obs-plugins\fbt-stream-multichat
  StrCpy $0 "$INSTDIR" -${DATA_SUFFIX_LEN}
  ${IfNot} ${FileExists} "$0\bin\64bit\obs64.exe"
    MessageBox MB_OK|MB_ICONSTOP "Não encontrei a pasta do OBS a partir de:$\r$\n$INSTDIR"
    Abort
  ${EndIf}

  Delete "$0\obs-plugins\64bit\${ID}.dll"
  Delete "$0\obs-plugins\64bit\${ID}.pdb"
  RMDir /r "$0\data\obs-plugins\${ID}"

  ; Só apaga o registro se ele aponta para esta mesma pasta (pode haver OBS portátil + instalado)
  ReadRegStr $1 HKLM "${UNINST_KEY}" "InstallLocation"
  ${If} $1 == $0
    DeleteRegKey HKLM "${UNINST_KEY}"
  ${EndIf}
SectionEnd
