package main

import (
	"fmt"
	"runtime"
)

func final(p *int)   { fmt.Println("finalized", *p) }
func clean(n int)    { fmt.Println("cleaned", n) }
func same(p *int)    {}
func caught()        { fmt.Println(recover().(string)) }
func invalid(p *int) { defer caught(); runtime.AddCleanup(p, same, p) }
func main() {
	p := new(int)
	*p = 17
	runtime.SetFinalizer(p, final)
	c := runtime.AddCleanup(p, clean, 19)
	invalid(p)
	runtime.GC()
	c.Stop()
	c.Stop()
	runtime.SetFinalizer(p, nil)
	fmt.Println(*p)
	runtime.KeepAlive(p)
}
