package main

import (
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"go/types"
	"path/filepath"
	"strings"
)

type cCallback struct {
	name   string
	invoke *ast.FuncDecl
	params []string
	result string
	types  map[string]*cCallback
}
type cCallbackAddress struct {
	name, target, source string
}
type cCallbackRecovery struct {
	files     map[*ast.File]bool
	types     map[string]*cCallback
	addresses map[string]cCallbackAddress
	calls     map[types.Object]*cCallback
	targets   map[types.Object]types.Object
}

func parsedFunction(text string) *ast.FuncDecl {
	f, err := parser.ParseFile(token.NewFileSet(), "callback-template.go", "package p\n"+text, 0)
	if err != nil || len(f.Decls) != 1 {
		return nil
	}
	fn, _ := f.Decls[0].(*ast.FuncDecl)
	return fn
}
func (c *converter) callbackFunctionMatches(fn *ast.FuncDecl, text string) bool {
	expected := parsedFunction(text)
	copy := *fn
	copy.Doc = nil
	return expected != nil && sourceNode(token.NewFileSet(), &copy) == sourceNode(token.NewFileSet(), expected)
}
func callbackScalar(name string, cgo bool) string {
	if name == "*byte" {
		if cgo {
			return "unsafe.Pointer"
		}
		return "void*"
	}
	if strings.HasPrefix(name, "*") {
		base := callbackScalar(strings.TrimPrefix(name, "*"), cgo)
		if base == "" || base == "void" || base == "C.void" {
			return ""
		}
		if cgo {
			return "*" + base
		}
		return base + "*"
	}
	names := map[string]string{"int8": "int8_t", "int16": "int16_t", "int32": "int32_t", "int64": "int64_t", "uint8": "uint8_t", "uint16": "uint16_t", "uint32": "uint32_t", "uint64": "uint64_t", "uintptr": "uintptr_t", "float32": "float", "float64": "double", "bool": "bool", "": "void"}
	result := names[name]
	if result != "" && cgo {
		result = "C." + result
	}
	return result
}
func (cb *cCallback) abiType(name string, cgo bool) string {
	if cb.types[name] != nil {
		prefix := ""
		if cgo {
			prefix = "C."
		}
		return prefix + "zirC_" + name + "_type"
	}
	return callbackScalar(name, cgo)
}
func (cb *cCallback) parameters(cgo bool) string {
	var params []string
	for i, typ := range cb.params {
		if cgo {
			typ = cb.abiType(typ, true)
		}
		params = append(params, fmt.Sprintf("a%d %s", i, typ))
	}
	return strings.Join(params, ", ")
}
func (cb *cCallback) convert(typ, value string, cgo bool) string {
	target := typ
	if cgo {
		target = cb.abiType(typ, true)
	}
	if strings.HasPrefix(typ, "*") || cb.types[typ] != nil {
		value = "unsafe.Pointer(" + value + ")"
	}
	return "(" + target + ")(" + value + ")"
}
func (cb *cCallback) arguments(convert bool) string {
	var args []string
	for i, typ := range cb.params {
		arg := fmt.Sprintf("a%d", i)
		if convert {
			arg = cb.convert(typ, arg, true)
		}
		args = append(args, arg)
	}
	return strings.Join(args, ", ")
}
func (cb *cCallback) invokeText() string {
	params := "callback " + cb.name
	if len(cb.params) != 0 {
		params += ", " + cb.parameters(false)
	}
	ret := ""
	if cb.result != "" {
		ret = "return "
	}
	native := ret + "native(" + cb.arguments(false) + ")\n"
	if cb.result == "" {
		native += "return\n"
	}
	args := "unsafe.Pointer(callback)"
	if len(cb.params) != 0 {
		args += ", " + cb.arguments(true)
	}
	call := "C.zirC_" + cb.name + "_call(" + args + ")\n"
	if cb.result != "" {
		call = "result := " + call + "return " + cb.convert(cb.result, "result", false) + "\n"
	}
	return "func zirC_" + cb.name + "_invoke(" + params + ") " + cb.result + " {\n" +
		"if callback == nil {panic(\"C callback is nil\")}\n" +
		"if target, found := zirCNativeCallbacks.Load(unsafe.Pointer(callback)); found {\n" +
		"if native, matches := target.(func(" + cb.parameters(false) + ") " + cb.result + "); matches {\n" + native + "}}\n" + call + "}"
}
func (cb *cCallback) cTypedef() string {
	var params []string
	for _, typ := range cb.params {
		params = append(params, cb.abiType(typ, false))
	}
	if len(params) == 0 {
		params = append(params, "void")
	}
	return "#ifndef ZIR_C_CALLBACK_" + cb.name + "\n#define ZIR_C_CALLBACK_" + cb.name + "\ntypedef " + cb.abiType(cb.result, false) + " (*zirC_" + cb.name + "_type)(" + strings.Join(params, ", ") + ");\n#endif\n"
}
func (cb *cCallback) cInvoker() string {
	var params, args []string
	for i, typ := range cb.params {
		params = append(params, fmt.Sprintf(", %s a%d", cb.abiType(typ, false), i))
		args = append(args, fmt.Sprintf("a%d", i))
	}
	ret := ""
	if cb.result != "" {
		ret = "return "
	}
	return "static inline " + cb.abiType(cb.result, false) + " zirC_" + cb.name + "_call(void *address" + strings.Join(params, "") + ") { " + ret + "((zirC_" + cb.name + "_type)address)(" + strings.Join(args, ", ") + "); }\n"
}
func (cb *cCallback) exportText(address cCallbackAddress) string {
	var args []string
	for i, typ := range cb.params {
		args = append(args, cb.convert(typ, fmt.Sprintf("a%d", i), false))
	}
	call := address.target + "(" + strings.Join(args, ", ") + ")\n"
	result := ""
	if cb.result != "" {
		result = cb.abiType(cb.result, true)
		call = "result := " + call + "return " + cb.convert(cb.result, "result", true) + "\n"
	}
	return "func " + address.name + "_export(" + cb.parameters(true) + ") " + result + " {\n" + call + "}"
}
func (cb *cCallback) cAddress(address cCallbackAddress) string {
	var params []string
	for i, typ := range cb.params {
		params = append(params, fmt.Sprintf("%s a%d", cb.abiType(typ, false), i))
	}
	if len(params) == 0 {
		params = append(params, "void")
	}
	return "extern " + cb.abiType(cb.result, false) + " " + address.name + "_export(" + strings.Join(params, ", ") + ");\nstatic inline void *" + address.name + "_get(void) { return (void *)&" + address.name + "_export; }\n"
}
func (c *converter) callbackSignature(fn *ast.FuncDecl, skip int) ([]string, string, bool) {
	if fn.Recv != nil || fn.Type.TypeParams != nil || fn.Type.Params == nil {
		return nil, "", false
	}
	var params []string
	for _, field := range fn.Type.Params.List {
		if len(field.Names) != 1 {
			return nil, "", false
		}
		params = append(params, sourceNode(c.fset, field.Type))
	}
	if len(params) < skip {
		return nil, "", false
	}
	params = params[skip:]
	result := ""
	if fn.Type.Results != nil {
		if len(fn.Type.Results.List) != 1 || len(fn.Type.Results.List[0].Names) != 0 {
			return nil, "", false
		}
		result = sourceNode(c.fset, fn.Type.Results.List[0].Type)
	}
	abi := &cCallback{types: c.cCallbacks.types}
	if abi.abiType(result, false) == "" {
		return nil, "", false
	}
	for _, typ := range params {
		if abi.abiType(typ, false) == "" {
			return nil, "", false
		}
	}
	return params, result, true
}

func (c *converter) prepareCallbacks(files []*ast.File) error {
	recovery := &cCallbackRecovery{files: make(map[*ast.File]bool), types: make(map[string]*cCallback), addresses: make(map[string]cCallbackAddress), calls: make(map[types.Object]*cCallback), targets: make(map[types.Object]types.Object)}
	nocgo := make(map[*ast.File]*ast.File)
	for i, file := range files {
		name := c.fset.Position(file.Pos()).Filename
		if !strings.HasSuffix(name, ".callbacks.nocgo.go") {
			continue
		}
		twin := strings.TrimSuffix(name, ".nocgo.go") + ".cgo.go"
		full, err := parser.ParseFile(c.fset, twin, nil, parser.ParseComments|parser.SkipObjectResolution)
		if err != nil || sourceOf(file) == "" || sourceOf(file) != sourceOf(full) {
			return c.unsupported(file, "C callback ABI companion is unavailable or inconsistent")
		}
		nocgo[full] = file
		files[i] = full
	}
	var companions []*ast.File
	functions := make(map[string]*ast.FuncDecl)
	owners := make(map[string]*ast.File)
	for _, f := range files {
		for _, decl := range f.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok && fn.Recv == nil {
				if functions[fn.Name.Name] != nil && strings.HasPrefix(fn.Name.Name, "zirC_") {
					return c.unsupported(fn, "duplicate exported C callback procedure")
				}
				functions[fn.Name.Name] = fn
				owners[fn.Name.Name] = f
			}
		}
		if strings.HasSuffix(c.fset.Position(f.Pos()).Filename, ".callbacks.cgo.go") && sourceOf(f) != "" {
			companions = append(companions, f)
		}
	}
	if len(companions) == 0 {
		return nil
	}

	// Discover all callback names before checking signatures that refer to them.
	c.cCallbacks = recovery
	for _, f := range companions {
		for _, decl := range f.Decls {
			fn, ok := decl.(*ast.FuncDecl)
			if !ok || !strings.HasPrefix(fn.Name.Name, "zirC_") || !strings.HasSuffix(fn.Name.Name, "_invoke") {
				continue
			}
			name := strings.TrimSuffix(strings.TrimPrefix(fn.Name.Name, "zirC_"), "_invoke")
			if recovery.types[name] != nil {
				return c.unsupported(fn, "duplicate exported C callback signature")
			}
			recovery.types[name] = &cCallback{name: name, invoke: fn, types: recovery.types}
		}
	}

	for _, f := range companions {
		for _, decl := range f.Decls {
			fn, ok := decl.(*ast.FuncDecl)
			if !ok || !strings.HasPrefix(fn.Name.Name, "zirC_") || !strings.HasSuffix(fn.Name.Name, "_invoke") {
				continue
			}
			name := strings.TrimSuffix(strings.TrimPrefix(fn.Name.Name, "zirC_"), "_invoke")
			params, result, ok := c.callbackSignature(fn, 1)
			if !ok || len(fn.Type.Params.List) == 0 || len(fn.Type.Params.List[0].Names) != 1 || fn.Type.Params.List[0].Names[0].Name != "callback" || sourceNode(c.fset, fn.Type.Params.List[0].Type) != name {
				return c.unsupported(fn, "unrecognized exported C callback signature")
			}
			recovery.types[name].params, recovery.types[name].result = params, result
		}
	}
	for _, f := range companions {
		for _, decl := range f.Decls {
			fn, ok := decl.(*ast.FuncDecl)
			if !ok || !strings.HasPrefix(fn.Name.Name, "zirC_callback_") || !strings.HasSuffix(fn.Name.Name, "_address") {
				continue
			}
			if fn.Body == nil || len(fn.Body.List) != 1 {
				return c.unsupported(fn, "unrecognized exported C callback address")
			}
			call := returnedCall(fn.Body.List[0])
			if len(fn.Body.List) != 1 || call == nil || len(call.Args) != 2 || ident(call.Fun) == nil || ident(call.Fun).Name != "zirCRegisterCallback" || ident(call.Args[1]) == nil {
				return c.unsupported(fn, "unrecognized exported C callback address")
			}
			name := strings.TrimSuffix(fn.Name.Name, "_address")
			target := ident(call.Args[1]).Name
			expected := "func " + fn.Name.Name + "() unsafe.Pointer { return zirCRegisterCallback(C." + name + "_get(), " + target + ") }"
			if !c.callbackFunctionMatches(fn, expected) || functions[target] == nil {
				return c.unsupported(fn, "unrecognized exported C callback address")
			}
			owner := strings.TrimSuffix(filepath.Base(sourceOf(owners[target])), ".zi")
			prefix := "zirC_callback_"
			if owner != "main" {
				prefix += owner + "_"
			}
			source, named := strings.CutPrefix(name, prefix)
			goSource, qualified := strings.CutPrefix(target, camel(owner)+"_")
			if owner == "" || !named || !qualified || source == "" || camel(source) != goSource {
				return c.unsupported(fn, "C callback source identity is unavailable")
			}
			recovery.addresses[name] = cCallbackAddress{name, target, source}
		}
	}
	for _, f := range companions {
		fragments := make(map[string]bool)
		for _, cb := range recovery.types {
			fragments[cb.cTypedef()] = true
			fragments[cb.cInvoker()] = true
		}
		for _, address := range recovery.addresses {
			fn := functions[address.target]
			params, result, ok := c.callbackSignature(fn, 0)
			if !ok {
				return c.unsupported(fn, "C callback target has an unsupported ABI signature")
			}
			cb := &cCallback{params: params, result: result, types: recovery.types}
			fragments[cb.cAddress(address)] = true
		}
		preamble := ""
		for _, decl := range f.Decls {
			if gen, ok := decl.(*ast.GenDecl); ok && gen.Tok == token.IMPORT && gen.Doc != nil {
				for _, spec := range gen.Specs {
					if spec.(*ast.ImportSpec).Path.Value == `"C"` {
						preamble = gen.Doc.Text()
					}
				}
			}
		}
		for _, spec := range f.Imports {
			if spec.Name != nil || spec.Path.Value != `"C"` && spec.Path.Value != `"unsafe"` {
				return c.unsupported(spec, "unexpected C callback companion import")
			}
			if spec.Path.Value == `"C"` && spec.Doc != nil {
				preamble = spec.Doc.Text()
			}
		}
		prefix := "#include <stdint.h>\n#include <stddef.h>\n#include <stdbool.h>\n" + cSymbolPreamble
		if !strings.HasPrefix(preamble, prefix) {
			return c.unsupported(f, "unrecognized exported C callback preamble")
		}
		preamble = strings.TrimPrefix(preamble, prefix)
		counts := make(map[string]int)
		for strings.TrimSpace(preamble) != "" {
			matched := false
			for fragment := range fragments {
				if strings.HasPrefix(preamble, fragment) {
					preamble = strings.TrimPrefix(preamble, fragment)
					counts[fragment]++
					matched = true
					break
				}
			}
			if !matched {
				return c.unsupported(f, "unrecognized exported C callback preamble fragment")
			}
		}
		declared := make(map[string]bool)
		for _, decl := range f.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok {
				declared[fn.Name.Name] = true
			}
		}
		for _, cb := range recovery.types {
			if declared["zirC_"+cb.name+"_invoke"] && (counts[cb.cTypedef()] == 0 || counts[cb.cInvoker()] != 1) {
				return c.unsupported(f, "incomplete or duplicated C callback ABI metadata")
			}
		}
		for _, address := range recovery.addresses {
			if !declared[address.name+"_address"] {
				continue
			}
			params, result, _ := c.callbackSignature(functions[address.target], 0)
			cb := &cCallback{params: params, result: result, types: recovery.types}
			if !declared[address.name+"_export"] || counts[cb.cAddress(address)] != 1 {
				return c.unsupported(f, "incomplete or duplicated C callback address metadata")
			}
		}
		if other := nocgo[f]; other != nil {
			expected := make(map[string]*ast.FuncDecl)
			for _, decl := range f.Decls {
				if fn, ok := decl.(*ast.FuncDecl); ok && !strings.HasSuffix(fn.Name.Name, "_export") {
					expected[fn.Name.Name] = fn
				}
			}
			for _, decl := range other.Decls {
				if gen, ok := decl.(*ast.GenDecl); ok {
					if gen.Tok == token.IMPORT {
						for _, spec := range gen.Specs {
							imp := spec.(*ast.ImportSpec)
							if imp.Name != nil || imp.Path.Value != `"unsafe"` {
								return c.unsupported(imp, "unexpected C callback profile import")
							}
						}
						continue
					}
					if sourceNode(c.fset, gen) == "var _ unsafe.Pointer" {
						continue
					}
					return c.unsupported(gen, "unexpected C callback profile declaration")
				}
				fn, ok := decl.(*ast.FuncDecl)
				if !ok || expected[fn.Name.Name] == nil {
					return c.unsupported(decl, "unexpected C callback profile procedure")
				}
				sig := *expected[fn.Name.Name]
				sig.Body = nil
				sig.Doc = nil
				text := strings.TrimSpace(sourceNode(token.NewFileSet(), &sig)) + `{panic("C callbacks require cgo")}`
				if !c.callbackFunctionMatches(fn, text) {
					return c.unsupported(fn, "unrecognized C callback profile stub")
				}
				delete(expected, fn.Name.Name)
			}
			if len(expected) != 0 {
				return c.unsupported(other, "incomplete C callback profile companion")
			}
		}
		var stubs []ast.Decl
		for _, decl := range f.Decls {
			if gen, ok := decl.(*ast.GenDecl); ok {
				if gen.Tok == token.IMPORT {
					continue
				}
				if sourceNode(c.fset, gen) != "var _ unsafe.Pointer" {
					return c.unsupported(gen, "unexpected C callback companion declaration")
				}
				stubs = append(stubs, gen)
				continue
			}
			fn, ok := decl.(*ast.FuncDecl)
			if !ok {
				return c.unsupported(decl, "unexpected C callback companion declaration")
			}
			name := fn.Name.Name
			valid := false
			keep := true
			if cb := recovery.types[strings.TrimSuffix(strings.TrimPrefix(name, "zirC_"), "_invoke")]; cb != nil && name == "zirC_"+cb.name+"_invoke" {
				valid = c.callbackFunctionMatches(fn, cb.invokeText())
			}
			if address, ok := recovery.addresses[strings.TrimSuffix(name, "_address")]; ok && name == address.name+"_address" {
				valid = true
			}
			if address, ok := recovery.addresses[strings.TrimSuffix(name, "_export")]; ok && name == address.name+"_export" {
				params, result, _ := c.callbackSignature(functions[address.target], 0)
				valid = c.callbackFunctionMatches(fn, (&cCallback{params: params, result: result, types: recovery.types}).exportText(address)) && fn.Doc != nil && len(fn.Doc.List) == 1 && fn.Doc.List[0].Text == "//export "+name
				keep = false
			}
			if !valid {
				return c.unsupported(fn, "unrecognized exported C callback trampoline")
			}
			if keep {
				fn.Body = nil
				stubs = append(stubs, fn)
			}
		}
		f.Decls = stubs
		f.Imports = nil

		imp, _ := parser.ParseFile(c.fset, "callback-import.go", "package p\nimport \"unsafe\"", 0)
		f.Decls = append(imp.Decls, f.Decls...)
		f.Imports = imp.Imports
		recovery.files[f] = true
	}
	registry := false
	for _, f := range files {
		if filepath.Base(c.fset.Position(f.Pos()).Filename) != "zir_callbacks.go" {
			continue
		}
		if registry {
			return c.unsupported(f, "duplicated C callback registry")
		}
		registry = true
		const expected = "package p\nimport \"sync\"\nimport \"unsafe\"\nvar zirCNativeCallbacks sync.Map\nfunc zirCRegisterCallback(address unsafe.Pointer, target any) unsafe.Pointer { zirCNativeCallbacks.LoadOrStore(address,target); return address }"
		template, _ := parser.ParseFile(token.NewFileSet(), "callback-registry.go", expected, 0)
		if len(f.Decls) != len(template.Decls) {
			return c.unsupported(f, "unrecognized C callback registry")
		}
		for i, decl := range f.Decls {
			if sourceNode(c.fset, decl) != sourceNode(token.NewFileSet(), template.Decls[i]) {
				return c.unsupported(decl, "unrecognized C callback registry")
			}
		}
		recovery.files[f] = true
	}
	if !registry {
		return c.unsupported(companions[0], "C callback registry is unavailable")
	}
	return nil
}
func (c *converter) indexCCallbacks() error {
	if c.cCallbacks == nil {
		return nil
	}
	for name, cb := range c.cCallbacks.types {
		obj := c.pkg.Scope().Lookup(name)
		named, ok := obj.(*types.TypeName)
		if !ok || named.IsAlias() || !types.Identical(named.Type().Underlying(), types.Typ[types.UnsafePointer]) {
			return c.unsupported(cb.invoke, "C callback has no matching exported pointer identity")
		}
		c.cCallbacks.calls[c.object(cb.invoke.Name)] = cb
	}
	for _, address := range c.cCallbacks.addresses {
		obj, target := c.pkg.Scope().Lookup(address.name+"_address"), c.pkg.Scope().Lookup(address.target)
		if obj == nil || target == nil {
			return fmt.Errorf("incomplete checked C callback identity")
		}
		c.cCallbacks.targets[obj] = target
		b := c.bindings[target]
		b.name = address.source
		c.bindings[target] = b
		c.uses[target]++
	}
	return nil
}
func (c *converter) cCallbackType(obj types.Object) string {
	if c.cCallbacks == nil {
		return ""
	}
	cb := c.cCallbacks.types[obj.Name()]
	if cb == nil {
		return ""
	}
	var params []string
	for _, field := range cb.invoke.Type.Params.List[1:] {
		params = append(params, c.typeExpr(field.Type))
	}
	result := "void"
	if cb.invoke.Type.Results != nil {
		result = c.typeExpr(cb.invoke.Type.Results.List[0].Type)
	}
	return "#type (" + strings.Join(params, ", ") + ") -> " + result + " #c_call"
}
func (c *converter) cCallbackCall(call *ast.CallExpr) (string, bool) {
	if c.cCallbacks == nil {
		return "", false
	}
	obj := c.callTarget(call)
	if cb := c.cCallbacks.calls[obj]; cb != nil && len(call.Args) == len(cb.params)+1 && !call.Ellipsis.IsValid() {
		return "(" + c.expr(call.Args[0]) + ")(" + strings.Join(c.args(call.Args[1:]), ", ") + ")", true
	}
	if target := c.cCallbacks.targets[obj]; target != nil && len(call.Args) == 0 && !call.Ellipsis.IsValid() {
		return c.ref(target), true
	}
	if id := ident(call.Fun); id != nil && c.cCallbacks.types[id.Name] != nil && c.info.Types[id].IsType() && len(call.Args) == 1 {
		inner, ok := ast.Unparen(call.Args[0]).(*ast.CallExpr)
		if ok && c.cCallbacks.targets[c.callTarget(inner)] != nil {
			return c.expr(inner), true
		}
	}
	return "", false
}
