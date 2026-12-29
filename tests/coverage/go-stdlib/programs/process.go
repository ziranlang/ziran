package main

import (
	"fmt"
	"os"
)

func main() {
	r, w, e := os.Pipe()
	n, ew := w.Write([]byte("pipe"))
	fmt.Println(e == nil, n, ew == nil, w.Close() == nil)
	b := make([]byte, 8)
	n, er := r.Read(b)
	fmt.Println(n, string(b[:n]), er == nil, r.Close() == nil)
	p, pe := os.FindProcess(os.Getpid())
	fmt.Println(pe == nil, p.Pid == os.Getpid(), p.Release() == nil)
	var attr os.ProcAttr
	attr.Dir = "/"
	child, ce := os.StartProcess("/bin/false", []string{"false"}, &attr)
	fmt.Println(ce == nil, child.Pid > 0)
	state, se := child.Wait()
	fmt.Println(se == nil, state.Pid() == child.Pid, state.Success(), state.ExitCode(), state.Exited())
	missing, me := os.StartProcess("/no/such/zx-program", []string{"missing"}, &attr)
	fmt.Println(missing == nil, me != nil)
}
