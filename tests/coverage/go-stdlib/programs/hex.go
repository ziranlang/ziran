package main

import (
	"encoding/hex"
	"fmt"
)

func main() {
	input := []byte{7, 0, 15, 16, 171, 255, 9}
	data := input[1:6]
	encoded := make([]byte, hex.EncodedLen(len(data))+2)
	encoded[0], encoded[len(encoded)-1] = '[', ']'
	n := hex.Encode(encoded[1:], data)
	fmt.Println(n, string(encoded), hex.EncodeToString(data))
	fmt.Println(string(hex.AppendEncode([]byte("id="), data)))

	dst := []byte{1, 2, 3, 4, 5, 6}
	count, err := hex.Decode(dst[1:], []byte("AAbb00fg"))
	fmt.Println(count, hex.EncodeToString(dst), err.Error())
	appended, e := hex.AppendDecode(dst[:1], []byte("BEEF1"))
	fmt.Println(hex.EncodeToString(appended), dst[1], e == hex.ErrLength)
	fmt.Println(hex.DecodedLen(7), hex.InvalidByteError(10).Error())
	full, ok := hex.AppendDecode(nil, []byte("c0ffee"))
	fmt.Println(hex.EncodeToString(full), ok == nil, string(hex.AppendEncode(nil, full)))
	fmt.Println(hex.EncodeToString(nil), hex.AppendEncode(nil, nil) == nil)
	partial, invalid := hex.AppendDecode(nil, []byte{48, 49, 255})
	fmt.Println(hex.EncodeToString(partial), invalid.Error())
	for _, text := range []string{"", "cAFe", "F", "aaz", "12g3", "00x0", "7f00Ff", "12é", "ff😀"} {
		decoded, bad := hex.DecodeString(text)
		fmt.Println(hex.EncodeToString(decoded), bad == nil)
		if bad != nil {
			fmt.Println(bad.Error())
		}
	}
}
