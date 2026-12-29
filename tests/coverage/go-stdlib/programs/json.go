package main

import (
	"bytes"
	"encoding/json"
	"fmt"
)

func main() {
	m := map[string]int{"z": 3, "a": -7}
	b, e := json.Marshal(m)
	fmt.Println(string(b), e == nil, json.Valid(b), json.Valid([]byte(`[1,]`)))
	x, err := json.MarshalIndent([]string{"a\nb", "<tag>&", "\"quote\""}, "|", "  ")
	fmt.Println(string(x), err == nil)
	v := map[string]int{"keep": 9}
	er := json.Unmarshal([]byte(`{"a":1,"a":2}`), &v)
	fmt.Println(er == nil, v["a"], v["keep"])
	a := []int{7}
	fmt.Println(json.Unmarshal([]byte(`[1,2,-3]`), &a) == nil, len(a), a[2])
	fmt.Println(json.Unmarshal([]byte(`[1,`), &a) != nil, len(a))
	buf := bytes.NewBufferString("prefix:")
	src := []byte(`  { "foo" : [ 1.00, "a b",{},[] ] }  `)
	fmt.Println(json.Compact(buf, src) == nil, buf.String())
	buf.Reset()
	fmt.Println(json.Indent(buf, src, ">", "  ") == nil, buf.String())
	buf.Reset()
	json.HTMLEscape(buf, []byte(`"<&>"`))
	fmt.Println(buf.String(), json.Compact(buf, []byte(`{`)) != nil)
	buf.Reset()
	enc := json.NewEncoder(buf)
	enc.SetEscapeHTML(false)
	fmt.Println(enc.Encode("<x>") == nil, enc.Encode(123) == nil, buf.String())
	dec := json.NewDecoder(buf)
	word := ""
	n := 0
	fmt.Println(dec.Decode(&word) == nil, word, dec.Decode(&n) == nil, n, dec.Decode(&n) != nil)
}
