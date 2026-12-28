$ErrorActionPreference='Stop'
if(Get-Process -Name azahar -ErrorAction SilentlyContinue){throw 'Cerra Azahar antes de actualizar.'}
$src=Join-Path $env:PLROOT 'motor\src\citra_qt'
$bak=Join-Path $env:PLROOT 'respaldo-antes-02'
$cache=Get-Content -LiteralPath 'build\CMakeCache.txt'
$location=($cache | Where-Object {$_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*'}) -replace '^CMAKE_HOME_DIRECTORY:INTERNAL=',''
if(!$location -or [IO.Path]::GetFullPath($location) -ne (Join-Path $env:PLROOT 'motor')){throw 'La cache es de otra carpeta. Usa la instalacion donde compilaste originalmente.'}
$files=@(
 @{name='pokelink_home.h';old=@('missing');next='72c3cc80e61202d96e6ff464a5306acbfbf339c7ba38d1a9af072201ee720575'},
 @{name='multiplayer\host_room.cpp';old=@('0d71c0aed2c0a64ab1dc51079d550a33670da214291c8aa382e4dfb47bf16d90');next='bc3ce7d800a2221ddb78be6d3e3dd9aadfbaf01f57aeda0fa29a882ee29b2906'},
 @{name='citra_qt.cpp';old=@('9aea66e4fcc176011b53c62e76655cc30aece7dfa71a15b0a9e59ffb81727955','395df3a0883e1d03963fce646dacbb1632f3565b44507f115ce9b6ea8873997b');next='cb9ed21ed49590b0ca2d7823817814e8c74595ec12c314e10252ac99b20b9051'}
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
