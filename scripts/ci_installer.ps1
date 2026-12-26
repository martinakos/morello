# Check that the Windows installer works next to the original CherryTree and cherrytree-docmodel:
# install all of them, open a document and uninstall. Usage: ci_installer.ps1 SETUP_PROGRAM
# It installs and uninstalls programs: only for a computer of the GitHub workflows.
param([Parameter(Mandatory)] [string] $Setup)
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
trap {
  Write-Host "::error title=Installer::line $($_.InvocationInfo.ScriptLineNumber): $_"
  exit 1
}
if (!$env:GITHUB_ACTIONS) { throw 'Only for the GitHub workflows' }

$originalUrl = 'https://github.com/giuspen/cherrytree/releases/download/v1.7.4/cherrytree_1.7.4.0_win64_setup.exe'
$originalSetup = Join-Path $env:RUNNER_TEMP 'original_setup.exe'
$originalExe = Join-Path $env:ProgramFiles 'CherryTree\ucrt64\bin\cherrytree.exe'
$docModelUrl = 'https://github.com/martinakos/cherrytree-docmodel/releases/download/v1.7.4-docmodel.24/cherrytree-docmodel_1.7.4.24_win64_setup.exe'
$docModelSetup = Join-Path $env:RUNNER_TEMP 'docmodel_setup.exe'
$docModelExe = Join-Path $env:ProgramFiles 'CherryTree DocModel\ucrt64\bin\cherrytree-docmodel.exe'
$morelloExe = Join-Path $env:ProgramFiles 'Morello\ucrt64\bin\morello.exe'

function Assert([bool] $Condition, [string] $Message) {
  if (!$Condition) {
    Write-Host "::error title=Installer::$Message"
    exit 1
  }
  Write-Host "ok: $Message"
}

function Install([string] $Program) {
  $process = Start-Process $Program -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru
  $null = $process.Handle # without this the exit code is not kept
  Assert $process.WaitForExit(300000) "$(Split-Path $Program -Leaf) finishes"
  Assert ($process.ExitCode -eq 0) "$(Split-Path $Program -Leaf) ends without an error"
}

function Get-FileType([string] $Extension) {
  $key = Get-Item "Registry::HKEY_CLASSES_ROOT\$Extension" -ErrorAction SilentlyContinue
  if ($key) { $key.GetValue('') }
}

function Test-OpenWith([string] $Extension) {
  $key = Get-Item "Registry::HKEY_CLASSES_ROOT\$Extension\OpenWithProgids" -ErrorAction SilentlyContinue
  [bool] ($key -and ($key.GetValueNames() -contains 'MorelloB'))
}

function Get-Uninstaller {
  $key = 'Registry::HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{7B0E5C64-8E0D-4B3E-9C5B-2D1F6A93E8B7}_is1'
  (Get-ItemProperty $key).UninstallString.Trim('"')
}

function Assert-Others([string] $When) {
  Assert (Test-Path $originalExe) "the original is installed $When"
  Assert ((Get-FileType '.ctb') -eq 'CherryTreeB') "the original opens its documents $When"
  Assert (Test-Path $docModelExe) "DocModel is installed $When"
  Assert ((Get-FileType '.ctbx') -eq 'CherryTreeDocModelB') "DocModel opens its documents $When"
}

function Assert-Morello([string] $When) {
  Assert (Test-Path $morelloExe) "Morello is installed $When"
  Assert ((Test-OpenWith '.ctbx') -and (Test-OpenWith '.ctb')) "Morello is in the Open With list $When"
  Assert (Test-Path (Get-Uninstaller)) "the uninstaller of Morello is there $When"
}

Invoke-WebRequest -UseBasicParsing $originalUrl -OutFile $originalSetup
Invoke-WebRequest -UseBasicParsing $docModelUrl -OutFile $docModelSetup
Install $originalSetup
Install $docModelSetup
Assert-Others 'at the start'

Install $Setup
Assert-Others 'after Morello'
Assert-Morello 'after the others'

Install $Setup
Assert-Others 'after an update of Morello'
Assert-Morello 'after an update of Morello'

Install $originalSetup
Install $docModelSetup
Assert-Others 'after an update of the others'
Assert-Morello 'after an update of the others'

$document = Join-Path $env:RUNNER_TEMP 'installed.ctbx'
Copy-Item (Get-ChildItem 'tests\data_*\test_*.ctb' | Select-Object -First 1).FullName $document
# what the Open With list runs
$command = (Get-Item 'Registry::HKEY_CLASSES_ROOT\MorelloB\shell\open\command').GetValue('')
Assert ($command -eq "`"$morelloExe`" `"%1`"") "the Open With command is the installed program: $command"
$opened = Start-Process $morelloExe -ArgumentList "`"$document`"" -PassThru
Start-Sleep 10
$opened.Refresh()
Assert (!$opened.HasExited) 'the installed program opens a document and keeps running'
$opened | Stop-Process -Force
$opened.WaitForExit()

Install (Get-Uninstaller)
for ($i = 0; $i -lt 30 -and (Test-Path $morelloExe); ++$i) { Start-Sleep 1 }
Assert (!(Test-Path $morelloExe)) 'Morello is uninstalled'
Assert (!(Test-OpenWith '.ctbx') -and !(Test-OpenWith '.ctb')) 'it is no longer in the Open With list'
Assert-Others 'after Morello is uninstalled'
Write-Host '::notice title=Installer::works next to the original CherryTree and DocModel'
