package main

import (
	"fmt"
	"os"
	"runtime"
	"strings"
)

func caught()  { fmt.Println(recover().(string)) }
func invalid() { defer caught(); runtime.SetCgoTraceback(1, nil, nil, nil) }
func main() {
	fmt.Println(runtime.NumCPU() > 0, strings.HasPrefix(runtime.Version(), "go1.27"))
	root := os.Getenv("GOROOT")
	location := runtime.GOROOT()
	fmt.Println(location == root)
	old := runtime.GOMAXPROCS(1)
	fmt.Println(old > 0, runtime.GOMAXPROCS(0), runtime.GOMAXPROCS(old))
	runtime.SetDefaultGOMAXPROCS()
	fmt.Println(runtime.GOMAXPROCS(0) > 0)
	runtime.LockOSThread()
	runtime.LockOSThread()
	runtime.UnlockOSThread()
	runtime.UnlockOSThread()
	runtime.SetCgoTraceback(0, nil, nil, nil)
	invalid()
	fmt.Println(runtime.NumCgoCall() >= 0)
	var m runtime.MemStats
	runtime.ReadMemStats(&m)
	before := m.NumForcedGC
	runtime.GC()
	runtime.ReadMemStats(&m)
	fmt.Println(m.Alloc > 0, m.HeapAlloc == m.Alloc, m.NumForcedGC > before)
	runtime.KeepAlive(&m)
}
