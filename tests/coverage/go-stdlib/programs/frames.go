package main

import (
	"fmt"
	"runtime"
	"strings"
)

func inspect() {
	pc, file, line, ok := runtime.Caller(0)
	fn := runtime.FuncForPC(pc)
	src, n := fn.FileLine(pc)
	fmt.Println(ok, pc != 0, strings.HasSuffix(file, "frames.go"), line > 0, fn.Name(), file == src, line == n)
	pcs := make([]uintptr, 2)
	count := runtime.Callers(1, pcs)
	walk := runtime.CallersFrames(pcs[:count])
	first, more := walk.Next()
	second, last := walk.Next()
	fmt.Println(count, first.Function, more, second.Function, last)
	b := make([]byte, 4096)
	size := runtime.Stack(b, false)
	fmt.Println(strings.Contains(string(b[:size]), "main.inspect("))
}
func main() { inspect() }
