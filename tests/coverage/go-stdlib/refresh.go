// Generate an inventory from the public functions and methods in the pinned Go
// build and in the pinned third-party modules that our Go programs import.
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
	"maps"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"slices"
	"sort"
	"strings"
)

type Package struct {
	ImportPath, Dir            string
	Imports, GoFiles, CgoFiles []string
}
type Row map[string]string

// Packages that the Waozi server imports beyond the most imported ones.
var serverPackages = []string{
	"bufio", "compress/gzip", "crypto", "crypto/cipher", "crypto/ed25519", "crypto/hkdf",
	"crypto/hmac", "crypto/rand", "crypto/rsa", "crypto/sha1", "crypto/sha256",
	"crypto/subtle", "crypto/x509", "database/sql", "embed", "encoding/base32",
	"encoding/base64", "encoding/binary", "encoding/hex", "encoding/pem", "flag",
	"image", "image/jpeg", "image/png", "log/slog", "maps", "math/big", "net", "net/http",
	"net/url", "os/exec", "os/signal", "regexp", "sync/atomic", "syscall",
}

type Module struct{ Path, Version, License string }

// Libraries that the Waozi server imports, at the versions it pins.
var libraries = map[string]Module{
	"github.com/grandcat/zeroconf":         {"github.com/grandcat/zeroconf", "v1.0.0", "MIT"},
	"github.com/klauspost/compress/zstd":   {"github.com/klauspost/compress", "v1.20.3", "BSD-3-Clause"},
	"github.com/mattn/go-sqlite3":          {"github.com/mattn/go-sqlite3", "v1.14.42", "MIT"},
	"golang.org/x/crypto/chacha20poly1305": {"golang.org/x/crypto", "v0.60.0", "BSD-3-Clause"},
}

func check(err error) {
	if err != nil {
		panic(err)
	}
}

// list reads the files that a Linux amd64 build with cgo selects.
func list(dir string, args ...string) []Package {
	cmd := exec.Command("go", append([]string{"list", "-json=ImportPath,Dir,Imports,GoFiles,CgoFiles"}, args...)...)
	cmd.Dir = dir
	cmd.Stderr = os.Stderr
	cmd.Env = append(os.Environ(), "CGO_ENABLED=1", "GOFLAGS=-mod=mod", "GOAMD64=v1", "GOWORK=off")
	data, err := cmd.Output()
	check(err)
	var packages []Package
	for d := json.NewDecoder(bytes.NewReader(data)); ; {
		var p Package
		err = d.Decode(&p)
		if err == io.EOF {
			return packages
		}
		check(err)
		packages = append(packages, p)
	}
}

// member names an exported function, or a method of an exported type.
func member(fn *ast.FuncDecl) string {
	if !fn.Name.IsExported() {
		return ""
	}
	if fn.Recv == nil {
		return fn.Name.Name
	}
	kind := fn.Recv.List[0].Type
	if star, ok := kind.(*ast.StarExpr); ok {
		kind = star.X
	}
	switch generic := kind.(type) {
	case *ast.IndexExpr:
		kind = generic.X
	case *ast.IndexListExpr:
		kind = generic.X
	}
	if name := kind.(*ast.Ident); name.IsExported() {
		return name.Name + "." + fn.Name.Name
	}
	return ""
}

func main() {
	const version = "go1.27.4"
	if runtime.Version() != version || runtime.GOOS != "linux" || runtime.GOARCH != "amd64" {
		panic("expected Go 1.27.4 linux/amd64")
	}
	packages := map[string]Package{}
	counts := map[string]int{}
	for _, p := range list("", "std", "cmd") {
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
	for _, s := range serverPackages {
		if !slices.Contains(selected, s) {
			selected = append(selected, s)
		}
	}

	// A temporary module resolves the libraries without touching any checkout.
	scratch, err := os.MkdirTemp("", "go-libraries-")
	check(err)
	defer os.RemoveAll(scratch)
	manifest := "module inventory\n\ngo 1.27\n"
	paths := slices.Sorted(maps.Keys(libraries))
	for _, s := range paths {
		manifest += "require " + libraries[s].Path + " " + libraries[s].Version + "\n"
	}
	check(os.WriteFile(filepath.Join(scratch, "go.mod"), []byte(manifest), 0600))
	for _, p := range list(scratch, paths...) {
		packages[p.ImportPath] = p
	}
	selected = append(selected, paths...)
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
				if fn, ok := decl.(*ast.FuncDecl); ok {
					if name := member(fn); name != "" {
						funcs = append(funcs, name)
					}
				}
			}
		}
		sort.Strings(funcs)
		release, license := version, "BSD-3-Clause"
		url := "https://pkg.go.dev/" + s + "@" + version
		if m, ok := libraries[s]; ok {
			release, license = m.Version, m.License
			url = "https://pkg.go.dev/" + m.Path + "@" + release + strings.TrimPrefix(s, m.Path)
		}
		sources = append(sources, Row{"name": s, "version": release, "url": url, "sha256": fmt.Sprintf("%x", digest.Sum(nil)), "license": license + ", function names"})
		for _, fn := range funcs {
			features = append(features, Row{"id": s + "." + fn, "category": s, "name": s + "." + fn, "url": url + "#" + fn})
		}
		fmt.Println(s, counts[s], len(funcs))
	}
	body, err := json.MarshalIndent(map[string]any{"$schema": "../inventory.schema.json", "suite": "go-stdlib", "sources": sources, "features": features, "excluded": []Row{}}, "", "  ")
	check(err)
	check(os.WriteFile("tests/coverage/go-stdlib/inventory.json", append(body, '\n'), 0644))
	fmt.Println(len(features), "public functions and methods")
}
