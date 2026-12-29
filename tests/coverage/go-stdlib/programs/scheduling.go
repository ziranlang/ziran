package main

import (
	"fmt"
	"runtime"
)

func done(ch chan int) { fmt.Println(recover() == nil); ch <- 7 }
func work(ch chan int) { defer done(ch); runtime.Goexit(); fmt.Println("unreachable") }
func caught()          { fmt.Println(recover().(string)) }
func obsolete()        { defer caught(); runtime.CPUProfile() }
func main() {
	ch := make(chan int, 1)
	go work(ch)
	runtime.Gosched()
	fmt.Println(<-ch, runtime.NumGoroutine() > 0)
	obsolete()
}
