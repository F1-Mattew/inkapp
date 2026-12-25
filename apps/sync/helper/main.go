// inkapp-sync: the network half of Sync (docs/sync.md).
//
//	inkapp-sync sync --adds DIR --config FILE --status FILE
//	inkapp-sync undo --adds DIR --config FILE --status FILE
//
// Up: what the learner wrote and the apps' logs go to a private GitHub
// repository. Down: the latest published release of the apps is installed.
// It is written in Go, unlike the apps, because it needs HTTPS: Go's TLS and
// the root certificates are inside the static binary, and the Kobo's own
// OpenSSL is far too old. The screen is drawn by ../src/sync.c, which runs
// this program and reads the status file.
//
//go:debug x509usefallbackroots=1
package main

import (
	"crypto/x509"
	"errors"
	"flag"
	"fmt"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"time"

	_ "golang.org/x/crypto/x509roots/fallback" // with the go:debug line above: never the Kobo's own, old store
)

const defaultAppRepo = "mathieuduverne/inkapp"

// failure carries a short code that the screen translates.
type failure struct {
	code string
	err  error
}

func (f *failure) Error() string { return f.code + ": " + f.err.Error() }
func (f *failure) Unwrap() error { return f.err }

func fail(code string, format string, args ...any) error {
	return &failure{code, fmt.Errorf(format, args...)}
}

// codeOf turns any error into a code the screen knows.
func codeOf(err error) string {
	var f *failure
	if errors.As(err, &f) {
		return f.code
	}
	var bad x509.CertificateInvalidError
	if errors.As(err, &bad) && bad.Reason == x509.Expired {
		return "clock" // the Kobo's date is wrong
	}
	var pe *os.PathError
	if errors.As(err, &pe) {
		return "disk"
	}
	return "net"
}

// status is the file the screen polls: one line per direction, "up CODE ARG".
type status struct {
	path     string
	up, down string
}

func (s *status) set(which *string, code, arg string) {
	*which = strings.TrimSpace(code + " " + arg)
	tmp := s.path + ".tmp"
	text := "up " + s.up + "\ndown " + s.down + "\n"
	if os.WriteFile(tmp, []byte(text), 0o644) == nil {
		os.Rename(tmp, s.path)
	}
}

func (s *status) setUp(code, arg string)   { s.set(&s.up, code, arg) }
func (s *status) setDown(code, arg string) { s.set(&s.down, code, arg) }

type config struct {
	repo, token, app string
	skip             string // a version the learner went back from
}

func readConfig(path string) config {
	c := config{app: defaultAppRepo}
	text, _ := os.ReadFile(path)
	for _, line := range strings.Split(string(text), "\n") {
		key, value, ok := strings.Cut(strings.TrimSpace(line), "=")
		if !ok || strings.HasPrefix(key, "#") {
			continue
		}
		value = strings.TrimSpace(value)
		switch strings.TrimSpace(key) {
		case "repo":
			c.repo = value
		case "token":
			c.token = value
		case "app":
			c.app = value
		}
	}
	skip, _ := os.ReadFile(skipPath(path))
	c.skip = strings.TrimSpace(string(skip))
	return c
}

func skipPath(config string) string { return filepath.Join(filepath.Dir(config), "skip.txt") }

// waitNetwork gives Nickel time to join the Wi-Fi network it was asked to join.
func waitNetwork(host string, limit time.Duration) error {
	end := time.Now().Add(limit)
	for {
		conn, err := net.DialTimeout("tcp", host, 5*time.Second)
		if err == nil {
			conn.Close()
			return nil
		}
		if time.Now().After(end) {
			return fail("wifi", "no network: %v", err)
		}
		time.Sleep(time.Second)
	}
}

func main() {
	if len(os.Args) < 2 || (os.Args[1] != "sync" && os.Args[1] != "undo") {
		fmt.Fprintln(os.Stderr, "usage: inkapp-sync sync|undo --adds DIR --config FILE --status FILE")
		os.Exit(2)
	}
	fs := flag.NewFlagSet(os.Args[1], flag.ExitOnError)
	adds := fs.String("adds", "/mnt/onboard/.adds", "folder holding mathlab/ and inkapp/")
	conf := fs.String("config", "", "repo=, token= (docs/sync.md)")
	stat := fs.String("status", "", "file the screen reads")
	fs.Parse(os.Args[2:])

	st := &status{path: *stat, up: "wait", down: "wait"}
	u := &updater{adds: *adds}
	cfg := readConfig(*conf)
	if os.Args[1] == "undo" {
		st.up = "idle"
		from := u.installed()
		err := u.undo()
		if err == nil {
			err = os.WriteFile(skipPath(*conf), []byte(from+"\n"), 0o644)
		}
		finish(err, func() { st.setDown("undone", u.installed()) }, st.setDown)
		return
	}

	gh := &github{api: "https://api.github.com", client: &http.Client{Timeout: 20 * time.Minute}, token: cfg.token}
	st.setUp("wait", "")
	if err := waitNetwork("api.github.com:443", 45*time.Second); err != nil {
		log(err)
		st.setDown("fail", codeOf(err))
		st.setUp("fail", codeOf(err))
		os.Exit(1)
	}
	n, err := upload(gh, cfg.repo, *adds, func(done, total int) { st.setUp("run", fmt.Sprintf("%d/%d", done, total)) })
	ok := finish(err, func() { st.setUp("ok", fmt.Sprint(n)) }, st.setUp)

	// No token here: the app repository is public.
	public := &github{api: gh.api, client: gh.client}
	code, version, err := u.update(public, cfg.app, cfg.skip, st.setDown)
	ok = finish(err, func() { st.setDown(code, version) }, st.setDown) && ok
	if !ok {
		os.Exit(1)
	}
}

func finish(err error, good func(), set func(code, arg string)) bool {
	if err != nil {
		log(err)
		set("fail", codeOf(err))
		return false
	}
	good()
	return true
}

func log(err error) {
	fmt.Fprintf(os.Stderr, "%s inkapp-sync: %v\n", time.Now().Format("2006-01-02 15:04:05"), err)
}
