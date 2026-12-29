package main

import (
	"fmt"
	"runtime"
)

func drain(ch chan int) {
	total := 0
	for {
		b := runtime.ReadTrace()
		if b == nil {
			break
		}
		total += len(b)
	}
	ch <- total
}
func main() {
	fmt.Println(runtime.StartTrace() == nil, runtime.StartTrace() != nil)
	header := runtime.ReadTrace()
	fmt.Println(string(header[:13]), len(header))
	done := make(chan int, 1)
	go drain(done)
	runtime.StopTrace()
	fmt.Println(<-done > 0, runtime.ReadTrace() == nil)
}
