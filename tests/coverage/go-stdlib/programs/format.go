package main

import "fmt"

func main() {
	fmt.Println(fmt.Sprint("n=", 3, 4), fmt.Sprintf("%s %d %t %v %% %x", "Go", -42, true, 3, 255), fmt.Sprintln("line", 7))
}
