// Command runtime-stub writes stand-ins for the YAKBD keyboard runtimes that the on-screen targets build on, for the
// editor's targets check: an Android input-method runtime APK with the runtime's shape (manifest, input-method
// declaration, runtime manifest; no code) and an iOS runtime source folder (yakbd-cli's own stub). They let
// `yakbd compile -target androidime|ios` run end to end; what they build does not type anything.
//
// It uses yakbd-cli's apk package, so tools/runtime-stubs.sh runs it from inside a yakbd-cli checkout:
//
//	go run ./cmd/yakbd-gui-runtime-stub <out>
package main

import (
	"fmt"
	"os"
	"path/filepath"

	"github.com/yakbd/yakbd-cli/apk"
)

func main() {
	if len(os.Args) != 2 {
		fmt.Fprintln(os.Stderr, "usage: runtime-stub <out folder>")
		os.Exit(2)
	}
	if err := androidime(filepath.Join(os.Args[1], "androidime-runtime.apk")); err != nil {
		fmt.Fprintln(os.Stderr, "runtime-stub:", err)
		os.Exit(1)
	}
}

func androidime(path string) error {
	ns := []apk.Namespace{{Prefix: "android", URI: apk.AndroidNS}}
	m := apk.E("manifest", []*apk.Attr{{Name: "package", Value: apk.String("org.yakbd.runtime")}},
		apk.E("application", []*apk.Attr{apk.A("label", apk.String("YAKBD"))},
			apk.E("service", []*apk.Attr{apk.A("name", apk.String("org.yakbd.runtime.YakbdIme"))})))
	m.Namespaces = ns
	im := apk.E("input-method", nil, apk.E("subtype", []*apk.Attr{apk.A("languageTag", apk.String("und"))}))
	im.Namespaces = ns
	manifest, err := apk.EncodeXML(m)
	if err != nil {
		return err
	}
	method, err := apk.EncodeXML(im)
	if err != nil {
		return err
	}
	a := &apk.Archive{Entries: []*apk.Entry{
		{Name: "AndroidManifest.xml", Data: manifest},
		{Name: "res/xml/method.xml", Data: method},
		{Name: "assets/yakbd/runtime.json", Data: []byte(`{"touchRuntime":[1],"target":"androidime","version":"stub","layoutPath":"assets/yakbd/layout.json"}`)},
	}}
	s, err := apk.GenerateSigner()
	if err != nil {
		return err
	}
	b, err := a.Sign(s)
	if err != nil {
		return err
	}
	return os.WriteFile(path, b, 0o644)
}
