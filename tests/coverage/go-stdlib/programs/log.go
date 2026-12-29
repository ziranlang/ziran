package main

import (
	"bytes"
	"fmt"
	"log"
)

func caught() { fmt.Println(recover().(string)) }
func first()  { defer caught(); log.Panic("one", 1) }
func second() { defer caught(); log.Panicf("two %d", 2) }
func third()  { defer caught(); log.Panicln("three", 3) }
func main() {
	w := bytes.NewBufferString("")
	log.SetOutput(w)
	log.SetPrefix("app ")
	log.SetFlags(log.Lmsgprefix)
	fmt.Println(log.Flags(), log.Prefix(), log.Writer() == w, log.Default().Writer() == w)
	log.Print("hello", 2)
	log.Println("hi", 3)
	log.Printf("id=%d", 42)
	e := log.Output(1, "next\n")
	fmt.Println(e == nil)
	local := log.New(w, "own ", 0)
	local.Println("local", 5)
	first()
	second()
	third()
	fmt.Println(w.String())
}
