package main

import (
	"fmt"
	"os"
)

func main() { defer fmt.Println("unreachable"); fmt.Println("leaving"); os.Exit(7) }
