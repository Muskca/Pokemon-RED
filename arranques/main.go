package main

import (
	"bufio"
	"crypto/sha256"
	"fmt"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

var direct string
var join = filepath.Join

func hash(p string) (string, error) {
	f, e := os.Open(p)
	if e != nil {
		return "", e
	}
	defer f.Close()
	h := sha256.New()
	_, e = io.Copy(h, f)
	return fmt.Sprintf("%x", h.Sum(nil)), e
}
func clone(src, dst string) error {
	a, e := hash(src)
	if e != nil {
		return e
	}
	if e = os.MkdirAll(filepath.Dir(dst), 0700); e != nil {
		return e
	}
	f, e := os.Open(src)
	if e != nil {
		return e
	}
	defer f.Close()
	d, e := os.OpenFile(dst, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	_, e = io.Copy(d, f)
	if e == nil {
		e = d.Sync()
	}
	c := d.Close()
	if e != nil {
		return e
	}
	if c != nil {
		return c
	}
	b, e := hash(dst)
	if e != nil || a != b {
		return fmt.Errorf("Copia incompleta: %s", dst)
	}
	return nil
}
func snapshot(sd, dest string, importing bool) error {
	if _, e := os.Lstat(sd); os.IsNotExist(e) && !importing {
		return nil
	}
	if _, e := os.Lstat(dest); !os.IsNotExist(e) {
		return fmt.Errorf("Destino ocupado. No se reemplazo nada: %s", dest)
	}
	tmp, e := os.MkdirTemp(filepath.Dir(dest), ".parcial-")
	if e != nil {
		return e
	}
	defer os.RemoveAll(tmp)
	n := 0
	e = filepath.Walk(sd, func(p string, i os.FileInfo, err error) error {
		if err != nil {
			return err
		}
		if i.IsDir() {
			return nil
		}
		if !i.Mode().IsRegular() {
			return fmt.Errorf("Archivo especial: %s", p)
		}
		r, err := filepath.Rel(sd, p)
		if err != nil {
			return err
		}
		a := strings.Split(strings.ToLower(filepath.ToSlash(r)), "/")
		if len(a) < 8 || a[0] != "nintendo 3ds" || a[3] != "title" || a[6] != "data" {
			return nil
		}
		n++
		return clone(p, join(tmp, r))
	})
	if e != nil {
		return e
	}
	if n == 0 {
		if importing {
			return fmt.Errorf("No encontre partidas nativas. Selecciona la carpeta sdmc de RED")
		}
		return nil
	}
	if _, e = os.Lstat(dest); !os.IsNotExist(e) {
		return fmt.Errorf("El destino ya existe")
	}
	if e = os.Rename(tmp, dest); e != nil {
		return e
	}
	fmt.Println("Archivos verificados:", n, dest)
	return nil
}
func run() error {
	exe, e := os.Executable()
	if e != nil {
		return e
	}
	if e = os.Chdir(filepath.Dir(exe)); e != nil {
		return e
	}
	if e = os.MkdirAll("user", 0700); e != nil {
		return e
	}
	lock := join("user", "sesion-red.lock")
	if e = os.Mkdir(lock, 0700); e != nil {
		return fmt.Errorf("Sesion ocupada o carpeta sin permiso. Consulta LEEME.txt. %w", e)
	}
	defer os.Remove(lock)
	sd := join("user", "sdmc")
	arg := direct
	if len(os.Args) == 2 && strings.HasPrefix(os.Args[1], "--perfil=") {
		arg = strings.TrimPrefix(os.Args[1], "--perfil=")
	} else if len(os.Args) > 1 {
		src := os.Args[1]
		if !strings.EqualFold(filepath.Base(src), "sdmc") {
			return fmt.Errorf("Arrastra solo la carpeta sdmc anterior sobre IMPORTAR.cmd")
		}
		return snapshot(src, sd, true)
	}
	profile, e := choose(arg)
	if e != nil {
		return e
	}
	if e = apply(".", profile); e != nil {
		return e
	}
	if e = os.MkdirAll("Respaldos", 0700); e != nil {
		return e
	}
	save := func(phase string) error {
		if _, err := os.Stat(sd); os.IsNotExist(err) {
			return nil
		}
		folder := join("Respaldos", time.Now().Format("20060102-150405.000")+"-"+phase)
		if err := os.Mkdir(folder, 0700); err != nil {
			return err
		}
		defer os.Remove(folder)
		return snapshot(sd, join(folder, "sdmc"), false)
	}
	if e = save("antes"); e != nil {
		return e
	}
	fmt.Println("RED R4.5 |", profile.name, "| No cierres esta ventana. Guarda desde el menu del juego.")
	cmd := exec.Command(join(filepath.Dir(exe), "PokeLink-R45.exe"))
	start := time.Now()
	previous, _ := os.Stat(join("user", "log", "azahar_log.txt"))
	e = cmd.Run()
	report(profile, start, previous)
	if err := save("despues"); err != nil {
		return err
	}
	return e
}
func main() {
	if e := run(); e != nil {
		fmt.Println("Atencion:", e, "\nPresiona Enter para cerrar.")
		bufio.NewReader(os.Stdin).ReadString('\n')
		os.Exit(1)
	}
}
