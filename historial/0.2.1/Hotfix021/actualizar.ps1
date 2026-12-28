$ErrorActionPreference='Stop'
if(Get-Process -Name azahar -ErrorAction SilentlyContinue){throw 'Cerra Azahar antes de actualizar.'}
$src=Join-Path $env:PLROOT 'motor\src\citra_qt'
$bak=Join-Path $env:PLROOT 'respaldo-antes-021'
$cache=Get-Content -LiteralPath 'build\CMakeCache.txt'
$location=($cache | Where-Object {$_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*'}) -replace '^CMAKE_HOME_DIRECTORY:INTERNAL=',''
if(!$location -or [IO.Path]::GetFullPath($location) -ne (Join-Path $env:PLROOT 'motor')){throw 'La cache es de otra carpeta. Usa la instalacion donde compilaste originalmente.'}
$files=@(
 @{name='pokelink_home.h';old=@('72c3cc80e61202d96e6ff464a5306acbfbf339c7ba38d1a9af072201ee720575');next='064385fdd87f97b1095eb5f311d17d750c2090785cc353aad82aef0bd0d44361'}
)
function HexFile($p){if(Test-Path -LiteralPath $p -PathType Leaf){return (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash};return 'missing'}
foreach($f in $files){
 $target=Join-Path $src $f.name
 $payload=Join-Path $env:PLPATCH $f.name
 if((HexFile $payload) -ne $f.next){throw "El parche esta incompleto: $payload"}
 $now=HexFile $target
 if($now -eq $f.next){continue}
 if($f.old -notcontains $now){throw "Version distinta o cambios locales en $target. No se reemplaza."}
 $copy=Join-Path $bak $f.name
 if((Test-Path -LiteralPath $copy) -and (HexFile $copy) -ne $now){throw "Ya existe otro respaldo en $copy"}
}
foreach($f in $files){
 $target=Join-Path $src $f.name
 if((HexFile $target) -eq $f.next){continue}
 $copy=Join-Path $bak $f.name
 if(Test-Path -LiteralPath $target){
  [IO.Directory]::CreateDirectory((Split-Path $copy)) | Out-Null
  if(!(Test-Path -LiteralPath $copy)){[IO.File]::Copy($target,$copy)}
  if((HexFile $copy) -ne (HexFile $target)){throw 'Error de respaldo'}
 }
 $temp=$target+'.'+[guid]::NewGuid().ToString()+'.tmp'
 [IO.File]::Copy((Join-Path $env:PLPATCH $f.name),$temp)
 if((HexFile $temp) -ne $f.next){throw 'Error de copia'}
 if(Test-Path -LiteralPath $target){[IO.File]::Replace($temp,$target,($temp+".previous")); [IO.File]::Delete($temp+".previous")}else{[IO.File]::Move($temp,$target)}
 Write-Host "Actualizado $target"
}
