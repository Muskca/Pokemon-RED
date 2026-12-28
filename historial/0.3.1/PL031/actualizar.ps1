$ErrorActionPreference='Stop'
if(Get-Process -Name azahar -ErrorAction SilentlyContinue){throw 'Cerra Azahar antes de actualizar.'}
$src=Join-Path $env:PLROOT 'motor\src'
$bak=Join-Path $env:PLROOT 'respaldo-antes-031'
$cache=Get-Content -LiteralPath 'build\CMakeCache.txt'
$location=($cache | Where-Object {$_ -like 'CMAKE_HOME_DIRECTORY:INTERNAL=*'}) -replace '^CMAKE_HOME_DIRECTORY:INTERNAL=',''
if(!$location -or [IO.Path]::GetFullPath($location) -ne (Join-Path $env:PLROOT 'motor')){throw 'La cache es de otra carpeta. Usa la instalacion donde compilaste originalmente.'}
$files=@(
@{name='citra_qt\pokelink_cloud.h';old=@('895c5f16f98a261582286be7d8a1b5d42fcb7872a24fe99576a07f5aab4b2126');next='870c77ce66a6b048657ca346b6e79cf94cc007f400a58521ea2077a62da80d67'},
@{name='citra_qt\pokelink_qt.h';old=@('bf80ac3bbc2d903ea20287c9a14906d8d5d59eb4bc7fe29e6f67bcc2505e8bc9');next='8a76c0766344bd96df81593dbcbee72882d973f586e4273d837f6572c3d352c2'},
@{name='common\pokelink.h';old=@('e8c985d273310a227e1a4835c18bb1d35f33a409bcd2dbfc51534bfd1c15dfd0');next='81bacaa203dde0593cb43be82f1eea7baa2475ccaf3e41ade8856856a1a6a2f9'}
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
