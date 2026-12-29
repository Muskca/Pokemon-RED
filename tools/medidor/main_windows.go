package main

import (
	"bytes"
	"context"
	"crypto/sha256"
	"fmt"
	"os"
	"os/exec"
	"os/signal"
	"path/filepath"
	"runtime"
	"strconv"
	"strings"
	"syscall"
	"time"
	"unsafe"
)

var (
	k          = syscall.NewLazyDLL("kernel32.dll")
	qpc        = k.NewProc("QueryPerformanceCounter")
	frequency  = k.NewProc("QueryPerformanceFrequency")
	imageName  = k.NewProc("QueryFullProcessImageNameW")
	counters   = k.NewProc("GetProcessIoCounters")
	meminfo    = k.NewProc("K32GetProcessMemoryInfo")
	u          = syscall.NewLazyDLL("user32.dll")
	foreground = u.NewProc("GetForegroundWindow")
	windowID   = u.NewProc("GetWindowThreadProcessId")
	register   = u.NewProc("RegisterHotKey")
	messages   = u.NewProc("GetMessageW")
)

func count(p *syscall.LazyProc) int64 {
	var n int64
	p.Call(uintptr(unsafe.Pointer(&n)))
	return n
}

type target struct {
	pid  uint32
	name string
}

func emulator() (target, error) {
	h, e := syscall.CreateToolhelp32Snapshot(syscall.TH32CS_SNAPPROCESS, 0)
	if e != nil {
		return target{}, e
	}
	defer syscall.CloseHandle(h)
	var p syscall.ProcessEntry32
	p.Size = uint32(unsafe.Sizeof(p))
	var t target
	for e = syscall.Process32First(h, &p); e == nil; e = syscall.Process32Next(h, &p) {
		name := strings.ToLower(syscall.UTF16ToString(p.ExeFile[:]))
		switch name {
		case "pokelink.exe", "pokelink-r3.exe", "pokelink-r42.exe", "azahar.exe":
			if t.pid != 0 {
				return target{}, fmt.Errorf("Hay varios emuladores abiertos. Deja una sola instancia y volve a abrir el medidor.")
			}
			t = target{p.ProcessID, name}
		}
	}
	if e != syscall.ERROR_NO_MORE_FILES {
		return t, e
	}
	return t, nil
}
func processDir(h syscall.Handle) string {
	buf := make([]uint16, 32768)
	n := uint32(len(buf))
	ok, _, _ := imageName.Call(uintptr(h), 0, uintptr(unsafe.Pointer(&buf[0])), uintptr(unsafe.Pointer(&n)))
	if ok == 0 {
		return ""
	}
	return filepath.Dir(syscall.UTF16ToString(buf[:n]))
}

type sample struct {
	cpu                uint64
	at                 int64
	mem, read, write   uint64
	ioOK, memOK, cpuOK bool
	focus              bool
	created            int64
}

func ticks(f syscall.Filetime) uint64 { return uint64(f.HighDateTime)<<32 | uint64(f.LowDateTime) }
func snap(h syscall.Handle, pid uint32) sample {
	var s sample
	var created, exited, kt, ut syscall.Filetime
	s.at = count(qpc)
	s.cpuOK = syscall.GetProcessTimes(h, &created, &exited, &kt, &ut) == nil
	s.created = created.Nanoseconds()
	s.cpu = ticks(kt) + ticks(ut)
	var io [6]uint64
	ok, _, _ := counters.Call(uintptr(h), uintptr(unsafe.Pointer(&io[0])))
	s.ioOK = ok != 0
	s.read = io[3]
	s.write = io[4]
	var mem struct {
		size, failures uint32
		peak, working  uintptr
		rest           [7]uintptr
	}
	mem.size = uint32(unsafe.Sizeof(mem))
	ok, _, _ = meminfo.Call(uintptr(h), uintptr(unsafe.Pointer(&mem)), uintptr(mem.size))
	s.memOK = ok != 0
	s.mem = uint64(mem.working)
	var fore uint32
	w, _, _ := foreground.Call()
	windowID.Call(w, uintptr(unsafe.Pointer(&fore)))
	s.focus = fore == pid
	return s
}
func record(b *bytes.Buffer, prev, s sample, c clock) {
	var cpu, read, write, mem string
	dt := c.ms(s.at) - c.ms(prev.at)
	if prev.cpuOK && s.cpuOK && dt > 0 && s.cpu >= prev.cpu {
		cpu = fmt.Sprintf("%.2f", float64(s.cpu-prev.cpu)/100/dt/float64(runtime.NumCPU()))
	}
	if prev.ioOK && s.ioOK && s.read >= prev.read && s.write >= prev.write {
		read = fmt.Sprint(s.read - prev.read)
		write = fmt.Sprint(s.write - prev.write)
	}
	if s.memOK {
		mem = fmt.Sprintf("%.2f", float64(s.mem)/1048576)
	}
	fmt.Fprintf(b, "%.3f,%.3f,%s,%s,%s,%s,%t\n", c.ms(s.at), dt, cpu, mem, read, write, s.focus)
}

type key struct {
	id   int
	when int64
}

func hotkeys(ch chan<- key) {
	runtime.LockOSThread()
	defer runtime.UnlockOSThread()
	for _, i := range []uintptr{1, 2} {
		ok, _, _ := register.Call(0, i, 0x4003, 0x76+i)
		if ok == 0 {
			fmt.Printf("Atajo Ctrl+Alt+F%d ocupado. Podes terminar cerrando el emulador.\n", 7+i)
		}
	}
	var m struct {
		hwnd    uintptr
		msg     uint32
		wp, lp  uintptr
		stamp   uint32
		x, y    int32
		private uint32
	}
	for {
		r, _, _ := messages.Call(uintptr(unsafe.Pointer(&m)), 0, 0, 0)
		if int32(r) <= 0 {
			return
		}
		if m.msg == 0x312 {
			ch <- key{int(m.wp), count(qpc)}
		}
	}
}

const pmhash = "809c339627136cb618b1c702a330045614d90bed42a9a4c74f0d817d8142845a"

type capture struct {
	frames
	helper, session, status string
	done                    chan error
	cmd                     *exec.Cmd
}

func (p *capture) start(dir string, t target, c clock, simple bool) {
	p.helper = filepath.Join(dir, "bin", "PresentMon-2.6.1-x64.exe")
	b, err := os.ReadFile(p.helper)
	if err != nil || fmt.Sprintf("%x", sha256.Sum256(b)) != pmhash {
		p.status = "PresentMon ausente o hash distinto"
		return
	}
	pid := fmt.Sprint(t.pid)
	p.session = fmt.Sprintf("RED_%d_%d", os.Getpid(), c.base)
	args := []string{"--process_id", pid, "--session_name", p.session, "--output_stdout", "--no_console_stats", "--v1_metrics", "--qpc_time", "--no_track_input", "--terminate_on_proc_exit", "--timed", "920", "--terminate_after_timed"}
	if simple {
		args = append(args, "--no_track_display", "--no_track_gpu")
	}
	p.cmd = exec.Command(p.helper, args...)
	p.cmd.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	stdout, err := p.cmd.StdoutPipe()
	if err != nil {
		p.status = "Sin canal de PresentMon"
		return
	}
	if err = p.cmd.Start(); err != nil {
		p.status = "No se pudo iniciar PresentMon"
		return
	}
	p.done = make(chan error, 1)
	go func() {
		p.frames.read(stdout, pid, c)
		p.done <- p.cmd.Wait()
	}()
}
func (p *capture) result(err error) {
	p.status = "Finalizado"
	if err != nil {
		p.status = "Captura ETW parcial o no disponible. Codigo " + strconv.Itoa(p.cmd.ProcessState.ExitCode())
	}
	p.done = nil
}
func (p *capture) finish() {
	if p.done == nil {
		return
	}
	select {
	case err := <-p.done:
		p.result(err)
		return
	case <-time.After(1250 * time.Millisecond):
	}
	// Stop only this unique session. Never stop a pre-existing trace.
	ctx, cancel := context.WithTimeout(context.Background(), 4*time.Second)
	defer cancel()
	stop := exec.CommandContext(ctx, p.helper, "--session_name", p.session, "--terminate_existing_session")
	stop.SysProcAttr = &syscall.SysProcAttr{HideWindow: true}
	stop.Run()
	select {
	case err := <-p.done:
		p.result(err)
	case <-time.After(4 * time.Second):
		p.cmd.Process.Kill()
		p.result(<-p.done)
		p.status = "PresentMon interrumpido, captura parcial"
	}
}

func engineFile(dir string, created int64, e *engine) string {
	if dir == "" || created <= 0 {
		return "Sin ruta o fecha verificable"
	}
	f, err := os.Open(filepath.Join(dir, "user", "log", "azahar_log.txt"))
	if err != nil {
		return "Sin registro local"
	}
	defer f.Close()
	info, err := f.Stat()
	if err != nil || !info.Mode().IsRegular() || info.ModTime().UnixNano() < created || info.Size() > 110<<20 {
		return "Registro no verificable"
	}
	if err = e.parse(f); err != nil {
		return "Lectura parcial del registro"
	}
	return fmt.Sprintf("%d lineas de rendimiento", e.n)
}

func run() error {
	self, err := os.Executable()
	if err != nil {
		return err
	}
	dir := filepath.Dir(self)
	fmt.Println("Medidor RED 4.2 | Windows x64 | Solo datos locales")
	fmt.Println("Ctrl+Alt+F8 marca una pausa. Ctrl+Alt+F9 guarda y termina.")
	fmt.Println("Tambien guarda al cerrar el emulador. Limite de 15 minutos.")
	interrupts := make(chan os.Signal, 1)
	signal.Notify(interrupts, os.Interrupt)
	defer signal.Stop(interrupts)
	keys := make(chan key, 32)
	go hotkeys(keys)
	t, err := emulator()
	if err != nil {
		return err
	}
	mode := "manual"
	args := os.Args[1:]
	simple := len(args) > 0 && args[0] == "--simple"
	if simple {
		args = args[1:]
		fmt.Println("Captura simple de Present. Algunos controladores OpenGL requieren el modo normal.")
	}
	if len(args) > 0 {
		if t.pid != 0 {
			return fmt.Errorf("Cerra el emulador antes de iniciar una nueva prueba.")
		}
		mode = args[0]
		switch mode {
		case "all2", "16", "32", "64", "ring32", "ring64":
		default:
			return fmt.Errorf("Perfil no valido")
		}
		user, err := os.Stat(filepath.Join(dir, "user"))
		if err != nil || !user.IsDir() {
			return fmt.Errorf("Falta la carpeta user de la copia portable. No se inicio el motor.")
		}
		cmd := exec.Command(filepath.Join(dir, "PokeLink-R42.exe"))
		cmd.Dir = dir
		cmd.Env = append(os.Environ(), "RED_GL_BUFFERS="+mode)
		if err := cmd.Start(); err != nil {
			return fmt.Errorf("No se pudo iniciar PokeLink-R42.exe. Extrae la actualizacion al lado de la copia de PokeLink-R41.exe.")
		}
		t = target{uint32(cmd.Process.Pid), "pokelink-r42.exe"}
		go cmd.Wait()
	}
	if t.pid == 0 {
		fmt.Println("Esperando a PokeLink.exe, PokeLink-R42.exe o azahar.exe...")
	}
	for t.pid == 0 {
		select {
		case <-interrupts:
			return nil
		case k := <-keys:
			if k.id == 2 {
				return nil
			}
		case <-time.After(300 * time.Millisecond):
			t, err = emulator()
			if err != nil {
				return err
			}
		}
	}
	h, err := syscall.OpenProcess(0x1000|0x100000, false, t.pid)
	if err != nil {
		return fmt.Errorf("Windows no permitio consultar los contadores del emulador.")
	}
	defer syscall.CloseHandle(h)
	gameDir := processDir(h)
	start := time.Now()
	c := clock{count(qpc), count(frequency)}
	if c.freq <= 0 {
		return fmt.Errorf("Reloj de Windows no disponible")
	}
	prev := snap(h, t.pid)
	created := prev.created
	var age string
	if prev.cpuOK {
		age = fmt.Sprintf("%.1f", float64(start.UnixNano()-created)/1e6)
	}
	var pm capture
	pm.start(dir, t, c, simple)
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	gpuDone := make(chan []byte, 1)
	go func() { gpuDone <- sampleGPU(ctx, t.pid, c) }()
	before := cacheBytes(gameDir)
	fmt.Printf("Midiendo %s, perfil %s. Podes minimizar esta ventana.\n", t.name, mode)
	if pm.status != "" {
		fmt.Println(pm.status + ". Siguen activos los demas contadores.")
	}
	var res, marks bytes.Buffer
	res.WriteString("ms,intervalo_ms,cpu_pct_total,ram_MiB,lectura_bytes,escritura_bytes,primer_plano\n")
	marks.WriteString("ms,marca\n")
	ticker := time.NewTicker(250 * time.Millisecond)
	defer ticker.Stop()
	end := time.NewTimer(15 * time.Minute)
	defer end.Stop()
	n := 0
	rows := 0
	reason := "manual"
loop:
	for {
		select {
		case k := <-keys:
			if k.id == 2 {
				break loop
			}
			if k.when < c.base {
				continue
			}
			n++
			fmt.Fprintf(&marks, "%.3f,%d\n", c.ms(k.when), n)
			fmt.Printf("Marca %d a los %.1f s\n", n, c.ms(k.when)/1000)
		case <-interrupts:
			break loop
		case <-end.C:
			reason = "limite de tiempo"
			break loop
		case err := <-pm.done:
			pm.result(err)
			if pm.n.Load() == 0 {
				fmt.Println("Windows no entrego presentaciones. Se mantienen recursos y registro del motor.")
			}
		case <-ticker.C:
			state, e := syscall.WaitForSingleObject(h, 0)
			if e != nil || state != syscall.WAIT_TIMEOUT {
				reason = "cierre del proceso"
				break loop
			}
			s := snap(h, t.pid)
			record(&res, prev, s, c)
			prev = s
			rows++
			if rows%120 == 0 {
				fmt.Printf("%.0f s | %d presentaciones | %d marcas\n", c.ms(s.at)/1000, pm.n.Load(), n)
			}
		}
	}
	elapsed := c.ms(count(qpc))
	fmt.Println("Preparando el informe local...")
	cancel()
	pm.finish()
	var gpu []byte
	select {
	case gpu = <-gpuDone:
	case <-time.After(time.Second):
	}
	var engineData engine
	logState := "No se consultan registros de esta version"
	if t.name == "pokelink-r42.exe" || t.name == "pokelink-r3.exe" || t.name == "pokelink.exe" {
		logState = engineFile(gameDir, created, &engineData)
	}
	summary := fmt.Sprintf("Medidor RED 4.2 | %s | perfil solicitado %s | %d CPU logicas\nFin por %s. Duración %.2f s. Muestras de recursos %d. Marcas %d.\nETW = %s. Registro del motor = %s.\n", t.name, mode, runtime.NumCPU(), reason, elapsed/1000, rows, n, pm.status, logState)
	summary += fmt.Sprintf("Captura simple = %t. Caché .bin de OpenGL en el perfil portable, bytes al inicio y al final = %s y %s. VRAM del proceso disponible = %t.\n", simple, before, cacheBytes(gameDir), len(gpu) > 0)
	summary += engineData.summary() + pm.summary()
	summary += "\nReloj de CSV en ms desde el medidor. Motor.txt usa segundos desde el inicio del log. Edad aproximada del proceso al comenzar la captura en ms = " + age + ". Las ventanas de motor pueden incluir el inicio previo del proceso o faltar al final si se detuvo manualmente.\nLos tiempos internos y los intervalos entre presentaciones miden cosas distintas. No sumar los tiempos de GPU y shaders. Cada serie corresponde a una cadena de presentación. Menús, cambio de ventana y pausas voluntarias también generan huecos. E/S incluye otras operaciones además de disco. Campos vacíos indican datos ausentes.\n"
	files := map[string][]byte{"GPU.csv": gpu, "Resumen.txt": []byte(summary), "Recursos.csv": res.Bytes(), "Marcas.csv": marks.Bytes(), "Presentaciones.csv": pm.data.Bytes(), "Motor.txt": engineData.text.Bytes(), "Intervalos-motor.csv": engineData.intervals.Bytes()}
	name := fmt.Sprintf("Medicion-RED-%s-%s-%d.zip", mode, start.Format("20060102-150405"), os.Getpid())
	path := filepath.Join(dir, name)
	if err := writeReport(path, files); err != nil {
		home, e := os.UserHomeDir()
		if e != nil {
			return err
		}
		path = filepath.Join(home, name)
		if err := writeReport(path, files); err != nil {
			return err
		}
	}
	fmt.Println(engineData.summary())
	fmt.Printf("Presentaciones registradas = %d\nInforme listo en %s\n", pm.n.Load(), path)
	return nil
}
func main() {
	if err := run(); err != nil {
		fmt.Println("Aviso:", err)
	}
	fmt.Println("Pulsa Entrar para cerrar.")
	fmt.Scanln()
}
