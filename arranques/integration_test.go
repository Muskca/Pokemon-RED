package main

import (
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"testing"
)

// Integration boundary. The subprocess stands in for the emulator and only
// touches a disposable directory. No game, network or user settings required.
func TestMain(m *testing.M) {
	if os.Getenv("RED_TEST_CHILD") == "yes" && filepath.Base(os.Args[0]) == "PokeLink-R45.exe" {
		if _, e := os.Stat(join("user", "sesion-red.lock")); e != nil {
			os.Exit(2)
		}
		if os.MkdirAll(join("user", "log"), 0700) != nil {
			os.Exit(3)
		}
		if os.WriteFile(join("user", "log", "azahar_log.txt"), []byte("Synthetic RED3 slow_frame us=102000\n"), 0600) != nil {
			os.Exit(4)
		}
		if os.Getenv("RED_TEST_FAILURE") == "yes" {
			os.Exit(10)
		}
		os.Exit(0)
	}
	os.Exit(m.Run())
}
func TestLaunchCycle(t *testing.T) {
	root := t.TempDir()
	target := join(root, "RED prueba con espacios y ñ")
	if err := os.Mkdir(target, 0700); err != nil {
		t.Fatal(err)
	}
	testexe, err := os.Executable()
	if err != nil {
		t.Fatal(err)
	}
	if err = clone(testexe, join(target, "PokeLink-R45.exe")); err != nil {
		t.Fatal(err)
	}
	if err = os.Chmod(join(target, "PokeLink-R45.exe"), 0700); err != nil {
		t.Fatal(err)
	}
	rel := join("Nintendo 3DS", "00", "00", "title", "00040000", "00055e00", "data", "01", "main")
	sd := join(root, "anterior", "sdmc")
	if err = os.MkdirAll(filepath.Dir(join(sd, rel)), 0700); err != nil {
		t.Fatal(err)
	}
	if err = os.WriteFile(join(sd, rel), []byte("datos-de-prueba"), 0600); err != nil {
		t.Fatal(err)
	}
	for i := 1; i <= 3; i++ {
		path := join(target, fmt.Sprintf("Modo %d.exe", i))
		c := exec.Command("go", "build", "-trimpath", "-ldflags", fmt.Sprintf("-s -w -X main.direct=%d", i), "-o", path, ".")
		if data, err := c.CombinedOutput(); err != nil {
			t.Fatal(err, string(data))
		}
		launch := func(failure bool, args ...string) error {
			cmd := exec.Command(path, args...)
			cmd.Dir = root
			cmd.Env = append(os.Environ(), "RED_TEST_CHILD=yes")
			if failure {
				cmd.Env = append(cmd.Env, "RED_TEST_FAILURE=yes")
			}
			data, e := cmd.CombinedOutput()
			if e != nil {
				t.Log(string(data))
			}
			return e
		}
		if i == 1 {
			if launch(false, sd) != nil {
				t.Fatal("import")
			}
			if launch(false, sd) == nil {
				t.Fatal("overwrite")
			}
			if err = os.Mkdir(join(target, "user", "sesion-red.lock"), 0700); err != nil {
				t.Fatal(err)
			}
			if launch(false) == nil {
				t.Fatal("lock")
			}
			if err = os.Remove(join(target, "user", "sesion-red.lock")); err != nil {
				t.Fatal(err)
			}
		}
		if e := launch(false); e != nil {
			t.Fatal(e)
		}
		ini, e := os.ReadFile(join(target, "user", "config", "custom", games[1]+".ini"))
		if e != nil || !strings.Contains(string(ini), fmt.Sprintf("use_hw_shader=%t", i == 3)) || !strings.Contains(string(ini), fmt.Sprintf("resolution_factor=%d", options[i-1].resolution)) {
			t.Fatal("unexpected settings", e)
		}
		if i == 3 && launch(true) == nil {
			t.Fatal("missing exit error")
		}
		if _, e := os.Stat(join(target, "user", "sesion-red.lock")); !os.IsNotExist(e) {
			t.Fatal("stale lock")
		}
	}
	for _, phase := range []string{"antes", "despues"} {
		files, e := filepath.Glob(join(target, "Respaldos", "*-"+phase, "sdmc", rel))
		if e != nil || len(files) != 4 {
			t.Fatal(phase, e, files)
		}
		for _, file := range files {
			data, e := os.ReadFile(file)
			if e != nil || string(data) != "datos-de-prueba" {
				t.Fatal("backup", e)
			}
		}
	}
	files, e := filepath.Glob(join(target, "Resultado-RED45-*.txt"))
	if e != nil || len(files) < 3 {
		t.Fatal("report", e, files)
	}
	for _, file := range files {
		data, e := os.ReadFile(file)
		if e != nil || !strings.Contains(string(data), ">100 ms=1") || !strings.Contains(string(data), "sin confirmar") {
			t.Fatal("reported metric", e)
		}
	}
}
