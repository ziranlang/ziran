package main

import (
	"fmt"
	"os"
	"path/filepath"
)

func main() {
	fmt.Println(os.Getpid() > 0, os.Getppid() > 0, os.Getuid() >= 0, os.Geteuid() >= 0, os.Getgid() >= 0, os.Getegid() >= 0, os.Getpagesize() > 0)
	groups, err := os.Getgroups()
	fmt.Println(err == nil, len(groups) >= 0)
	path, e := os.Executable()
	host, he := os.Hostname()
	wd, we := os.Getwd()
	abs, ae := filepath.Abs("a/../.")
	fmt.Println(e == nil, len(path) > 0, he == nil, len(host) > 0, we == nil, len(wd) > 0, ae == nil, abs == wd, os.IsPathSeparator('/'), os.IsPathSeparator('x'))
	fmt.Println(os.Setenv("ZX_GO_TEST", "ok") == nil, os.Getenv("ZX_GO_TEST"), os.Setenv("bad=key", "no") != nil)
	fmt.Println(os.ExpandEnv("$ZX_GO_TEST/${ZX_GO_TEST}/$"))
	fmt.Println(os.Expand("$x $9x ${ab} ${} $! $- $.", func(k string) string { return "[" + k + "]" }))
	fmt.Println(os.Unsetenv("ZX_GO_TEST") == nil)
	v, ok := os.LookupEnv("ZX_GO_TEST")
	fmt.Println(v, ok)
	os.Clearenv()
	fmt.Println(len(os.Environ()), os.TempDir())
	os.Setenv("HOME", "/local")
	os.Setenv("TMPDIR", "/scratch")
	os.Setenv("XDG_CONFIG_HOME", "/local/config")
	os.Setenv("EMPTY", "")
	v, ok = os.LookupEnv("EMPTY")
	fmt.Println(v, ok, len(os.Environ()), os.TempDir())
	h, eh := os.UserHomeDir()
	c, ec := os.UserCacheDir()
	d, ed := os.UserConfigDir()
	fmt.Println(h, eh == nil, c, ec == nil, d, ed == nil)
}
