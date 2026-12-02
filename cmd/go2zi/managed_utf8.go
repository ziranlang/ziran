package main

import (
	"fmt"
	"go/ast"
	"go/types"
)

func managedUTF8Symbol(pkg, symbol string) bool {
	if pkg != "unicode/utf8" {
		return false
	}
	switch symbol {
	case "DecodeRuneInString", "DecodeLastRuneInString", "RuneCountInString", "RuneStart", "Valid", "ValidString":
		return true
	}
	return false
}

// These checked direct calls use the portable runtime without allocating or
// calling authored code. Their single argument is evaluated and rooted once
// by the caller. Runtime counts fit the checked string/slice's target int.
func (c *converter) managedUTF8(e *ast.CallExpr, pkg, symbol string) (string, bool) {
	if c.managed == nil || c.active.generated || !managedUTF8Symbol(pkg, symbol) {
		return "", false
	}
	parameter := types.Type(types.Typ[types.String])
	results := []types.Type{types.Typ[types.Bool]}
	switch symbol {
	case "DecodeRuneInString", "DecodeLastRuneInString":
		results = []types.Type{types.Typ[types.Int32], types.Typ[types.Int]}
	case "RuneCountInString":
		results = []types.Type{types.Typ[types.Int]}
	case "RuneStart":
		parameter = types.Typ[types.Uint8]
	case "Valid":
		parameter = types.NewSlice(types.Typ[types.Uint8])
	}
	sig, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || sig.Variadic() || sig.TypeParams().Len() != 0 || sig.Params().Len() != 1 || len(e.Args) != 1 || e.Ellipsis.IsValid() ||
		!types.Identical(sig.Params().At(0).Type(), parameter) || sig.Results().Len() != len(results) {
		return c.fail(e, "Go UTF-8 %s requires its checked direct-call signature", symbol), true
	}
	for i, result := range results {
		if !types.Identical(sig.Results().At(i).Type(), result) {
			return c.fail(e, "Go UTF-8 %s requires checked result types", symbol), true
		}
	}
	resultType := c.typename(c.info.TypeOf(e), e)
	parameterType := c.typename(parameter, e)
	if c.err != nil {
		return "", true
	}
	c.active.stdlib["go_utf8"] = true
	helper := c.fresh("GoManaged" + symbol + "_")
	body := ""
	switch symbol {
	case "DecodeRuneInString", "DecodeLastRuneInString":
		// Decode widths are 0..4; converting to the target int is exact.
		body = fmt.Sprintf(" rune,width:=GoUtf8%s(value)\n result: %s\n result.value_0=rune\n result.value_1=cast(isize)width\n return result\n", symbol, resultType)
	case "RuneCountInString":
		body = " return cast(isize)GoUtf8RuneCountInString(value)\n"
	case "Valid":
		// Validation consumes the byte view's length, never its capacity.
		body = " bytes: GoSlice = .{data=cast(*void)value.data,count=cast(s64)value.count,capacity=cast(s64)value.capacity}\n return GoUtf8Valid(bytes)\n"
	default:
		body = " return GoUtf8" + symbol + "(value)\n"
	}
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (value: %s) -> %s {\n%s}\n", helper, parameterType, resultType, body))
	return helper + "(" + c.exprAs(e.Args[0], parameter) + ")", true
}
