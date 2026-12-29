// Generate an inventory from the public functions in the pinned Go build.
package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/json"
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"io"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"sort"
	"strings"
)

type Package struct {
	ImportPath, Dir            string
	Imports, GoFiles, CgoFiles []string
}
type Row map[string]string

func check(err error) {
	if err != nil {
		panic(err)
	}
}
func main() {
	const version = "go1.27.4"
	if runtime.Version() != version || runtime.GOOS != "linux" || runtime.GOARCH != "amd64" {
		panic("expected Go 1.27.4 linux/amd64")
	}
	cmd := exec.Command("go", "list", "-json=ImportPath,Dir,Imports,GoFiles,CgoFiles", "std", "cmd")
	cmd.Env = append(os.Environ(), "CGO_ENABLED=1", "GOFLAGS=", "GOAMD64=v1")
	data, err := cmd.Output()
	check(err)
	d := json.NewDecoder(bytes.NewReader(data))
	packages := map[string]Package{}
	counts := map[string]int{}
	for {
		var p Package
		err = d.Decode(&p)
		if err == io.EOF {
			break
		}
		check(err)
		packages[p.ImportPath] = p
		for _, s := range p.Imports {
			counts[s]++
		}
	}
	var names []string
	for s := range packages {
		if s != "unsafe" && !strings.Contains("/"+s+"/", "/internal/") && !strings.HasPrefix(s, "cmd/") && !strings.HasPrefix(s, "vendor/") && counts[s] > 0 {
			names = append(names, s)
		}
	}
	sort.Slice(names, func(i, j int) bool {
		a, b := names[i], names[j]
		if counts[a] == counts[b] {
			return a < b
		}
		return counts[a] > counts[b]
	})
	selected := append(names[:16:16], "context", "encoding/json", "path", "cmp")
	var sources, features []Row
	for _, s := range selected {
		p := packages[s]
		digest := sha256.New()
		files := append(p.GoFiles, p.CgoFiles...)
		sort.Strings(files)
		var funcs []string
		for _, f := range files {
			src, e := os.ReadFile(filepath.Join(p.Dir, f))
			check(e)
			fmt.Fprintf(digest, "%s\x00%d\x00", f, len(src))
			digest.Write(src)
			file, e := parser.ParseFile(token.NewFileSet(), f, src, parser.SkipObjectResolution)
			check(e)
			for _, decl := range file.Decls {
				if fn, ok := decl.(*ast.FuncDecl); ok && fn.Recv == nil && fn.Name.IsExported() {
					funcs = append(funcs, fn.Name.Name)
				}
			}
		}
		sort.Strings(funcs)
		url := "https://pkg.go.dev/" + s + "@" + version
		sources = append(sources, Row{"name": s, "version": version, "url": url, "sha256": fmt.Sprintf("%x", digest.Sum(nil)), "license": "BSD-3-Clause, function names"})
		for _, fn := range funcs {
			features = append(features, Row{"id": s + "." + fn, "category": s, "name": s + "." + fn, "url": url + "#" + fn})
		}
		fmt.Println(s, counts[s], len(funcs))
	}
	body, err := json.MarshalIndent(map[string]any{"$schema": "../inventory.schema.json", "suite": "go-stdlib", "sources": sources, "features": features, "excluded": []Row{}}, "", "  ")
	check(err)
	check(os.WriteFile("tests/coverage/go-stdlib/inventory.json", append(body, '\n'), 0644))
	fmt.Println(len(features), "public functions")
}
