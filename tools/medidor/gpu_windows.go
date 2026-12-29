package main

import (
	"bytes"
	"context"
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

// Optional Windows GPU Process Memory counters. Never substitute the
// adapter-wide value for a missing per-process measurement.
func sampleGPU(ctx context.Context, pid uint32, c clock) []byte {
	var sys [32768]uint16
	r, _, _ := k.NewProc("GetSystemDirectoryW").Call(uintptr(unsafe.Pointer(&sys[0])), uintptr(len(sys)))
	if r == 0 || r >= uintptr(len(sys)) {
		return nil
	}
	pdh := syscall.NewLazyDLL(filepath.Join(syscall.UTF16ToString(sys[:]), "pdh.dll"))
	open := pdh.NewProc("PdhOpenQueryW")
	add := pdh.NewProc("PdhAddEnglishCounterW")
	collect := pdh.NewProc("PdhCollectQueryData")
	get := pdh.NewProc("PdhGetFormattedCounterArrayW")
	closeQuery := pdh.NewProc("PdhCloseQuery")
	for _, f := range []*syscall.LazyProc{open, add, collect, get, closeQuery} {
		if f.Find() != nil {
			return nil
		}
	}
	var q uintptr
	rc, _, _ := open.Call(0, 0, uintptr(unsafe.Pointer(&q)))
	if rc != 0 {
		return nil
	}
	defer closeQuery.Call(q)
	var counter uintptr
	name, _ := syscall.UTF16PtrFromString(`\GPU Process Memory(*)\Dedicated Usage`)
	rc, _, _ = add.Call(q, uintptr(unsafe.Pointer(name)), 0, uintptr(unsafe.Pointer(&counter)))
	if rc != 0 {
		return nil
	}
	type item struct {
		name        *uint16
		status, pad uint32
		value       int64
	}
	prefix := fmt.Sprintf("pid_%d_", pid)
	var out bytes.Buffer
	tick := time.NewTicker(time.Second)
	defer tick.Stop()
	for {
		select {
		case <-ctx.Done():
			return out.Bytes()
		case <-tick.C:
		}
		rc, _, _ = collect.Call(q)
		if rc != 0 {
			continue
		}
		var size, n uint32
		rc, _, _ = get.Call(counter, 0x400, uintptr(unsafe.Pointer(&size)), uintptr(unsafe.Pointer(&n)), 0)
		if uint32(rc) != 0x800007d2 || size == 0 || size > 4<<20 {
			continue
		}
		b := make([]byte, size)
		rc, _, _ = get.Call(counter, 0x400, uintptr(unsafe.Pointer(&size)), uintptr(unsafe.Pointer(&n)), uintptr(unsafe.Pointer(&b[0])))
		if rc != 0 || uint64(n)*uint64(unsafe.Sizeof(item{})) > uint64(len(b)) {
			continue
		}
		var sum int64
		valid := false
		for _, v := range unsafe.Slice((*item)(unsafe.Pointer(&b[0])), int(n)) {
			if v.status > 1 || v.value < 0 || v.name == nil {
				continue
			}
			base := uintptr(unsafe.Pointer(&b[0]))
			p := uintptr(unsafe.Pointer(v.name))
			if p < base || p >= base+uintptr(len(b)) {
				continue
			}
			remaining := (base + uintptr(len(b)) - p) / 2
			if remaining > 128 {
				remaining = 128
			}
			if !strings.HasPrefix(strings.ToLower(syscall.UTF16ToString(unsafe.Slice(v.name, int(remaining)))), prefix) {
				continue
			}
			sum += v.value
			valid = true
		}
		if valid {
			if out.Len() == 0 {
				out.WriteString("ms,memoria_dedicada_proceso_MiB\n")
			}
			fmt.Fprintf(&out, "%.3f,%.3f\n", c.ms(count(qpc)), float64(sum)/1048576)
		}
	}
}
func cacheBytes(dir string) string {
	if dir == "" {
		return "s/d"
	}
	var n int64
	root := filepath.Join(dir, "user", "shaders", "opengl")
	err := filepath.WalkDir(root, func(p string, d os.DirEntry, e error) error {
		if e != nil {
			return e
		}
		if d.Type().IsRegular() && strings.EqualFold(filepath.Ext(p), ".bin") {
			file, e := d.Info()
			if e != nil {
				return e
			}
			n += file.Size()
		}
		return nil
	})
	if err != nil {
		return "s/d"
	}
	return strconv.FormatInt(n, 10)
}
