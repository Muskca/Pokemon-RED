package main

import (
	"archive/zip"
	"io"
	"path/filepath"
	"strings"
	"testing"
)

func TestIntervals(t *testing.T) {
	in := "Application,ProcessID,SwapChainAddress,msBetweenPresents,msInPresentAPI,msGPUActive,msUntilDisplayed,Dropped,QPCTime\n" +
		"a,5,0x456,100,1,0,3,0,1000\na,5,0x456,250,1,0,3,0,1250\na,5,0x456,500,1,0,3,0,1750\n" +
		"a,5,0x456,501,1,0,3,0,2251\na,5,0x452,9875.6,1,0,3,1,12127\n" +
		"b,3,0x111,9000,1,0,3,0,99999\na,5,0x452,NaN,1,0,3,0,13000\ninvalid\n"
	var f frames
	f.read(strings.NewReader(in), "5", clock{1000, 1000})
	s := f.summary()
	if len(f.chains) != 2 || f.skipped != 3 || f.n.Load() != 5 || !strings.Contains(s, ">100 ms = 3, >250 ms = 2, >500 ms = 1") || !strings.Contains(s, "9875.60 ms en t=11.127 s") || strings.Contains(f.data.String(), "0x456") {
		t.Fatal(s)
	}
}
func TestNoPresent(t *testing.T) {
	var f frames
	f.read(strings.NewReader(""), "5", clock{1, 1})
	if !strings.Contains(f.summary(), "SIN DATOS") {
		t.Fatal("Missing ETW warning")
	}
}
func TestFilterAndReport(t *testing.T) {
	const p = "[   1.123456] Render.OpenGL <Info> gl_stream_buffer.cpp:Map:140: "
	in := p + "RED4 build=4.1 base=2127.1.1 tid=143 version=4.6.0 Core Profile Context 25.1 vendor=ATI Technologies Inc. gpu=GPU Test (TM)\n" +
		p + "RED4 setup stream=vertex bytes=33554432 regions=2 persistent=true padded=true\n" +
		p + "RED4 frames_us=100000,250000,500000,500001,2000\n" +
		p + "RED4 op stream=vertex call=map ns=999000001 offset=0 bytes=16777216 flags=90 wrap=true tid=143 stages=0 shader_us=0\n" +
		p + "RED3 compile_link stage=VS ms=10 us=10332 tid=48\n" +
		p + "RED3 preload records=12 binary=11 built=1 geometry=1 worker_limit=1 read_ms=3 ms=9\n" +
		p + "RED4 stats stream=vertex call=map count=1 sum_ns=100 max_ns=100 ge1ms=0 bytes=13 flags=4 wraps=1 last_offset=0 max_offset=0 tid=1\n" +
		"[   4.000001] Core <Info> foo: RED3 slow_frame us=90001 gpu_commands_us=1 swap_us=2 stages=0 compile_link_us=0 rom_us=3 cache_write_us=4\n" +
		p + "RED4 fallback stream=vertex reason=wait\n" + p + "RED4 frames_us=123 private.txt\n" + p + "path=C:/private.txt\n" + p + "RED4 build=4.1 base=2127.1.1 tid=9 version=C:/private.txt vendor=AMD gpu=123\n"
	var e engine
	if err := e.parse(strings.NewReader(in)); err != nil {
		t.Fatal(err)
	}
	if e.n != 9 || !strings.Contains(e.summary(), "p99 500.001 ms") || !strings.Contains(e.summary(), ">100 ms = 3, >250 ms = 2, >500 ms = 1") || strings.Contains(e.text.String(), "private") {
		t.Fatal(e.n, e.text.String())
	}
	path := filepath.Join(t.TempDir(), "test.zip")
	files := map[string][]byte{"Motor.txt": e.text.Bytes(), "Intervalos-motor.csv": e.intervals.Bytes(), "Resumen.txt": []byte(e.summary()), "extra.txt": []byte("private")}
	if err := writeReport(path, files); err != nil {
		t.Fatal(err)
	}
	if writeReport(path, files) == nil {
		t.Fatal("overwrote prior report")
	}
	r, err := zip.OpenReader(path)
	if err != nil {
		t.Fatal(err)
	}
	defer r.Close()
	if len(r.File) != 3 {
		t.Fatal("unexpected files")
	}
	for _, f := range r.File {
		fi, err := f.Open()
		if err != nil {
			t.Fatal(err)
		}
		b, err := io.ReadAll(fi)
		fi.Close()
		if err != nil || strings.Contains(string(b), "private") {
			t.Fatal("invalid report")
		}
	}
}
