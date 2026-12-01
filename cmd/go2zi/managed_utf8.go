package main

import (
	"fmt"
	"go/ast"
	"go/types"
)

func managedUTF8Symbol(pkg, symbol string) bool {
	return pkg == "unicode/utf8" && symbol == "DecodeRuneInString"
}

// The portable runtime returns (s32,s64); native Go calls use the checked
// multiple-result packet and the target's int width. Decode widths are 0..4,
// so converting the width to isize is exact on every supported target.
func (c *converter) managedUTF8(e *ast.CallExpr, pkg, symbol string) (string, bool) {
	if c.managed == nil || c.active.generated || !managedUTF8Symbol(pkg, symbol) {
		return "", false
	}
	sig, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || sig.Variadic() || sig.TypeParams().Len() != 0 || sig.Params().Len() != 1 || len(e.Args) != 1 || e.Ellipsis.IsValid() ||
		!types.Identical(sig.Params().At(0).Type(), types.Typ[types.String]) {
		return c.fail(e, "Go UTF-8 decoding requires a checked string argument"), true
	}
	tuple, ok := c.info.TypeOf(e).(*types.Tuple)
	if !ok || tuple.Len() != 2 || !types.Identical(tuple.At(0).Type(), types.Typ[types.Int32]) || !types.Identical(tuple.At(1).Type(), types.Typ[types.Int]) {
		return c.fail(e, "Go UTF-8 decoding requires checked (rune,int) results"), true
	}
	resultType := c.typename(tuple, e)
	if c.err != nil {
		return "", true
	}
	c.active.stdlib["go_utf8"] = true
	helper := c.fresh("GoManagedDecodeRuneInString_")
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (text: string) -> %s {\n rune,width:=GoUtf8DecodeRuneInString(text)\n result: %s\n result.value_0=rune\n result.value_1=cast(isize)width\n return result\n}\n", helper, resultType, resultType))
	// A single string argument is evaluated once and rooted by the caller.
	// Decoding itself neither allocates nor calls back into authored code.
	return helper + "(" + c.exprAs(e.Args[0], sig.Params().At(0).Type()) + ")", true
}
