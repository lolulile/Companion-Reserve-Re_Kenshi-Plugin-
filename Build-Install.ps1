[CmdletBinding()]
param(
 [string]$KenshiRoot='C:\Program Files (x86)\Steam\steamapps\common\Kenshi',
 [string]$KenshiLibRoot='C:\KenshiDev\KenshiLib_050',
 [string]$BoostRoot='C:\KenshiDev\KenshiLib_Examples_deps\boost_1_60_0',
 [switch]$BuildOnly
)
$ErrorActionPreference='Stop'
$name='Lolu_CompanionReserve'
$vs=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$proj=Join-Path $PSScriptRoot "$name.vcxproj"
$ogre=Join-Path $KenshiLibRoot 'Include\ogre'
$mygui=Join-Path $KenshiLibRoot 'Libraries\mygui\MyGUIEngine_x64.lib'
foreach($path in @($vs,$proj,$mygui,"$ogre\OgreConfig.h","$BoostRoot\boost\version.hpp","$KenshiLibRoot\Libraries\KenshiLib.lib","$KenshiLibRoot\Include\core\Functions.h")){
 if(!(Test-Path -LiteralPath $path)){throw "Missing $path"}
}
$msbuild=& $vs -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if(!$msbuild){throw 'MSBuild not found'}
$oldCL=$env:CL
$oldLink=$env:_LINK_
$buildLog=Join-Path $PSScriptRoot 'Build.log'
$out=Join-Path $PSScriptRoot 'x64\Release'
try{
 $env:CL=('{0} /I"{1}"' -f $oldCL,$ogre).Trim()
 $env:_LINK_=('{0} /DEFAULTLIB:"{1}" /DEFAULTLIB:user32.lib' -f $oldLink,$mygui).Trim()
 & $msbuild $proj /t:Rebuild /p:Configuration=Release /p:Platform=x64 /p:PlatformToolset=v100 "/p:KenshiLibRoot=$KenshiLibRoot" "/p:BoostRoot=$BoostRoot" "/p:OutDir=$out/" /fl "/flp:logfile=$buildLog;verbosity=normal"
 if($LASTEXITCODE -ne 0){throw "Build failed. See $buildLog"}
}finally{$env:CL=$oldCL; $env:_LINK_=$oldLink}
$dll=Join-Path $out "$name.dll"
$bytes=[IO.File]::ReadAllBytes($dll)
if([BitConverter]::ToUInt16($bytes,([BitConverter]::ToInt32($bytes,60)+4)) -ne 0x8664 -or !([Text.Encoding]::ASCII.GetString($bytes).Contains('startPlugin'))){throw 'Invalid plugin output'}
$payload=Join-Path $PSScriptRoot $name
Copy-Item -LiteralPath $dll -Destination $payload -Force
if($BuildOnly){Write-Host "Built $payload";return}
$mods=Join-Path $KenshiRoot 'mods'
if(!(Test-Path -LiteralPath $mods) -or !(Test-Path -LiteralPath "$KenshiRoot\KenshiLib.dll")){throw 'Check KenshiRoot and KenshiLib.dll'}
if(Get-Process -Name kenshi_x64,kenshi -ErrorAction SilentlyContinue){throw 'Close Kenshi before installation'}
$dest=Join-Path $mods $name
if(Test-Path -LiteralPath $dest){throw "Already exists. Build is in $payload. No installed files overwritten."}
New-Item -ItemType Directory -Path $dest -ErrorAction Stop | Out-Null
foreach($file in @("$name.mod","$name.dll",'RE_Kenshi.json')){
 Copy-Item -LiteralPath "$payload\$file" -Destination $dest
 if((Get-FileHash "$payload\$file").Hash -ne (Get-FileHash "$dest\$file").Hash){throw "Copy failed $file"}
}
Write-Host "Installed $dest. Enable Lolu_CompanionReserve in the Kenshi launcher."
