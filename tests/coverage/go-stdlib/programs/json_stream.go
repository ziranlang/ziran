package main

import (
	"bytes"
	"encoding/json"
	"fmt"
	"io"
	"strings"
)

func main() {
	checkErrors()
	var number json.Number
	fmt.Println(json.Unmarshal([]byte(`-0.02100`), &number) == nil, number.String())
	encoded, encodeErr := json.Marshal(number)
	fmt.Println(encodeErr == nil, string(encoded))
	fmt.Println(json.Unmarshal([]byte(`"314.100"`), &number) == nil, number.String())
	fmt.Println(json.Unmarshal([]byte(`"-x"`), &number) != nil, number.String())
	_, bad := json.Marshal(json.Number("01"))
	fmt.Println(bad != nil)
	buf := bytes.NewBufferString("")
	enc := json.NewEncoder(buf)
	enc.SetIndent("|", "  ")
	fmt.Println(enc.Encode([]int{1, 2}) == nil)
	enc.SetIndent("", "")
	fmt.Println(enc.Encode([]int{3}) == nil, buf.String())

	d := json.NewDecoder(strings.NewReader(`  {"é": [1, 2], "n": -12.30e+2, "ok": true} "end"`))
	d.UseNumber()
	start, err := d.Token()
	fmt.Println(start.(json.Delim).String(), start == json.Delim('{'), err == nil, d.InputOffset())
	for d.More() {
		key, e := d.Token()
		fmt.Println(key.(string), e == nil, d.InputOffset())
		switch key.(string) {
		case "é":
			var a []int
			fmt.Println(d.Decode(&a) == nil, a[0], a[1], d.InputOffset())
		case "n":
			v, ne := d.Token()
			n := v.(json.Number)
			f, fe := n.Float64()
			_, ie := n.Int64()
			fmt.Println(ne == nil, n.String(), f, fe == nil, ie != nil, d.InputOffset())
		case "ok":
			value, be := d.Token()
			fmt.Println(value.(bool), be == nil)
		}
	}
	end, ee := d.Token()
	fmt.Println(end.(json.Delim).String(), ee == nil, d.InputOffset())
	left, le := io.ReadAll(d.Buffered())
	fmt.Println(le == nil, string(left))
	var tail string
	fmt.Println(d.Decode(&tail) == nil, tail, d.InputOffset(), d.More())

	r := json.NewDecoder(io.MultiReader(strings.NewReader(` [ 90`), strings.NewReader(`07199254740993, null, -42 ]`)))
	r.UseNumber()
	open, oe := r.Token()
	fmt.Println(open.(json.Delim).String(), oe == nil, r.More(), r.InputOffset())
	var exact any
	fmt.Println(r.Decode(&exact) == nil, exact.(json.Number).String())
	nilValue, nullErr := r.Token()
	fmt.Println(nilValue == nil, nullErr == nil, r.More())
	last, lastErr := r.Token()
	integer, intErr := last.(json.Number).Int64()
	fmt.Println(integer, intErr == nil, lastErr == nil, r.More())
	closeToken, ce := r.Token()
	fmt.Println(closeToken.(json.Delim).String(), ce == nil, r.InputOffset())
	_, eof := r.Token()
	fmt.Println(eof != nil, eof.Error())
}

func checkErrors() {
	for _, src := range []string{`[1,]`, `{"a" 3}`, `[1}`, `"unfinished`, `1e+`, `[[false}]`} {
		d := json.NewDecoder(strings.NewReader(src))
		count := 0
		for count < 10 {
			_, err := d.Token()
			if err != nil {
				fmt.Println(count, err.Error() == "EOF")
				break
			}
			count++
		}
	}
	data := strings.Repeat("a", 510) + "é" + `\"[]` + strings.Repeat("z", 700)
	input := `"` + data + `" 17 true {"x": 3}`
	d := json.NewDecoder(strings.NewReader(input))
	var v any
	fmt.Println(d.Decode(&v) == nil, len(v.(string)), d.InputOffset())
	fmt.Println(d.Decode(&v) == nil, v.(float64), d.InputOffset())
	var wrong int
	fmt.Println(d.Decode(&wrong) != nil)
	var obj map[string]int
	fmt.Println(d.Decode(&obj) == nil, obj["x"])
}
