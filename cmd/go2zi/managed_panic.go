package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

// Go's panic printer differs from fmt: named scalars retain their type,
// strings indent newlines, and aggregate values print their interface address.
// Use the same portable process-exit contract as the runtime's checked panics.
func (c *converter) nativePanic(call *ast.CallExpr) string {
	if c.managed == nil || c.managed.frame == nil || len(call.Args) != 1 {
		return c.fail(call, "Go panic requires a checked argument and owned execution context")
	}
	any := types.NewInterfaceType(nil, nil).Complete()
	argument := c.exprAs(call.Args[0], any)
	if c.err != nil {
		return ""
	}
	if helper := c.managed.panics[c.active]; helper != "" {
		return helper + "(__go_execution," + argument + ")"
	}
	c.active.stdlib["go_strconv"] = true
	c.active.stdlib["go_runtime_platform"] = true
	helper := c.fresh("GoManagedPanic_")
	indent := c.fresh("GoManagedPanicText_")
	thunk := c.fresh("GoManagedPanicMethod_")
	var b strings.Builder
	fmt.Fprintf(&b, `%s :: #type (gc: *GoContext, receiver: *void) -> string;
`, thunk)
	fmt.Fprintf(&b, `%s :: (out: *Vec(u8), value: string) {
 for index: cast(s64)0..value.count-1 {
 unused VecPush(<<out,value[index])
 if value[index] == 10 {unused VecPush(<<out,9)}
 }
}
`, indent)
	fmt.Fprintf(&b, `%s :: (execution: *GoManagedExecution,value: GoAny) {
 gc:=*execution.gc
 out: Vec(u8)
 if execution.native_panic_printing {
 BuilderAppend(out,"fatal error: panic while printing panic value: ")
 if value.type == null {BuilderAppend(out,"type *runtime.PanicNilError")} else if value.type.key == "string" {%s(*out,(cast(*string)value.data).*)} else {BuilderAppend(out,"type ");BuilderAppend(out,value.type.name)}
 GoPanicExit(BuilderFinish(out))
 return
 }
 BuilderAppend(out,"panic: ")
 if value.type == null {
 BuilderAppend(out,"runtime error: panic called with nil argument")
 GoPanicContextExit(gc,BuilderFinish(out))
 return
 }
`, helper, indent)
	// The caller's interface root keeps both direct receiver pointers and boxed
	// aggregates alive through descriptor lookup and allocating text methods.
	fmt.Fprintf(&b, ` tab:=GoItabOf(gc,GoErrorType(gc),value.type)
 if tab == null {tab=GoItabOf(gc,GoStringerType(gc),value.type)}
 if tab != null {
 code:=(cast(*%s)(cast(usize)tab+cast(usize)size_of(GoItab))).*
 execution.native_panic_printing=true
 message:=code(gc,value.data)
 execution.native_panic_printing=false
 %s(*out,message)
 GoPanicContextExit(gc,BuilderFinish(out))
 return
 }
`, thunk, indent)
	b.WriteString(` named:=value.type.key != value.type.name || value.type.name == ""
`)
	// Named scalar keys contain their package qualification. Builtin aliases
	// keep the builtin descriptor, so byte/rune use uint8/int32 formatting.
	b.WriteString(` for index: cast(s64)0..value.type.name.count-1 {if value.type.name[index] == 46 {named=true}}
 scalar:=true
 if value.type.kind == .Array || value.type.kind == .Struct || value.type.kind == .Pointer || value.type.kind == .Slice {scalar=false}
 if scalar && named {BuilderAppend(out,value.type.name);BuilderAppend(out,"(")}
`)
	b.WriteString(` if value.type.kind == .String {
 if named {BuilderAppend(out,"\"")}
`)
	fmt.Fprintf(&b, ` %s(*out,(cast(*string)value.data).*)
`, indent)
	b.WriteString(` if named {BuilderAppend(out,"\"")}
 } else if value.type.kind == .Bool {
 if (cast(*bool)value.data).* {BuilderAppend(out,"true")} else {BuilderAppend(out,"false")}
`)
	for _, x := range []struct{ kind, zi string }{{"Int", "isize"}, {"Int8", "s8"}, {"Int16", "s16"}, {"Int32", "s32"}, {"Int64", "s64"}} {
		fmt.Fprintf(&b, ` } else if value.type.kind == .%s {
 BuilderAppend(out,GoStrconvFormatInt(gc,cast(s64)(cast(*%s)value.data).*,10))
`, x.kind, x.zi)
	}
	for _, x := range []struct{ kind, zi string }{{"Uint", "usize"}, {"Uint8", "u8"}, {"Uint16", "u16"}, {"Uint32", "u32"}, {"Uint64", "u64"}} {
		fmt.Fprintf(&b, ` } else if value.type.kind == .%s {
 BuilderAppend(out,GoStrconvFormatUint(gc,cast(u64)(cast(*%s)value.data).*,10))
`, x.kind, x.zi)
	}
	b.WriteString(` } else if value.type.kind == .Float32 {
 GoStrconvAppendFloat(*out,cast(float64)(cast(*float32)value.data).*,103,-1,32)
 } else if value.type.kind == .Float64 {
 GoStrconvAppendFloat(*out,(cast(*float64)value.data).*,103,-1,64)
 } else {
 BuilderAppend(out,"(")
 BuilderAppend(out,value.type.name)
 BuilderAppend(out,") 0x")
 BuilderAppend(out,GoStrconvFormatUint(gc,cast(u64)value.data,16))
 }
 if scalar && named {BuilderAppend(out,")")}
 GoPanicContextExit(gc,BuilderFinish(out))
}
`)
	c.active.externs = append(c.active.externs, b.String())
	if c.managed.panics == nil {
		c.managed.panics = make(map[*module]string)
	}
	c.managed.panics[c.active] = helper
	return helper + "(__go_execution," + argument + ")"
}
