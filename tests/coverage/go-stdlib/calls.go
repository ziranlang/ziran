// Discover direct calls from the parsed programs. Do not count the output
// harness as a fmt test in every unrelated package.
package main

import (
	"encoding/json"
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

func main() {
	files, err := filepath.Glob("tests/coverage/go-stdlib/programs/*.go")
	if err != nil || len(files) == 0 {
		panic("missing Go library examples")
	}
	result := map[string][]string{}
	conf := types.Config{Importer: importer.Default()}
	for _, file := range files {
		id := strings.TrimSuffix(filepath.Base(file), ".go")
		fset := token.NewFileSet()
		parsed, e := parser.ParseFile(fset, file, nil, parser.SkipObjectResolution)
		if e != nil {
			panic(e)
		}
		info := types.Info{Uses: map[*ast.Ident]types.Object{}}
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
	if err = json.NewEncoder(os.Stdout).Encode(result); err != nil {
		panic(err)
	}
}
