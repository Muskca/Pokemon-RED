package main

import (
	"bufio"
	"fmt"
	"os"
	"path/filepath"
	"sort"
	"strconv"
	"strings"
	"time"
)

type preset struct {
	name       string
	resolution int
	hardware   bool
}

var options = []preset{
	{"Vertices CPU | Medios x2", 2, false},
	{"Vertices CPU | Altos x4", 4, false},
	{"Vertices estandar | Medios x2", 2, true},
}
var games = []string{"0004000000055D00", "0004000000055E00", "000400000011C400", "000400000011C500", "0004000000164800", "0004000000175E00", "00040000001B5000", "00040000001B5100"}

func choose(arg string) (preset, error) {
	if arg == "" {
		fmt.Println("POKEMON RED   4.5   /   Vulkan")
		for i, p := range options {
			fmt.Printf("  %d   %s\n", i+1, p.name)
		}
		fmt.Print("Elegi 1, 2 o 3 y pulsa Enter: ")
		line, e := bufio.NewReader(os.Stdin).ReadString('\n')
		if e != nil {
			return preset{}, e
		}
		arg = strings.TrimSpace(line)
	}
	i, e := strconv.Atoi(arg)
	if e != nil || i < 1 || i > len(options) {
		return preset{}, fmt.Errorf("Perfil invalido")
	}
	return options[i-1], nil
}
func setGroup(raw, group string, keys map[string]string, perGame bool) (string, error) {
	header := "[" + group + "]"
	lines := strings.Split(strings.ReplaceAll(strings.TrimPrefix(raw, "\ufeff"), "\r\n", "\n"), "\n")
	var block, out []string
	var names []string
	for k := range keys {
		names = append(names, k)
	}
	sort.Strings(names)
	block = append(block, header)
	for _, k := range names {
		block = append(block, k+"="+keys[k], k+"\\default=false")
		if perGame {
			block = append(block, k+"\\use_global=false")
		}
	}
	inside, seen := false, false
	for _, s := range lines {
		t := strings.TrimSpace(s)
		if strings.HasPrefix(t, "[") {
			inside = t == header
			if inside {
				if seen {
					return "", fmt.Errorf("Seccion duplicada %s", group)
				}
				seen = true
				out = append(out, block...)
				continue
			}
		}
		if inside {
			key, _, ok := strings.Cut(t, "=")
			name, suffix, _ := strings.Cut(strings.TrimSpace(key), "\\")
			if _, known := keys[name]; known && ok && (suffix == "" || suffix == "default" || suffix == "use_global") {
				continue
			}
		}
		out = append(out, s)
	}
	if !seen {
		out = append(block, out...)
	}
	return strings.Join(out, "\r\n"), nil
}
func configure(raw string, p preset, game string) (string, error) {
	if game == "" {
		return setGroup(raw, "Renderer", map[string]string{"use_shader_jit": "true"}, false)
	}
	s, e := setGroup(raw, "Renderer", map[string]string{
		"graphics_api": "2", "resolution_factor": strconv.Itoa(p.resolution), "use_hw_shader": strconv.FormatBool(p.hardware),
		"async_shader_compilation": "false", "use_disk_shader_cache": "true", "texture_filter": "0"}, true)
	if e != nil {
		return "", e
	}
	if game == games[0] || game == games[1] {
		return setGroup(s, "Utility", map[string]string{"custom_textures": "true", "preload_textures": "true", "async_custom_loading": "false"}, true)
	}
	return s, nil
}
func replace(path string, data []byte) error {
	tmp, e := os.CreateTemp(filepath.Dir(path), ".red45-")
	if e != nil {
		return e
	}
	defer os.Remove(tmp.Name())
	_, e = tmp.Write(data)
	if e == nil {
		e = tmp.Sync()
	}
	closeErr := tmp.Close()
	if e != nil {
		return e
	}
	if closeErr != nil {
		return closeErr
	}
	return os.Rename(tmp.Name(), path)
}
func apply(root string, p preset) error {
	dir := join(root, "user", "config")
	if e := os.MkdirAll(join(dir, "custom"), 0700); e != nil {
		return e
	}
	back := join(root, "Respaldos", "Ajustes-"+time.Now().Format("20060102-150405.000000000"))
	updates := map[string]string{}
	for _, game := range append([]string{""}, games...) {
		file := "qt-config.ini"
		if game != "" {
			file = join("custom", game+".ini")
		}
		path := join(dir, file)
		raw, e := os.ReadFile(path)
		if e != nil && !os.IsNotExist(e) {
			return e
		}
		s, err := configure(string(raw), p, game)
		if err != nil {
			return err
		}
		if s == string(raw) {
			continue
		}
		if e == nil {
			if err = clone(path, join(back, file)); err != nil {
				return err
			}
		}
		updates[path] = s
	}
	for path, s := range updates {
		if err := replace(path, []byte(s)); err != nil {
			return err
		}
	}
	return nil
}
func metrics(log *bufio.Scanner, p preset) string {
	values := map[string]string{}
	keys := []string{"Renderer_GraphicsAPI", "Renderer_UseHwShader", "Renderer_UseShaderJit", "Renderer_UseResolutionFactor", "Renderer_AsyncShaders", "Renderer_FrameLimit", "Utility_CustomTextures", "Utility_PreloadTextures", "Utility_AsyncCustomLoading"}
	var peak, n100, n250, n500, n int
	for log.Scan() {
		line := log.Text()
		for _, key := range keys {
			if _, rest, found := strings.Cut(line, key+": "); found {
				values[key] = strings.TrimSpace(rest)
			}
		}
		if _, rest, ok := strings.Cut(line, "RED3 slow_frame us="); ok {
			field, _, _ := strings.Cut(rest, " ")
			v, e := strconv.Atoi(field)
			if e != nil {
				continue
			}
			n++
			if v > peak {
				peak = v
			}
			if v > 100000 {
				n100++
			}
			if v > 250000 {
				n250++
			}
			if v > 500000 {
				n500++
			}
		}
	}
	result := "RED 4.5 | " + p.name + "\r\n"
	for _, key := range keys {
		result += key + "=" + values[key] + "\r\n"
	}
	if log.Err() != nil {
		return result + "Registro incompleto\r\n"
	}
	if values["Renderer_GraphicsAPI"] == "Vulkan" && values["Renderer_UseHwShader"] == strconv.FormatBool(p.hardware) && values["Renderer_UseShaderJit"] == "true" && values["Renderer_UseResolutionFactor"] == strconv.Itoa(p.resolution) && values["Renderer_AsyncShaders"] == "false" {
		result += "Perfil de vertices y resolucion confirmado en el ultimo juego\r\n"
	} else {
		result += "Perfil sin confirmar\r\n"
	}
	if n == 0 {
		return result + "Sin intervalos lentos RED3 registrados\r\n"
	}
	return result + fmt.Sprintf("Intervalos internos de la sesion | Maximo %.3f ms | >100 ms=%d | >250 ms=%d | >500 ms=%d\r\n", float64(peak)/1000, n100, n250, n500)
}
func report(p preset, start time.Time, previous os.FileInfo) {
	f, e := os.Open(join("user", "log", "azahar_log.txt"))
	if e != nil {
		return
	}
	defer f.Close()
	stat, e := f.Stat()
	if e != nil || (previous != nil && os.SameFile(previous, stat) && stat.ModTime().Equal(previous.ModTime()) && stat.Size() == previous.Size()) {
		return
	}
	scanner := bufio.NewScanner(f)
	scanner.Buffer(make([]byte, 65536), 4<<20)
	s := metrics(scanner, p)
	path := "Resultado-RED45-" + start.Format("20060102-150405.000") + ".txt"
	if e := os.WriteFile(path, []byte(s), 0600); e != nil {
		fmt.Println(e)
	}
}
