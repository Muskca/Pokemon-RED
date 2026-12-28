$ErrorActionPreference='Stop'
if(Get-Process -Name azahar -ErrorAction SilentlyContinue){throw 'Cerra Azahar antes de actualizar.'}
$src=Join-Path $env:PLROOT 'motor\src\citra_qt'
$bak=Join-Path $env:PLROOT 'respaldo-antes-google'
$cache=Get-Content -LiteralPath 'build\CMakeCache.txt'
$location=($cache | Where-Object {$_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*'}) -replace '^CMAKE_HOME_DIRECTORY:INTERNAL=',''
if(!$location -or [IO.Path]::GetFullPath($location) -ne (Join-Path $env:PLROOT 'motor')){throw 'La cache es de otra carpeta. Usa la instalacion donde compilaste originalmente.'}
$files=@(
@{name='pokelink_cloud.h';old=@('missing');next='895c5f16f98a261582286be7d8a1b5d42fcb7872a24fe99576a07f5aab4b2126'},
@{name='pokelink_home.h';old=@('064385fdd87f97b1095eb5f311d17d750c2090785cc353aad82aef0bd0d44361');next='60f8b2a800746499f8c14cf2dfdcb1e2cbbf763612b27ab85e55e371feeb4bf7'}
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
