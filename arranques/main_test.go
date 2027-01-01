package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestPartidas(t *testing.T) {
	d := t.TempDir()
	sd := join(d, "anterior", "sdmc")
	rel := join("Nintendo 3DS", "0", "0", "title", "00040000", "00055e00", "data", "00000001", "main")
	f := join(sd, rel)
	os.MkdirAll(filepath.Dir(f), 0700)
	os.WriteFile(f, []byte("pueblo"), 0600)
	os.WriteFile(join(sd, "juego.3ds"), []byte("rom"), 0600)
	check := func(p, v string) {
		b, e := os.ReadFile(join(p, rel))
		if e != nil || string(b) != v {
			t.Fatal(p, e)
		}
	}
	dest := join(d, "sdmc")
	if e := snapshot(sd, dest, true); e != nil {
		t.Fatal(e)
	}
	if _, e := os.Stat(join(dest, "juego.3ds")); !os.IsNotExist(e) {
		t.Fatal("ROM")
	}
	check(dest, "pueblo")
	os.WriteFile(join(dest, rel), []byte("ruta"), 0600)
	if snapshot(sd, dest, true) == nil {
		t.Fatal("sobrescritura")
	}
	check(sd, "pueblo")
	check(dest, "ruta")
	if e := snapshot(dest, join(d, "backup"), false); e != nil {
		t.Fatal(e)
	}
	check(join(d, "backup"), "ruta")
	if snapshot(t.TempDir(), join(d, "vacio"), true) == nil {
		t.Fatal("sin datos")
	}
}
