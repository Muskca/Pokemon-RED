package main

import (
	"bufio"
	"os"
	"strconv"
	"strings"
	"testing"
)

func TestThreeProfiles(t *testing.T) {
	d := t.TempDir()
	dir := join(d, "user", "config", "custom")
	if e := os.MkdirAll(dir, 0700); e != nil {
		t.Fatal(e)
	}
	path := join(dir, games[1]+".ini")
	raw := "[Renderer]\r\nuse_hw_shader=true\r\nuse_hw_shader\\default=true\r\nuse_hw_shader\\use_global=true\r\nframe_limit=400\r\n[Audio]\r\nvolume=77\r\n[Controls]\r\nname=Micaél\r\n[Utility]\r\ncustom_textures=false\r\n"
	if e := os.WriteFile(path, []byte(raw), 0600); e != nil {
		t.Fatal(e)
	}
	for _, n := range []int{1, 2, 3, 1} {
		p, err := choose(strconv.Itoa(n))
		if err != nil {
			t.Fatal(err)
		}
		if err = apply(d, p); err != nil {
			t.Fatal(err)
		}
		for _, game := range games {
			b, e := os.ReadFile(join(dir, game+".ini"))
			if e != nil {
				t.Fatal(e)
			}
			s := string(b)
			same, e := configure(s, p, game)
			if e != nil || same != s {
				t.Fatal("perfil no estable", s)
			}
			for _, v := range []string{"use_hw_shader=" + strconv.FormatBool(n == 3), "resolution_factor=" + map[int]string{1: "2", 2: "4", 3: "2"}[n], "graphics_api=2", "use_hw_shader\\default=false", "use_hw_shader\\use_global=false", "texture_filter=0"} {
				if strings.Count(s, v+"\r\n") != 1 {
					t.Fatal(game, v, s)
				}
			}
			if strings.Contains(s, "custom_textures=true") != (game == games[0] || game == games[1]) {
				t.Fatal("pack XY", game)
			}
			if game == games[1] {
				for _, v := range []string{"frame_limit=400", "volume=77", "name=Micaél", "preload_textures=true", "async_custom_loading=false"} {
					if !strings.Contains(s, v) {
						t.Fatal(v, s)
					}
				}
				if dest := os.Getenv("FIXTURE45"); dest != "" {
					if err = os.WriteFile(join(dest, strconv.Itoa(n)+".ini"), b, 0600); err != nil {
						t.Fatal(err)
					}
				}
			}
		}
	}
	if _, e := choose("4"); e == nil {
		t.Fatal("perfil incorrecto")
	}
	if _, e := configure("[Renderer]\n[Renderer]", options[1], games[0]); e == nil {
		t.Fatal("seccion duplicada")
	}
}
func TestReport(t *testing.T) {
	raw := "Renderer_GraphicsAPI: Vulkan\nRenderer_UseHwShader: false\nRenderer_UseShaderJit: true\nRenderer_UseResolutionFactor: 2\nRenderer_AsyncShaders: false\nRED3 slow_frame us=100000\nRED3 slow_frame us=250000\nRED3 slow_frame us=500000\nRED3 slow_frame us=1211301\n"
	s := metrics(bufio.NewScanner(strings.NewReader(raw)), options[0])
	if !strings.Contains(s, "confirmado") || !strings.Contains(s, "Maximo 1211.301 ms | >100 ms=3 | >250 ms=2 | >500 ms=1") {
		t.Fatal(s)
	}
	if !strings.Contains(metrics(bufio.NewScanner(strings.NewReader(raw)), options[2]), "sin confirmar") {
		t.Fatal("confirma perfil incorrecto")
	}
}
