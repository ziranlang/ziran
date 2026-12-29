package main

import (
	"fmt"
	"runtime"
)

func main() {
	runtime.SetBlockProfileRate(1)
	n, ok := runtime.BlockProfile(nil)
	fmt.Println(ok == (n == 0))
	runtime.SetBlockProfileRate(0)
	old := runtime.SetMutexProfileFraction(7)
	fmt.Println(runtime.SetMutexProfileFraction(-1), runtime.SetMutexProfileFraction(old))
	n, ok = runtime.MutexProfile(nil)
	fmt.Println(ok == (n == 0))
	runtime.SetCPUProfileRate(100)
	runtime.SetCPUProfileRate(0)
	n, ok = runtime.GoroutineProfile(nil)
	fmt.Println(n > 0, ok)
	stacks := make([]runtime.StackRecord, 128)
	n, ok = runtime.GoroutineProfile(stacks)
	fmt.Println(n > 0, ok, len(stacks[0].Stack()) > 0)
	n, ok = runtime.ThreadCreateProfile(stacks)
	fmt.Println(n > 0, ok)
	b := make([]byte, 256)
	b[0] = 3
	n, ok = runtime.MemProfile(nil, true)
	fmt.Println(ok == (n == 0))
	runtime.KeepAlive(b)
}
