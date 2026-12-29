package main

import (
	"fmt"
	"time"
)

func main() {
	a := time.Unix(-1, 750000000)
	fmt.Println(a.UnixMilli(), a.Nanosecond(), time.UnixMilli(-250).Equal(a), time.UnixMicro(-250000).Equal(a))
	z := time.FixedZone("east", 7200)
	b := time.Date(2024, time.February, 29, 2, 3, 4, 5, z)
	fmt.Println(b.UTC().Hour(), b.Day(), b.Unix())
	c, e := time.Parse(time.RFC3339, "2024-02-29T02:03:04.125+02:00")
	fmt.Println(e == nil, c.Unix(), c.Nanosecond())
	ny, err := time.LoadLocation("America/New_York")
	d, f := time.ParseInLocation(time.DateTime, "2024-07-01 12:00:00", ny)
	name, offset := d.Zone()
	fmt.Println(err == nil, f == nil, d.UTC().Hour(), name, offset)
	// TZif v1 with one +01:00 type and no transitions.
	data := make([]byte, 54)
	copy(data, []byte("TZif"))
	data[39] = 1
	data[43] = 4
	data[46] = 14
	data[47] = 16
	copy(data[50:], []byte("ONE"))
	loc, loadErr := time.LoadLocationFromTZData("one", data)
	label, seconds := a.In(loc).Zone()
	fmt.Println(loadErr == nil, label, seconds)
	_, bad := time.LoadLocationFromTZData("broken", []byte("bad"))
	fmt.Println(bad != nil)
	v, g := time.ParseDuration("1h2m3.5s")
	fmt.Println(int64(v), g == nil)
}
