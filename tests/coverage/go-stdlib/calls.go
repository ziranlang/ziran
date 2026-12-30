// Discover direct calls from the parsed programs. Do not count the output
// harness as a fmt test in every unrelated package.
package main

import (
	"encoding/json"
	"flag"
	"go/ast"
	"go/importer"
	"go/parser"
	"go/token"
	"go/types"
	"os"
	"path/filepath"
	"sort"
	"strings"
)

// method names a called library method by the type that declares it. A call
// through an interface does not show which implementation ran.
func method(chosen *types.Selection) string {
	fn, ok := chosen.Obj().(*types.Func)
	if !ok || !fn.Exported() || fn.Pkg() == nil || fn.Pkg().Path() == "main" {
		return ""
	}
	receiver := types.Unalias(fn.Signature().Recv().Type())
	if pointer, ok := receiver.(*types.Pointer); ok {
		receiver = types.Unalias(pointer.Elem())
	}
	named, ok := receiver.(*types.Named)
	if !ok || types.IsInterface(named) || !named.Obj().Exported() {
		return ""
	}
	return fn.Pkg().Path() + "." + named.Obj().Name() + "." + fn.Name()
}

func main() {
	// An explicit program list lets the typed frontend use the same call
	// accounting without changing the default SDK's measured corpus.
	flag.Parse()
	files := flag.Args()
	if len(files) == 0 {
		var err error
		files, err = filepath.Glob("tests/coverage/go-stdlib/programs/*.go")
		if err != nil || len(files) == 0 {
			panic("missing Go library examples")
		}
	}
	result := map[string][]string{}
	conf := types.Config{Importer: importer.Default()}
	for _, file := range files {
		id := strings.TrimSuffix(filepath.Base(file), ".go")
		if _, exists := result[id]; exists {
			panic("duplicate program name: " + id)
		}
		fset := token.NewFileSet()
		parsed, e := parser.ParseFile(fset, file, nil, parser.SkipObjectResolution)
		if e != nil {
			panic(e)
		}
		info := types.Info{
			Uses:       map[*ast.Ident]types.Object{},
			Selections: map[*ast.SelectorExpr]*types.Selection{},
		}
		if _, err := conf.Check("main", fset, []*ast.File{parsed}, &info); err != nil {
			panic(err)
		}
		seen := map[string]bool{}
		ast.Inspect(parsed, func(n ast.Node) bool {
			call, ok := n.(*ast.CallExpr)
			if !ok {
				return true
			}
			fun := call.Fun
			switch inst := fun.(type) {
			case *ast.IndexExpr:
				fun = inst.X
			case *ast.IndexListExpr:
				fun = inst.X
			}
			sel, ok := fun.(*ast.SelectorExpr)
			if !ok {
				return true
			}
			if chosen := info.Selections[sel]; chosen != nil {
				if key := method(chosen); key != "" && !seen[key] {
					result[id] = append(result[id], key)
					seen[key] = true
				}
				return true
			}
			obj, ok := sel.X.(*ast.Ident)
			if !ok {
				return true
			}
			pkg, ok := info.Uses[obj].(*types.PkgName)
			if !ok {
				return true
			}
			if _, ok := info.Uses[sel.Sel].(*types.Func); !ok {
				return true
			}
			key := pkg.Imported().Path() + "." + sel.Sel.Name
			if key == "fmt.Println" && id != "fmt" && id != "format" {
				return true
			}
			if !seen[key] {
				result[id] = append(result[id], key)
				seen[key] = true
			}
			return true
		})
		if len(result[id]) == 0 {
			panic("no calls in " + id)
		}
		sort.Strings(result[id])
	}
	if err := json.NewEncoder(os.Stdout).Encode(result); err != nil {
		panic(err)
	}
}
