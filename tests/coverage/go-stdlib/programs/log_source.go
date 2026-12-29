package main

import (
	"bytes"
	"fmt"
	"log"
	"strings"
)

func wrapper(l *log.Logger) {
	log.Output(2, "package caller")
	l.Output(2, "logger caller")
}

func main() {
	b := bytes.NewBufferString("")
	log.SetOutput(b)
	log.SetPrefix("default ")
	log.SetFlags(log.Lshortfile)
	log.Println("one")
	l := log.New(b, "local ", log.Llongfile|log.Lshortfile|log.Lmsgprefix)
	l.Printf("value=%d", 7)
	wrapper(l)
	l.Output(99, "missing")
	fmt.Print(b.String())
	full := bytes.NewBufferString("")
	l.SetOutput(full)
	l.SetFlags(log.Llongfile)
	l.Print("full")
	text := full.String()
	fmt.Println(strings.HasPrefix(text, "local /"), strings.Contains(text, "/log_source.go:"), strings.HasSuffix(text, ": full\n"))
}
