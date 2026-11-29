package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"hash/fnv"
	"path"
	"strconv"
	"strings"
)

type resultRecord struct {
	owner          *module
	value, failure types.Type
	node           *ast.TypeSpec
}

// Result's template is erased by zi2go. Recover it only from a generated
// specialization, its typed fields, resolved identity and its empty owner.
// Ordinary Go records with similar fields retain their declaration identity.
func (c *converter) indexResults() {
	c.results = make(map[types.Object]resultRecord)
	var owner *module
	for _, m := range c.modules {
		if m.generated && path.Base(m.source) == "result.zi" && len(m.file.Decls) == 0 {
			if owner != nil {
				return
			}
			owner = m
		}
	}
	if owner == nil {
		return
	}
	for _, f := range c.files {
		m := c.modules[f]
		if m == nil || !m.generated {
			continue
		}
		for _, decl := range f.Decls {
			group, ok := decl.(*ast.GenDecl)
			if !ok {
				continue
			}
			for _, spec := range group.Specs {
				s, ok := spec.(*ast.TypeSpec)
				if !ok || s.Assign.IsValid() || s.TypeParams != nil || !specializationName(s.Name.Name) {
					continue
				}
				obj := c.object(s.Name)
				named, ok := obj.Type().(*types.Named)
				if !ok || named.NumMethods() != 0 {
					continue
				}
				record, ok := named.Underlying().(*types.Struct)
				if !ok || record.NumFields() != 3 || record.Field(0).Name() != "IsOk" ||
					record.Field(1).Name() != "Value" || record.Field(2).Name() != "Error" ||
					!types.Identical(record.Field(0).Type(), types.Typ[types.Bool]) {
					continue
				}
				valid := true
				for i := 0; i < record.NumFields(); i++ {
					if record.Field(i).Embedded() || record.Tag(i) != "" || recursiveResult(record.Field(i).Type(), named, make(map[types.Type]bool)) {
						valid = false
					}
				}
				if !valid || !c.resultIdentity(owner, obj, record) {
					continue
				}
				c.results[obj] = resultRecord{owner, record.Field(1).Type(), record.Field(2).Type(), s}
				c.fields[record.Field(0)] = "is_ok"
				c.fields[record.Field(1)] = "value"
				c.fields[record.Field(2)] = "error"
			}
		}
	}
}

// The checker hashes the resolved template owner and argument declarations.
// Matching that identity distinguishes Result from a lookalike generated record.
func (c *converter) resultIdentity(owner *module, obj types.Object, record *types.Struct) bool {
	value, ok := c.resultArgument(record.Field(1).Type())
	if !ok {
		return false
	}
	failure, ok := c.resultArgument(record.Field(2).Type())
	if !ok {
		return false
	}
	hash := fnv.New64a()
	// type_application_hash intentionally omits the closing parenthesis.
	fmt.Fprintf(hash, "%s\x00\x00Result(%s,%s", strings.TrimSuffix(path.Base(owner.source), ".zi"), value, failure)
	return obj.Name() == fmt.Sprintf("__type_%016x", hash.Sum64())
}

func (c *converter) resultArgument(t types.Type) (string, bool) {
	switch t := t.(type) {
	case *types.Basic:
		names := map[types.BasicKind]string{
			types.Bool: "bool", types.Int: "isize", types.Int8: "s8", types.Int16: "s16", types.Int32: "s32", types.Int64: "s64",
			types.Uint: "usize", types.Uint8: "u8", types.Uint16: "u16", types.Uint32: "u32", types.Uint64: "u64",
			types.Float32: "float32", types.Float64: "float64", types.String: "string",
		}
		name, ok := names[t.Kind()]
		return name, ok
	case *types.Pointer:
		name, ok := c.resultArgument(t.Elem())
		return "*" + name, ok
	case *types.Slice:
		name, ok := c.resultArgument(t.Elem())
		return "[]" + name, ok
	case *types.Array:
		name, ok := c.resultArgument(t.Elem())
		return "[" + strconv.FormatInt(t.Len(), 10) + "]" + name, ok
	case *types.Named:
		if specializationName(t.Obj().Name()) {
			return t.Obj().Name(), true
		}
		return c.resultArgumentDeclaration(t.Obj())
	case *types.Alias:
		return c.resultArgumentDeclaration(t.Obj())
	}
	return "", false
}

func (c *converter) resultArgumentDeclaration(obj types.Object) (string, bool) {
	b := c.bindings[obj]
	if b.module == nil || !b.module.generated {
		return "", false
	}
	return strings.TrimSuffix(path.Base(b.module.source), ".zi") + ":" + b.name, true
}

func specializationName(name string) bool {
	hash, ok := strings.CutPrefix(name, "__type_")
	if !ok || len(hash) != 16 {
		return false
	}
	for _, digit := range hash {
		if !(digit >= '0' && digit <= '9' || digit >= 'a' && digit <= 'f') {
			return false
		}
	}
	return true
}

func recursiveResult(t types.Type, target types.Type, seen map[types.Type]bool) bool {
	if t == target {
		return true
	}
	if seen[t] {
		return false
	}
	seen[t] = true
	switch t := t.(type) {
	case *types.Named:
		return recursiveResult(t.Underlying(), target, seen)
	case *types.Alias:
		return recursiveResult(types.Unalias(t), target, seen)
	case *types.Pointer:
		return recursiveResult(t.Elem(), target, seen)
	case *types.Slice:
		return recursiveResult(t.Elem(), target, seen)
	case *types.Array:
		return recursiveResult(t.Elem(), target, seen)
	case *types.Map:
		return recursiveResult(t.Key(), target, seen) || recursiveResult(t.Elem(), target, seen)
	case *types.Struct:
		for i := 0; i < t.NumFields(); i++ {
			if recursiveResult(t.Field(i).Type(), target, seen) {
				return true
			}
		}
	}
	return false
}

func (c *converter) resultName(result resultRecord) string {
	name := "Result"
	if c.active != result.owner {
		// Qualifying the template also protects it from unrelated Result
		// declarations in the consuming module or its other open imports.
		alias := c.active.imports[result.owner]
		if alias == "" {
			alias = c.fresh("GoModule_")
			c.active.imports[result.owner] = alias
		}
		name = alias + "." + name
	}
	return name + "(" + c.typename(result.value, result.node) + ", " + c.typename(result.failure, result.node) + ")"
}

func (c *converter) restoreResultTemplate() {
	for _, result := range c.results {
		if strings.TrimSpace(result.owner.body.String()) == "" {
			result.owner.body.WriteString("Result :: struct($T: Type, $E: Type) { is_ok: bool; value: T; error: E; }\n")
		}
	}
}
