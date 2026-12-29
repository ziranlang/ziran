package main

import (
	"fmt"
	"strconv"
)

func main() {
	s := "A\t\n\"é 世"
	fmt.Println(strconv.Quote(s), strconv.QuoteToASCII(s), strconv.QuoteToGraphic(s))
	fmt.Println(strconv.QuoteRune('\''), strconv.QuoteRuneToASCII('世'), strconv.QuoteRuneToGraphic(' '))
	fmt.Println(strconv.CanBackquote(s), strconv.CanBackquote("x\ty"), strconv.IsPrint(' '), strconv.IsGraphic(' '), strconv.IsPrint('世'))
	p := strconv.AppendQuote([]byte("="), s)
	p = strconv.AppendQuoteToASCII(p, s)
	p = strconv.AppendQuoteToGraphic(p, s)
	p = strconv.AppendQuoteRune(p, '\n')
	p = strconv.AppendQuoteRuneToASCII(p, 'é')
	p = strconv.AppendQuoteRuneToGraphic(p, ' ')
	fmt.Println(string(p))
}
