package main

import (
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"go/types"
	"io"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
)

const cSymbolPreamble = "#define ZIR_C_STRINGIFY_(x) #x\n#define ZIR_C_STRINGIFY(x) ZIR_C_STRINGIFY_(x)\n#define ZIR_C_ASM_NAME(symbol) ZIR_C_STRINGIFY(__USER_LABEL_PREFIX__) symbol\n"

const cForeignPreamble = "#ifndef _GNU_SOURCE\n#define _GNU_SOURCE\n#endif\n#include <stdint.h>\n#include <stddef.h>\n#include <stdbool.h>\n#include <stdlib.h>\n#include <string.h>\n#include <stdio.h>\n" + cSymbolPreamble

var cForeignStatic = regexp.MustCompile(`^static ([A-Za-z_][A-Za-z0-9_]*\**) zirCall_([A-Za-z0-9_]+)\(([^\n]*)\) \{ (?:return \([^\n()]+\))?([A-Za-z_][A-Za-z0-9_]*)\(([^\n;]*)\); \}\n`)
var cForeignExtern = regexp.MustCompile(`^extern ([A-Za-z_][A-Za-z0-9_]*\**) zirNative_([A-Za-z0-9_]+)\(([^\n]*)\) __asm__\(ZIR_C_ASM_NAME\("([A-Za-z_][A-Za-z0-9_]*)"\)\);\n`)
var cForeignData = regexp.MustCompile(`^extern ([A-Za-z_][A-Za-z0-9_]*\**) zirNative_([A-Za-z0-9_]+) __asm__\(ZIR_C_ASM_NAME\("([A-Za-z_][A-Za-z0-9_]*)"\)\);\nstatic ([A-Za-z_][A-Za-z0-9_]*\**) zirCall_([A-Za-z0-9_]+)\(void\) \{ return zirNative_([A-Za-z0-9_]+); \}\n`)
var cForeignResultRecord = regexp.MustCompile(`^typedef struct \{\n((?:    [A-Za-z_][A-Za-z0-9_]*\** f[0-9]+;\n)+)\} zirRet_([A-Za-z0-9_]+);\n`)
var cForeignRecordStatic = regexp.MustCompile(`^static zirRet_([A-Za-z0-9_]+) zirCall_([A-Za-z0-9_]+)\(([^\n]*)\) \{ zirRet_([A-Za-z0-9_]+) zirOut; __auto_type zirResult = ([A-Za-z_][A-Za-z0-9_]*)\(([^\n;]*)\); _Static_assert\(sizeof\(zirResult\) == sizeof\(zirOut\), "C record result layout"\); __builtin_memcpy\(&zirOut, &zirResult, sizeof\(zirOut\)\); return zirOut; \}\n`)
var cForeignLibrary = regexp.MustCompile(`^#define ZIR_C_LIBRARY_([A-Za-z0-9_]+) ("(?:[^"\\\r\n]|\\[0-7]{3})*")\n`)
var cVarSpecialization = regexp.MustCompile(`^(.*)__zir_cvar_[0-9]+_[0-9]+$`)

type cForeignBinding struct {
	fn                            *ast.FuncDecl
	guard, source, symbol, result string
	library                       string
	params                        []string
	variadic                      bool
	data                          bool
	base                          *cForeignBinding
	records                       map[int]ast.Expr
	resultFields                  []*ast.Field
}

func cABIType(typ string, goSyntax bool) string {
	depth := len(typ) - len(strings.TrimRight(typ, "*"))
	base := strings.TrimRight(typ, "*")
	scalar := map[string]string{"int8_t": "s8", "uint8_t": "u8", "int16_t": "s16", "uint16_t": "u16", "int32_t": "s32", "uint32_t": "u32", "int64_t": "s64", "uint64_t": "u64", "size_t": "usize", "ptrdiff_t": "isize", "float": "float32", "double": "float64", "bool": "bool", "void": "void"}[base]
	if scalar == "" {
		return ""
	}
	if !goSyntax {
		return strings.Repeat("*", depth) + scalar
	}
	if base == "void" && depth > 0 {
		return strings.Repeat("*", depth-1) + "unsafe.Pointer"
	}
	return strings.Repeat("*", depth) + "C." + base
}
func cABIGoType(typ string) string {
	depth := len(typ) - len(strings.TrimRight(typ, "*"))
	base := strings.TrimRight(typ, "*")
	scalar := map[string]string{"int8_t": "int8", "uint8_t": "uint8", "int16_t": "int16", "uint16_t": "uint16", "int32_t": "int32", "uint32_t": "uint32", "int64_t": "int64", "uint64_t": "uint64", "size_t": "uint", "ptrdiff_t": "int", "float": "float32", "double": "float64", "bool": "bool"}[base]
	if base == "void" && depth > 0 {
		scalar = "byte"
	}
	if scalar == "" {
		return ""
	}
	return strings.Repeat("*", depth) + scalar
}

func cRecordPointer(typ string, expr ast.Expr, structs map[string]bool) bool {
	star, ok := expr.(*ast.StarExpr)
	if typ != "void*" || !ok {
		return false
	}
	name, ok := star.X.(*ast.Ident)
	return ok && structs[name.Name]
}

func cPackageStructTypes(files []*ast.File) map[string]*ast.StructType {
	structs := make(map[string]*ast.StructType)
	for _, file := range files {
		for _, decl := range file.Decls {
			gen, ok := decl.(*ast.GenDecl)
			if !ok || gen.Tok != token.TYPE {
				continue
			}
			for _, spec := range gen.Specs {
				if typeSpec, ok := spec.(*ast.TypeSpec); ok {
					if record, ok := typeSpec.Type.(*ast.StructType); ok {
						structs[typeSpec.Name.Name] = record
					}
				}
			}
		}
	}
	return structs
}

func cPackageStructs(files []*ast.File) map[string]bool {
	structs := make(map[string]bool)
	for _, file := range files {
		for _, decl := range file.Decls {
			gen, ok := decl.(*ast.GenDecl)
			if !ok || gen.Tok != token.TYPE {
				continue
			}
			for _, spec := range gen.Specs {
				if typeSpec, ok := spec.(*ast.TypeSpec); ok {
					if _, ok := typeSpec.Type.(*ast.StructType); ok {
						structs[typeSpec.Name.Name] = true
					}
				}
			}
		}
	}
	return structs
}

func (f *cForeignBinding) abiType(c *converter, index int, typ string) string {
	if record := f.records[index]; record != nil {
		return c.typeExpr(record)
	}
	return c.cForeignABIType(typ, false)
}

func (c *converter) cForeignCallback(typ string) *cCallback {
	if c.cCallbacks != nil && strings.HasPrefix(typ, "zirC_") && strings.HasSuffix(typ, "_type") {
		return c.cCallbacks.types[strings.TrimSuffix(strings.TrimPrefix(typ, "zirC_"), "_type")]
	}
	return nil
}
func (c *converter) cForeignABIType(typ string, goSyntax bool) string {
	if cb := c.cForeignCallback(typ); cb != nil {
		if goSyntax {
			return "C." + typ
		}
		return cb.name
	}
	return cABIType(typ, goSyntax)
}
func (c *converter) cForeignGoType(typ string) string {
	if cb := c.cForeignCallback(typ); cb != nil {
		return cb.name
	}
	return cABIGoType(typ)
}
func cImportPreamble(f *ast.File) string {
	for _, decl := range f.Decls {
		if gen, ok := decl.(*ast.GenDecl); ok && gen.Tok == token.IMPORT {
			for _, spec := range gen.Specs {
				if imp := spec.(*ast.ImportSpec); imp.Path.Value == `"C"` {
					if imp.Doc != nil {
						return imp.Doc.Text()
					}
					if gen.Doc != nil {
						return gen.Doc.Text()
					}
				}
			}
		}
	}
	return ""
}
func (f *cForeignBinding) goText(c *converter) string {
	var out strings.Builder
	sig := *f.fn
	sig.Body = nil
	sig.Doc = nil
	fmt.Fprintln(&out, strings.TrimSpace(sourceNode(c.fset, &sig))+" {\n")
	var args []string
	for i, typ := range f.params {
		name := fmt.Sprintf("a%d", i)
		value := name
		if strings.HasSuffix(typ, "*") {
			if typ != "void*" || f.records[i] != nil {

				goType := sourceNode(c.fset, f.fn.Type.Params.List[i].Type)
				if !strings.HasPrefix(goType, "*") {
					return ""
				}
				borrow := fmt.Sprintf("borrow%d", i)
				fmt.Fprintf(&out, "var %s []%s\nif %s != nil { %s = unsafe.Slice(%s, 1) }\n", borrow, strings.TrimPrefix(goType, "*"), name, borrow, name)
				value = "unsafe.SliceData(" + borrow + "[:])"
			}
			value = "unsafe.Pointer(" + value + ")"
		}
		args = append(args, "("+c.cForeignABIType(typ, true)+")("+value+")")
	}
	result := ""
	if f.result != "void" {
		result = "result := "
	}
	fmt.Fprintf(&out, "%sC.zirCall_%s_%s(%s)\n", result, f.guard, f.source, strings.Join(args, ", "))
	if f.resultFields != nil {
		var fields []string
		for index, field := range f.resultFields {
			goType := sourceNode(c.fset, field.Type)
			value := fmt.Sprintf("result.f%d", index)
			if strings.HasPrefix(goType, "*") || goType == "unsafe.Pointer" {
				value = "unsafe.Pointer(" + value + ")"
			}
			fields = append(fields, field.Names[0].Name+": ("+goType+")("+value+")")
		}
		fmt.Fprintf(&out, "return %s{%s}\n", sourceNode(c.fset, f.fn.Type.Results.List[0].Type), strings.Join(fields, ", "))
	} else if f.result != "void" {
		value := "result"
		if strings.HasSuffix(f.result, "*") {
			value = "unsafe.Pointer(result)"
		}
		fmt.Fprintf(&out, "return (%s)(%s)\n", sourceNode(c.fset, f.fn.Type.Results.List[0].Type), value)
	}
	out.WriteString("}")
	return out.String()
}
func (c *converter) prepareCForeigns(files []*ast.File) error {
	c.cForeigns = make(map[*ast.FuncDecl]*cForeignBinding)
	structs := cPackageStructs(files)
	structTypes := cPackageStructTypes(files)
	for _, file := range files {
		if c.cCallbacks != nil && c.cCallbacks.files[file] {
			continue
		}
		hasC := false
		for _, imp := range file.Imports {
			if imp.Path.Value == `"C"` {
				hasC = true
			}
		}
		if !hasC {
			continue
		}
		if sourceOf(file) == "" {
			return c.unsupported(file, "cgo imports require recoverable exporter ABI metadata")
		}
		if filepath.Base(c.fset.Position(file.Pos()).Filename) == "ziran_entry.go" {
			if err := c.prepareCEntry(file); err != nil {
				return err
			}
			continue
		}
		preamble := cImportPreamble(file)
		if !strings.HasPrefix(preamble, cForeignPreamble) {
			return c.unsupported(file, "unrecognized exported C ABI preamble")
		}
		preamble = strings.TrimPrefix(preamble, cForeignPreamble)
		mathLibrary := strings.HasPrefix(preamble, "#cgo !windows LDFLAGS: -lm\n")
		if mathLibrary {
			preamble = strings.TrimPrefix(preamble, "#cgo !windows LDFLAGS: -lm\n")
		}
		functions := make(map[string]*ast.FuncDecl)
		for _, decl := range file.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok {
				functions[fn.Name.Name] = fn
			}
		}
		guard := camel(strings.TrimSuffix(filepath.Base(sourceOf(file)), ".zi"))
		symbols := make(map[string]string)
		prototypes := make(map[string][]string)
		usedSymbols := make(map[string]bool)
		libraries := make(map[string]string)
		usedLibraries := make(map[string]bool)
		variadic := make(map[string]bool)
		resultRecords := make(map[string][]string)
		for strings.TrimSpace(preamble) != "" {
			consumed := false
			if c.cCallbacks != nil {
				for _, cb := range c.cCallbacks.types {
					if strings.HasPrefix(preamble, cb.cTypedef()) {
						preamble = strings.TrimPrefix(preamble, cb.cTypedef())
						consumed = true
						break
					}
				}
			}
			if consumed {
				continue
			}
			if match := cForeignLibrary.FindStringSubmatch(preamble); match != nil {
				if !strings.HasPrefix(match[1], guard+"_") || libraries[match[1]] != "" {
					return c.unsupported(file, "invalid exported C ABI library identity")
				}
				library, err := strconv.Unquote(match[2])
				if err != nil {
					return c.unsupported(file, "invalid exported C ABI library literal")
				}
				switch library {
				case "c", "libc", "m", "libm":
				default:
					return c.unsupported(file, "unsupported exported C ABI library")
				}
				libraries[match[1]] = library
				preamble = strings.TrimPrefix(preamble, match[0])
				continue
			}
			if match := cForeignResultRecord.FindStringSubmatch(preamble); match != nil {
				if resultRecords[match[2]] != nil {
					return c.unsupported(file, "duplicate exported C ABI record result")
				}
				var fieldTypes []string
				for index, line := range strings.Split(strings.TrimSuffix(match[1], "\n"), "\n") {
					typ, ok := strings.CutSuffix(strings.TrimPrefix(line, "    "), fmt.Sprintf(" f%d;", index))
					if !ok || cABIType(typ, false) == "" {
						return c.unsupported(file, "unsupported exported C ABI record result field")
					}
					fieldTypes = append(fieldTypes, typ)
				}
				resultRecords[match[2]] = fieldTypes
				preamble = strings.TrimPrefix(preamble, match[0])
				continue
			}
			if match := cForeignData.FindStringSubmatch(preamble); match != nil {
				if match[1] != match[4] || match[2] != match[5] || match[2] != match[6] || !strings.HasPrefix(match[2], guard+"_") || libraries[match[2]] == "" {
					return c.unsupported(file, "unrecognized exported C data declaration")
				}
				source := strings.TrimPrefix(match[2], guard+"_")
				fn := functions[guard+"_"+camel(source)]
				if fn == nil || fn.Recv != nil || fn.Type.TypeParams != nil || fn.Type.Params == nil || len(fn.Type.Params.List) != 0 {
					return c.unsupported(file, "C data declaration has no matching Go adapter")
				}
				if c.cForeigns[fn] != nil {
					return c.unsupported(fn, "duplicate exported C ABI adapter")
				}
				if c.cForeignABIType(match[1], false) == "" || fn.Type.Results == nil || len(fn.Type.Results.List) != 1 ||
					len(fn.Type.Results.List[0].Names) != 0 || sourceNode(c.fset, fn.Type.Results.List[0].Type) != c.cForeignGoType(match[1]) {
					return c.unsupported(fn, "C data type differs from Go adapter")
				}
				binding := &cForeignBinding{fn: fn, guard: guard, source: source, symbol: match[3], result: match[1], library: libraries[match[2]], data: true}
				if !c.callbackFunctionMatches(fn, binding.goText(c)) {
					return c.unsupported(fn, "unrecognized exported C data adapter")
				}
				usedLibraries[match[2]] = true
				c.cForeigns[fn] = binding
				preamble = strings.TrimPrefix(preamble, match[0])
				continue
			}
			if match := cForeignExtern.FindStringSubmatch(preamble); match != nil {
				if !strings.HasPrefix(match[2], guard+"_") || libraries[match[2]] == "" {
					return c.unsupported(file, "foreign C declaration has another module identity")
				}
				if symbols[match[2]] != "" {
					return c.unsupported(file, "duplicate exported C ABI declaration")
				}
				symbols[match[2]] = match[4]
				prototypes[match[2]] = []string{match[1], match[3]}
				variadic[match[2]] = strings.HasSuffix(match[3], ", ...")
				preamble = strings.TrimPrefix(preamble, match[0])
				continue
			}
			match := cForeignStatic.FindStringSubmatch(preamble)
			recordResult := false
			if record := cForeignRecordStatic.FindStringSubmatch(preamble); record != nil {
				if record[1] != record[2] || record[4] != record[2] || resultRecords[record[2]] == nil {
					return c.unsupported(file, "unrecognized exported C ABI record result adapter")
				}
				match = []string{record[0], "zirRet_" + record[1], record[2], record[3], record[5], record[6]}
				recordResult = true
			}
			if match == nil || !strings.HasPrefix(match[2], guard+"_") || libraries[match[2]] == "" {
				return c.unsupported(file, "unrecognized exported C ABI declaration")
			}
			source := strings.TrimPrefix(match[2], guard+"_")
			library := libraries[match[2]]
			usedLibraries[match[2]] = true
			fn := functions[guard+"_"+camel(source)]
			if fn == nil || fn.Recv != nil || fn.Type.TypeParams != nil {
				return c.unsupported(file, "C ABI declaration has no matching Go adapter")
			}
			if c.cForeigns[fn] != nil {
				return c.unsupported(fn, "duplicate exported C ABI adapter")
			}
			binding := &cForeignBinding{fn: fn, guard: guard, source: source, symbol: match[4], result: match[1], library: library, variadic: variadic[match[2]]}
			if strings.HasPrefix(binding.symbol, "zirNative_") {
				if binding.symbol != "zirNative_"+match[2] || symbols[match[2]] == "" {
					return c.unsupported(fn, "C ABI adapter has no matching linker symbol")
				}
				binding.symbol = symbols[match[2]]
			}
			if !recordResult && c.cForeignABIType(binding.result, false) == "" {
				return c.unsupported(fn, "unsupported exported C ABI result")
			}
			results := 0
			if fn.Type.Results != nil {
				results = len(fn.Type.Results.List)
			}
			binding.records = make(map[int]ast.Expr)
			if recordResult {
				if results != 1 || len(fn.Type.Results.List[0].Names) != 0 {
					return c.unsupported(fn, "C ABI record result shape differs from Go adapter")
				}
				name, ok := fn.Type.Results.List[0].Type.(*ast.Ident)
				record := structTypes[""]
				if ok {
					record = structTypes[name.Name]
				}
				fieldTypes := resultRecords[match[2]]
				if record == nil || record.Fields == nil || len(record.Fields.List) != len(fieldTypes) {
					return c.unsupported(fn, "C ABI record result differs from Go struct")
				}
				for index, field := range record.Fields.List {
					if len(field.Names) != 1 || sourceNode(c.fset, field.Type) != cABIGoType(fieldTypes[index]) {
						return c.unsupported(fn, "C ABI record result field differs from Go struct")
					}
				}
				binding.records[-1] = fn.Type.Results.List[0].Type
				binding.resultFields = record.Fields.List
			}
			if results == 1 && len(fn.Type.Results.List[0].Names) == 0 && cRecordPointer(binding.result, fn.Type.Results.List[0].Type, structs) {
				binding.records[-1] = fn.Type.Results.List[0].Type
			}
			if binding.result == "void" && results != 0 || binding.result != "void" && (results != 1 || len(fn.Type.Results.List[0].Names) != 0 || binding.records[-1] == nil && sourceNode(c.fset, fn.Type.Results.List[0].Type) != c.cForeignGoType(binding.result)) {
				return c.unsupported(fn, "C ABI result shape differs from Go adapter")
			}
			cparams := strings.Split(match[3], ", ")
			if match[3] == "void" {
				cparams = nil
			}
			if fn.Type.Params == nil || len(fn.Type.Params.List) != len(cparams) {
				return c.unsupported(fn, "C ABI parameter count differs from Go adapter")
			}
			var args []string
			for i, param := range cparams {
				typ, ok := strings.CutSuffix(param, fmt.Sprintf(" a%d", i))
				if !ok || c.cForeignABIType(typ, false) == "" || len(fn.Type.Params.List[i].Names) != 1 || fn.Type.Params.List[i].Names[0].Name != fmt.Sprintf("a%d", i) {
					return c.unsupported(fn, "unsupported exported C ABI parameter")
				}
				if cRecordPointer(typ, fn.Type.Params.List[i].Type, structs) {
					binding.records[i] = fn.Type.Params.List[i].Type
				} else if sourceNode(c.fset, fn.Type.Params.List[i].Type) != c.cForeignGoType(typ) {
					return c.unsupported(fn, "C ABI parameter type differs from Go adapter")
				}
				binding.params = append(binding.params, typ)
				arg := fmt.Sprintf("a%d", i)
				if cb := c.cForeignCallback(typ); cb != nil && !strings.HasPrefix(match[4], "zirNative_") {
					arg = "(void *)" + arg
				}
				args = append(args, arg)
			}
			if prototype := prototypes[match[2]]; strings.HasPrefix(match[4], "zirNative_") && prototype != nil {
				params := strings.TrimSuffix(prototype[1], ", ...")
				var types []string
				if params != "void" {
					types = strings.Split(params, ", ")
				}
				if prototype[0] != binding.result || len(types) > len(binding.params) || cVarSpecialization.FindStringSubmatch(binding.source) == nil && len(types) != len(binding.params) {
					return c.unsupported(fn, "C ABI linker prototype differs from adapter")
				}
				for i, typ := range types {
					if typ != binding.params[i] {
						return c.unsupported(fn, "C ABI linker parameter differs from adapter")
					}
				}
				usedSymbols[match[2]] = true
			}
			if match[5] != strings.Join(args, ", ") {
				return c.unsupported(fn, "C ABI argument forwarding differs from exporter")
			}
			prefix := ""
			if binding.result != "void" {
				prefix = "return (" + binding.result + ")"
			}
			expected := "static " + binding.result + " zirCall_" + guard + "_" + source + "(" + match[3] + ") { " + prefix + match[4] + "(" + match[5] + "); }\n"
			if recordResult {
				expected = "static " + binding.result + " zirCall_" + guard + "_" + source + "(" + match[3] + ") { " + binding.result + " zirOut; __auto_type zirResult = " +
					match[4] + "(" + match[5] + "); _Static_assert(sizeof(zirResult) == sizeof(zirOut), \"C record result layout\"); __builtin_memcpy(&zirOut, &zirResult, sizeof(zirOut)); return zirOut; }\n"
			}
			if expected != match[0] || !c.callbackFunctionMatches(fn, binding.goText(c)) {
				return c.unsupported(fn, "unrecognized exported C ABI adapter")
			}
			c.cForeigns[fn] = binding
			preamble = strings.TrimPrefix(preamble, match[0])
		}
		for name := range symbols {
			if !usedSymbols[name] {
				return c.unsupported(file, "C ABI linker declaration has no matching adapter")
			}
		}

		usesMath := false
		for name, library := range libraries {
			if !usedLibraries[name] {
				return c.unsupported(file, "C ABI library metadata has no matching adapter")
			}
			usesMath = usesMath || library == "m" || library == "libm"
		}
		if mathLibrary != usesMath {
			return c.unsupported(file, "C ABI math linker directive disagrees with library metadata")
		}

		byName := make(map[string]*cForeignBinding)
		for _, binding := range c.cForeigns {
			if binding.guard == guard {
				byName[binding.source] = binding
			}
		}
		for _, binding := range byName {
			match := cVarSpecialization.FindStringSubmatch(binding.source)
			if match == nil {
				continue
			}
			base := byName[match[1]]
			if base == nil || base.result != binding.result || base.library != binding.library || base.symbol != binding.symbol || len(base.params) > len(binding.params) {
				return c.unsupported(binding.fn, "C variadic specialization has no matching checked base")
			}
			for i, typ := range base.params {
				if typ != binding.params[i] {
					return c.unsupported(binding.fn, "C variadic specialization changes a fixed parameter")
				}
			}
			base.variadic = true
			binding.base = base
		}
		var decls []ast.Decl
		var imports []*ast.ImportSpec
		for _, decl := range file.Decls {
			if gen, ok := decl.(*ast.GenDecl); ok && gen.Tok == token.IMPORT {
				var specs []ast.Spec
				for _, spec := range gen.Specs {
					imp := spec.(*ast.ImportSpec)
					if imp.Path.Value != `"C"` {
						specs = append(specs, spec)
						imports = append(imports, imp)
					}
				}
				if len(specs) > 0 {
					gen.Specs = specs
					gen.Doc = nil
					decls = append(decls, gen)
				}
				continue
			}
			if fn, ok := decl.(*ast.FuncDecl); ok {
				if c.cForeigns[fn] != nil {
					fn.Body = nil
				} else {
					invalid := false
					ast.Inspect(fn, func(n ast.Node) bool {
						if id, ok := n.(*ast.Ident); ok && id.Name == "C" {
							invalid = true
						}
						return true
					})
					if invalid {
						return c.unsupported(fn, "unrecognized C use outside checked ABI adapter")
					}
				}
			}
			if gen, ok := decl.(*ast.GenDecl); ok && sourceNode(c.fset, gen) == "var _ unsafe.Pointer" {
				c.skipped[gen] = true
			}
			decls = append(decls, decl)
		}
		file.Decls, file.Imports = decls, imports
	}
	return nil
}
func (c *converter) indexCForeigns() {
	c.cForeignCalls = make(map[types.Object]*cForeignBinding)
	for fn, binding := range c.cForeigns {
		obj := c.object(fn.Name)
		c.cForeignCalls[obj] = binding
		b := c.bindings[obj]
		b.name = binding.source
		c.bindings[obj] = b
	}
	for fn, binding := range c.cForeigns {
		if binding.base != nil {
			c.bindings[c.object(fn.Name)] = c.bindings[c.object(binding.base.fn.Name)]
			c.skipped[fn] = true
		}
	}
}
func (c *converter) cForeignDeclaration(fn *ast.FuncDecl, out io.Writer) bool {
	binding := c.cForeigns[fn]
	if binding == nil {
		return false
	}
	if c.active.cLibraries == nil {
		c.active.cLibraries = make(map[string]string)
	}
	library := c.active.cLibraries[binding.library]
	if library == "" {
		library = c.fresh("GoCLibrary_")
		c.active.cLibraries[binding.library] = library
		c.active.externs = append(c.active.externs, library+" :: #system_library "+quote(binding.library)+";")
	}
	if binding.data {
		writeLine(out, 0, c.ref(c.object(fn.Name))+": "+c.cForeignABIType(binding.result, false)+" #foreign "+library+" "+quote(binding.symbol)+";\n")
		return true
	}
	var params []string
	for i, typ := range binding.params {
		params = append(params, fmt.Sprintf("a%d: %s", i, binding.abiType(c, i, typ)))
	}
	if binding.variadic {
		params = append(params, "arguments: ..any")
	}
	text := c.ref(c.object(fn.Name)) + " :: (" + strings.Join(params, ", ") + ")"
	if binding.result != "void" {
		text += " -> " + binding.abiType(c, -1, binding.result)
	}
	writeLine(out, 0, text+" #foreign "+library+" "+quote(binding.symbol)+";\n")
	return true
}
func (c *converter) prepareCEntry(file *ast.File) error {
	if len(file.Decls) != 2 || len(file.Imports) != 1 || file.Imports[0].Path.Value != `"C"` || strings.TrimSpace(cImportPreamble(file)) != "#include <stdlib.h>" {
		return c.unsupported(file, "unrecognized generated C process entry")
	}
	fn, ok := file.Decls[1].(*ast.FuncDecl)
	if !ok || fn.Name.Name != "main" || fn.Body == nil || len(fn.Body.List) != 2 {
		return c.unsupported(file, "unrecognized generated C process entry")
	}
	assign, ok := fn.Body.List[0].(*ast.AssignStmt)
	if !ok || assign.Tok != token.DEFINE || len(assign.Lhs) != 1 || ident(assign.Lhs[0]) == nil || ident(assign.Lhs[0]).Name != "result" || len(assign.Rhs) != 1 {
		return c.unsupported(fn, "unrecognized generated C process entry")
	}
	call, ok := assign.Rhs[0].(*ast.CallExpr)
	if !ok || ident(call.Fun) == nil || len(call.Args) != 0 {
		return c.unsupported(fn, "unrecognized generated C process entry")
	}
	target := ident(call.Fun).Name
	if !c.callbackFunctionMatches(fn, "func main(){result := "+target+"(); C.exit(C.int(result))}") {
		return c.unsupported(fn, "unrecognized generated C process exit")
	}

	normalized, _ := parser.ParseFile(c.fset, c.fset.Position(file.Pos()).Filename, "package "+file.Name.Name+"\nimport \"os\"\nfunc main(){os.Exit(int("+target+"()))}", 0)
	file.Decls, file.Imports = normalized.Decls, normalized.Imports
	return nil
}

func (c *converter) cForeignCall(call *ast.CallExpr) (string, bool) {
	binding := c.cForeignCalls[c.callTarget(call)]
	if binding == nil || call.Ellipsis.IsValid() || len(call.Args) != len(binding.params) {
		return "", false
	}
	if binding.data {
		return c.ref(c.object(binding.fn.Name)), true
	}
	base := binding
	if binding.base != nil {
		base = binding.base
	}
	var args []string
	for i, arg := range call.Args {
		if i < len(base.params) {
			if conversion, ok := ast.Unparen(arg).(*ast.CallExpr); ok && len(conversion.Args) == 1 && c.info.Types[conversion.Fun].IsType() && c.info.TypeOf(conversion).String() == c.cForeignGoType(binding.params[i]) {
				if basic, ok := c.info.TypeOf(conversion).Underlying().(*types.Basic); ok && basic.Info()&types.IsInteger != 0 && c.info.Types[conversion].Value != nil {
					if literal, ok := ast.Unparen(conversion.Args[0]).(*ast.BasicLit); ok && literal.Kind == token.INT {
						arg = conversion.Args[0]
					}
				}
			}
		}
		if i < len(base.params) && (binding.params[i] == "double" || binding.params[i] == "float") {
			if conversion, ok := ast.Unparen(arg).(*ast.CallExpr); ok && len(conversion.Args) == 1 && c.info.Types[conversion.Fun].IsType() && c.info.TypeOf(conversion).String() == c.cForeignGoType(binding.params[i]) {
				if types.Identical(c.info.TypeOf(conversion), c.info.TypeOf(conversion.Args[0])) || c.info.Types[conversion.Args[0]].Value != nil {
					arg = conversion.Args[0]
				}
			}
		}
		if i >= len(base.params) && binding.params[i] == "double" {
			if conversion, ok := ast.Unparen(arg).(*ast.CallExpr); ok && len(conversion.Args) == 1 && c.info.Types[conversion.Fun].IsType() && c.info.TypeOf(conversion) == types.Typ[types.Float64] {
				inner := c.info.TypeOf(conversion.Args[0])
				if inner == types.Typ[types.Float64] || inner == types.Typ[types.Float32] {
					arg = conversion.Args[0]
				}
			}
		}
		args = append(args, c.expr(arg))
	}
	return c.ref(c.object(base.fn.Name)) + "(" + strings.Join(args, ", ") + ")", true
}
