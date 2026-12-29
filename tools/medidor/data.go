package main

import (
	"archive/zip"
	"bufio"
	"bytes"
	"encoding/csv"
	"fmt"
	"io"
	"math"
	"os"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"sync/atomic"
)

type clock struct{ base, freq int64 }

func (c clock) ms(q int64) float64 { return float64(q-c.base) * 1000 / float64(c.freq) }

type series struct {
	id    int
	t     []float64
	maxAt float64
	max   float64
}
type frames struct {
	n       atomic.Int64
	data    bytes.Buffer
	chains  []*series
	skipped int
	limited bool
}

func field(row []string, cols map[string]int, key string) string {
	i, ok := cols[key]
	if !ok || i >= len(row) {
		return ""
	}
	return strings.TrimSpace(row[i])
}
func number(s string) (float64, bool) {
	x, err := strconv.ParseFloat(s, 64)
	return x, err == nil && !math.IsNaN(x) && !math.IsInf(x, 0) && x >= 0
}
func optional(s string) string {
	if x, ok := number(s); ok {
		return fmt.Sprintf("%.3f", x)
	}
	return ""
}

// Only numeric metrics for the selected PID are retained. Do not join swap chains.
func (f *frames) read(r io.Reader, pid string, c clock) {
	f.data.WriteString("ms,serie,entre_presentaciones_ms,en_present_ms,gpu_activa_ms,hasta_pantalla_ms,descartada\n")
	sc := bufio.NewScanner(r)
	sc.Buffer(make([]byte, 4096), 1024*1024)
	var cols map[string]int
	byID := map[string]*series{}
	for sc.Scan() {
		if f.limited {
			continue
		}
		row, err := csv.NewReader(strings.NewReader(sc.Text())).Read()
		if err != nil || len(row) < 3 {
			f.skipped++
			continue
		}
		if strings.EqualFold(strings.TrimSpace(row[1]), "ProcessID") {
			cols = map[string]int{}
			for i, k := range row {
				cols[strings.ToLower(strings.TrimSpace(k))] = i
			}
			continue
		}
		get := func(k string) string { return field(row, cols, k) }
		if cols == nil || get("processid") != pid {
			f.skipped++
			continue
		}
		stamp := get("qpctime")
		if stamp == "" {
			stamp = get("timeinqpc")
		}
		q, err := strconv.ParseInt(stamp, 10, 64)
		dt, ok := number(get("msbetweenpresents"))
		addr := get("swapchainaddress")
		if err != nil || q < c.base || !ok || addr == "" {
			f.skipped++
			continue
		}
		s := byID[addr]
		if s == nil {
			if len(byID) >= 1024 {
				f.skipped++
				continue
			}
			s = &series{id: len(byID) + 1}
			byID[addr] = s
			f.chains = append(f.chains, s)
		}
		drop := get("dropped")
		if drop != "0" && drop != "1" {
			drop = ""
		}
		at := c.ms(q)
		fmt.Fprintf(&f.data, "%.3f,%d,%.3f,%s,%s,%s,%s\n", at, s.id, dt, optional(get("msinpresentapi")), optional(get("msgpuactive")), optional(get("msuntildisplayed")), drop)
		if dt > 0 {
			s.t = append(s.t, dt)
			if dt > s.max {
				s.max = dt
				s.maxAt = at
			}
		}
		if f.n.Add(1) >= 750000 {
			f.limited = true
		}
	}
	if sc.Err() != nil {
		f.skipped++
		io.Copy(io.Discard, r)
	}
}
func (f *frames) summary() string {
	var b bytes.Buffer
	fmt.Fprintf(&b, "Presentaciones válidas de Windows = %d. Filas omitidas = %d. Límite alcanzado = %t.\n", f.n.Load(), f.skipped, f.limited)
	if f.n.Load() == 0 {
		b.WriteString("SIN DATOS de presentación. No se puede deducir fluidez. Revisar permisos de Windows y compatibilidad con el controlador.\n")
	}
	for _, s := range f.chains {
		sort.Float64s(s.t)
		n := len(s.t)
		if n == 0 {
			continue
		}
		gt := func(x float64) int { return n - sort.Search(n, func(i int) bool { return s.t[i] > x }) }
		fmt.Fprintf(&b, "Serie %d, %d intervalos. Mediana %.2f ms, p95 %.2f ms, p99 %.2f ms. Máximo %.2f ms en t=%.3f s. Intervalos >100 ms = %d, >250 ms = %d, >500 ms = %d.\n", s.id, n, s.t[(n-1)/2], s.t[(95*n-1)/100], s.t[(99*n-1)/100], s.max, s.maxAt/1000, gt(100), gt(250), gt(500))
	}
	return b.String()
}

// Strict whitelist. Never copy arbitrary log text, paths, save names or game IDs.
var perfLine = regexp.MustCompile(`^\[ *(\d+\.\d{6})\] (?:Core|Render(?:\.OpenGL)?|Service\.FS) <Info> [^\r\n]*?: RED3 (preload (?:records=\d+ binary=\d+ built=\d+ geometry=\d+ worker_limit=\d+ read_ms=\d+ ms=\d+|cold cache, no recorded stages|incomplete, keeping transferable records|unavailable disk=(?:true|false|0|1) hardware=(?:true|false|0|1))|slow_frame us=\d+ gpu_commands_us=\d+ swap_us=\d+ stages=\d+ compile_link_us=\d+ rom_us=\d+ cache_write_us=\d+|compile_link stage=(?:VS|GS|FS) ms=\d+(?: us=\d+ tid=\d+)?|gpu_wait us=\d+|rom_read us=\d+ bytes=\d+|cache_write ms=\d+|session live_vs=\d+ live_fs=\d+ live_gs=\d+ reused_fs=\d+)$`)

func writeReport(path string, files map[string][]byte) error {
	f, e := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	z := zip.NewWriter(f)
	for _, name := range []string{"Resumen.txt", "Marcas.csv", "Recursos.csv", "Presentaciones.csv", "Motor.txt", "Intervalos-motor.csv", "GPU.csv"} {
		p := files[name]
		if len(p) == 0 {
			continue
		}
		var w io.Writer
		w, e = z.Create(name)
		if e == nil {
			_, e = w.Write(p)
		}
		if e != nil {
			break
		}
	}
	if err := z.Close(); e == nil {
		e = err
	}
	if err := f.Close(); e == nil {
		e = err
	}
	if e != nil {
		os.Remove(path)
	}
	return e
}

// Keep driver identifiers, RED metrics and relative times only.
var bufferLine = regexp.MustCompile(`^\[ *(\d+\.\d{6})\] (?:Core|Render\.OpenGL) <Info> [^\r\n]*?: RED4 (build=[\d.]+ base=[\d.]+ tid=\d+ version=[a-zA-Z0-9 ,()_.+-]+ vendor=[a-zA-Z0-9 ,()_.+-]+ gpu=[a-zA-Z0-9 ,()_.+-]+|setup stream=[a-z]+ bytes=\d+ regions=\d+ persistent=(?:false|true) padded=(?:false|true)|fallback stream=[a-z]+ reason=(?:wait|allocation|fence|capability)|op stream=[a-z]+ call=[a-z_]+ ns=\d+ offset=\d+ bytes=\d+ flags=\d+ wrap=(?:true|false) tid=\d+ stages=\d+ shader_us=\d+|frames_us=\d+(?:,\d+)*|window tid=\d+ us=\d+ frames=\d+ max_us=\d+ gt100=\d+ gt250=\d+ gt500=\d+ stages=\d+ shader_us=\d+|stats stream=[a-z]+ call=[a-z_]+ count=\d+ sum_ns=\d+ max_ns=\d+ ge1ms=\d+ bytes=\d+ flags=\d+ wraps=\d+ last_offset=\d+ max_offset=\d+ tid=\d+|frame us=\d+ buffer_ns=\d+ max_ns=\d+ stages=\d+ shader_us=\d+)$`)

type engine struct {
	text, intervals bytes.Buffer
	n               int
	t               []int64
}

func (e *engine) parse(src io.Reader) error {
	sc := bufio.NewScanner(src)
	sc.Buffer(make([]byte, 65536), 2<<20)
	for sc.Scan() {
		var a []string
		if bytes.Contains(sc.Bytes(), []byte("RED4 ")) {
			a = bufferLine.FindStringSubmatch(sc.Text())
		} else if bytes.Contains(sc.Bytes(), []byte("RED3 ")) {
			a = perfLine.FindStringSubmatch(sc.Text())
		}
		if a == nil {
			continue
		}
		if strings.HasPrefix(a[2], "frames_us=") {
			if e.intervals.Len() == 0 {
				e.intervals.WriteString("ventana_fin_log_s,indice,duracion_us\n")
			}
			for _, s := range strings.Split(strings.TrimPrefix(a[2], "frames_us="), ",") {
				us, err := strconv.ParseInt(s, 10, 64)
				if err != nil || us < 0 {
					continue
				}
				e.t = append(e.t, us)
				fmt.Fprintf(&e.intervals, "%s,%d,%d\n", a[1], len(e.t), us)
			}
		} else {
			fmt.Fprintf(&e.text, "%s %s\n", a[1], a[2])
		}
		e.n++
	}
	return sc.Err()
}
func (e *engine) summary() string {
	n := len(e.t)
	if n == 0 {
		return "Sin serie de tiempos internos de RED 4.1. No inferir fluidez.\n"
	}
	sort.Slice(e.t, func(i, j int) bool { return e.t[i] < e.t[j] })
	gt := func(limit int64) int { return n - sort.Search(n, func(i int) bool { return e.t[i] > limit*1000 }) }
	return fmt.Sprintf("Motor, %d intervalos. p95 %.3f ms, p99 %.3f ms, máximo %.3f ms. >100 ms = %d, >250 ms = %d, >500 ms = %d.\n", n, float64(e.t[(95*n-1)/100])/1000, float64(e.t[(99*n-1)/100])/1000, float64(e.t[n-1])/1000, gt(100), gt(250), gt(500))
}
