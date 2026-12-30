$ErrorActionPreference='Stop'
$dest='C:\Program Files (x86)\Steam\steamapps\common\Kenshi\mods\Lolu_CompanionReserve\Lolu_CompanionReserve.dll'
if(!(Test-Path -LiteralPath $dest)){throw 'Existing Lolu_CompanionReserve.dll not found'}
if(Get-Process -Name kenshi_x64,kenshi -ErrorAction SilentlyContinue){throw 'Close Kenshi first'}
& "$PSScriptRoot\Build-Install.ps1" -BuildOnly
if($LASTEXITCODE -ne 0){throw 'Build failed'}

$target=Split-Path -Parent $dest
$source=Join-Path $PSScriptRoot 'Lolu_CompanionReserve'
$backup=Join-Path $PSScriptRoot ("Backup-"+(Get-Date -Format yyyyMMddHHmmss))
New-Item -ItemType Directory -Path $backup -ErrorAction Stop | Out-Null
$files=@('Lolu_CompanionReserve.dll','Lolu_CompanionReserve.mod','RE_Kenshi.json')
foreach($name in $files){
 if(!(Test-Path "$source\$name")){throw "Missing $name"}
 Copy-Item -LiteralPath "$target\$name" -Destination $backup
}
try{
 foreach($name in $files){
  Copy-Item -LiteralPath "$source\$name" -Destination "$target\$name" -Force
  if((Get-FileHash "$source\$name").Hash -ne (Get-FileHash "$target\$name").Hash){throw "Mismatch $name"}
 }
}catch{
 foreach($name in $files){Copy-Item -LiteralPath "$backup\$name" -Destination "$target\$name" -Force -ErrorAction Continue}
 throw
}
Write-Host "Installed 0.0.17. Backup: $backup"
