package main

import (
	"bytes"
	"context"
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"strings"
	"time"
)

func (c *converter) nativePanicContext() string {
	if c.managed != nil {
		c.active.stdlib["go_runtime_values"] = true
		c.active.stdlib["go_runtime_gc"] = true
		return "*__go_execution.gc"
	}
	c.active.stdlib["go_runtime_native_panic"] = true
	return ""
}

func (c *converter) nativePanicParameters() string {
	if c.managed != nil {
		return "gc: *GoContext,"
	}
	return ""
}

func (c *converter) nativePanicArguments() string {
	context := c.nativePanicContext()
	if context != "" {
		return context + ","
	}
	return ""
}

func (c *converter) nativeRuntimePanic(text, typ, gc string) string {
	if c.managed != nil {
		return "GoPanicRuntime(" + gc + "," + quote(text) + "," + quote(typ) + ")"
	}
	c.active.stdlib["go_runtime_native_panic"] = true
	return "GoPanicExit(" + quote("panic: "+text) + ")"
}

func (c *converter) nativeNilPanic() string {
	if c.managed != nil {
		return "GoPanicNil(gc)"
	}
	return c.nativeRuntimePanic("runtime error: invalid memory address or nil pointer dereference", "runtime.errorString", "gc")
}

func (c *converter) nativeCheckedPointer(value string, typ types.Type, node ast.Node) string {
	if c.active.generated {
		return value
	}
	name := c.fresh("GoNativePointer_")
	t := c.typename(typ, node)
	c.active.externs = append(c.active.externs, name+" :: ("+c.nativePanicParameters()+"value: "+t+") -> "+t+" {if value == null {"+c.nativeNilPanic()+"};return value}\n")
	return name + "(" + c.nativePanicArguments() + value + ")"
}

func (c *converter) nativeArrayIndex(value, index string, typ, indexType types.Type, node ast.Node) string {
	pointer, ok := typ.Underlying().(*types.Pointer)
	if !ok {
		return c.fail(node, "native array index needs checked storage")
	}
	array, ok := pointer.Elem().Underlying().(*types.Array)
	if !ok {
		return c.fail(node, "native array index needs a checked array")
	}
	if access, ok := node.(*ast.IndexExpr); ok {
		if constant, ok := intValue(c, access.Index); ok && constant >= 0 && constant < array.Len() {
			_, pointerAccess := c.info.TypeOf(access.X).Underlying().(*types.Pointer)
			_, dereference := ast.Unparen(access.X).(*ast.StarExpr)
			if pointerAccess || dereference {
				value = c.nativeCheckedPointer(value, typ, node)
			}
			return "(" + value + ").*[" + index + "]"
		}
	}
	signed := types.Default(indexType).Underlying().(*types.Basic).Info()&types.IsUnsigned == 0
	name := c.fresh("GoNativeArrayIndex_")
	element := c.typename(array.Elem(), node)
	result := "return *value.*[cast(isize)index]"
	if array.Len() == 0 {
		result = "return null"
	}
	bounds := fmt.Sprintf("GoPanicBounds(gc,0,cast(u64)index,%t,%d)", signed, array.Len())
	if c.managed == nil {
		c.active.stdlib["go_runtime_bounds"] = true
		bounds = fmt.Sprintf("GoBoundsExit(0,cast(u64)index,%t,%d)", signed, array.Len())
	}
	c.active.externs = append(c.active.externs, fmt.Sprintf("%s :: (%svalue: %s,index: %s) -> *%s {\n if value == null {%s}\n if index < 0 || cast(u64)index >= %d {%s;return null}\n %s\n}\n", name, c.nativePanicParameters(), c.typename(typ, node), c.typename(types.Default(indexType), node), element, c.nativeNilPanic(), array.Len(), bounds, result))
	return "(" + name + "(" + c.nativePanicArguments() + value + "," + index + ")).*"
}

func (c *converter) nativeAssignmentAddress(target string, typ types.Type, node ast.Node, out io.Writer, depth int) string {
	value := "*(" + target + ")"
	if strings.HasSuffix(target, ").*") {
		value = strings.TrimSuffix(target, ".*")
	}
	name := c.fresh("go_assignment_address_")
	pointer := types.NewPointer(typ)
	writeLine(out, depth, name+": "+c.typename(pointer, node)+" = "+c.managedRoot(value, pointer))
	return "(" + name + ").*"
}

func (c *converter) nativeScalarAssignment(s *ast.AssignStmt, out io.Writer, depth int) bool {
	if c.active.generated || len(s.Lhs) != 1 || len(s.Rhs) != 1 || s.Tok == token.DEFINE {
		return false
	}
	if id := ident(s.Lhs[0]); id != nil {
		return false
	}
	target := c.nativeAssignmentTarget(s.Lhs[0], out, depth, true)
	rhs := s.Rhs[0]
	value := c.fresh("go_assignment_value_")
	typ := c.info.TypeOf(s.Lhs[0])
	if s.Tok == token.SHL_ASSIGN || s.Tok == token.SHR_ASSIGN {
		countType := types.Default(c.info.TypeOf(rhs))
		writeLine(out, depth, value+": "+c.typename(countType, rhs)+" = "+c.exprAs(rhs, countType))
		target = c.nativeAssignmentAddress(target, typ, s, out, depth)
		writeLine(out, depth, target+" = "+c.managedMapShift(typ, countType, target, value, s))
		return true
	}
	writeLine(out, depth, value+": "+c.typename(typ, rhs)+" = "+c.exprAs(rhs, typ))
	target = c.nativeAssignmentAddress(target, typ, s, out, depth)
	if s.Tok == token.AND_NOT_ASSIGN {
		writeLine(out, depth, target+" = "+target+" & ~"+value)
	} else {
		writeLine(out, depth, target+" "+s.Tok.String()+" "+value)
	}
	return true
}

func (c *converter) nativeValueMethodPanic(selection *types.Selection, node ast.Node, gc string) string {
	fn := selection.Obj().(*types.Func)
	named, ok := types.Unalias(fn.Type().(*types.Signature).Recv().Type()).(*types.Named)
	if !ok {
		return c.fail(node, "value method panic needs a checked named receiver")
	}
	pkg := fn.Pkg().Path()
	if fn.Pkg().Name() == "main" {
		pkg = "main"
	} else if fn.Pkg() == c.pkg {
		if c.nativeRuntimePackage == "" {
			directory := filepath.Dir(c.fset.Position(fn.Pos()).Filename)
			mode := "off"
			for current := directory; ; current = filepath.Dir(current) {
				if _, err := os.Stat(filepath.Join(current, "go.mod")); err == nil {
					mode = "on"
					break
				}
				if filepath.Dir(current) == current {
					break
				}
			}
			ctx, cancel := context.WithTimeout(context.Background(), 2*time.Minute)
			defer cancel()
			args := []string{"list", "-find", "-f", "{{.ImportPath}}"}
			if len(c.nativeProfile.BuildTags) > 0 {
				args = append(args, "-tags="+strings.Join(c.nativeProfile.BuildTags, ","))
			}
			args = append(args, ".")
			command := exec.CommandContext(ctx, "go", args...)
			command.Dir = directory
			command.Env = append(os.Environ(), "GOOS="+c.nativeProfile.GOOS, "GOARCH="+c.nativeProfile.GOARCH, "GO111MODULE="+mode, "GOTOOLCHAIN=local", "GOWORK=off", "GOPROXY=off", "GOSUMDB=off", "GOFLAGS=", "CGO_ENABLED=0")
			var stderr bytes.Buffer
			command.Stderr = &stderr
			output, err := command.Output()
			if err != nil {
				return c.fail(node, "value method runtime package metadata failed: %v: %s", err, strings.TrimSpace(stderr.String()))
			}
			c.nativeRuntimePackage = strings.TrimSpace(string(output))
			if c.nativeRuntimePackage == "" {
				return c.fail(node, "value method runtime package metadata is empty")
			}
		}
		pkg = c.nativeRuntimePackage
	}
	typ := named.Obj().Name()
	return c.nativeRuntimePanic("value method "+pkg+"."+typ+"."+fn.Name()+" called using nil *"+typ+" pointer", "runtime.plainError", gc)
}

func (c *converter) nativeMethodPointer(value string, typ types.Type, selection *types.Selection, node ast.Node) string {
	if c.active.generated || selection.Kind() != types.MethodExpr || len(selection.Index()) != 1 {
		return c.nativeCheckedPointer(value, typ, node)
	}
	name := c.fresh("GoNativeValueMethod_")
	t := c.typename(typ, node)
	c.active.externs = append(c.active.externs, name+" :: ("+c.nativePanicParameters()+"value: "+t+") -> "+t+" {if value == null {"+c.nativeValueMethodPanic(selection, node, "gc")+"};return value}\n")
	return name + "(" + c.nativePanicArguments() + value + ")"
}

func (c *converter) nativeAssignmentOperand(exp ast.Expr, out io.Writer, depth int, deferred bool) string {
	if deferred {
		switch ast.Unparen(exp).(type) {
		case *ast.StarExpr, *ast.SelectorExpr, *ast.IndexExpr:
			if c.info.Types[exp].Addressable() {
				return c.nativeAssignmentTarget(exp, out, depth, true)
			}
		}
	}
	return c.managedSaveOperand(exp, out, depth)
}
