package main

import (
	"fmt"
	"strings"
)

func (c *converter) byteStringLiteral(value string) string {
	data := c.fresh("go_string_bytes_")
	helper := c.fresh("GoByteString_")
	var bytes []string
	for _, b := range []byte(value) {
		bytes = append(bytes, fmt.Sprint(b))
	}
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s: [%d]u8 = .[%s];\n%s :: () -> string { return TextView(%s[:]) }", data, len(value), strings.Join(bytes, ", "), helper, data))
	return helper + "()"
}
