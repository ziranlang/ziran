package main

import (
	"fmt"
	"time"
)

func main() {
	var seconds int64
	for {
		if _, err := fmt.Scan(&seconds); err != nil {
			return
		}
		d := time.Unix(seconds, 0).UTC()
		y, w := d.ISOWeek()
		fmt.Printf("%s %d %04d%02d%d\n", d.Format("20060102"), d.YearDay(), y, w, (int(d.Weekday())+6)%7+1)
	}
}
