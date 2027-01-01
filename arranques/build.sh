#!/bin/sh
set -eu
export GO111MODULE=off
build(){
 CGO_ENABLED=0 GOOS=windows GOARCH=amd64 go build -trimpath -ldflags="-s -w -X main.direct=$1" -o "$2.exe" .
}
build '' JUGAR
build 1 '1 - CPU - Medios'
build 2 '2 - CPU - Altos'
build 3 '3 - Estandar - Medios'
