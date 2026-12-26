// inkapp-sync: the network half of Sync (docs/sync.md).
//
//	inkapp-sync VERB --adds DIR --config FILE --run DIR [--log FILE] [--version TAG]
//
//	send      what the learner wrote and the apps' logs go to a private GitHub repository,
//	          and the models trained on it come back (models.go)
//	check     lists the published versions of the apps
//	get       downloads --version and unpacks it next to the apps; goes on where it stopped
//	install   puts the downloaded version in place; finishes an installation cut short
//	undo      goes back to the version before
//	erase     forgets a download
//
// It is written in Go, unlike the apps, because it needs HTTPS: Go's TLS and
// the root certificates are inside the static binary, and the Kobo's own
// OpenSSL is far too old. The screen is drawn by ../src/sync.c, which starts
// this program detached and reads what it is doing in RUN/VERB: "CODE ARG".
//
// It outlives the screen, so it must never hold the shared storage: it runs
// from /tmp, opens files there only for a moment, and quits when a USB cable
// is plugged in.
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
	"syscall"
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
	if errors.Is(err, syscall.ENOSPC) {
		return "space"
	}
	var api *apiError
	if errors.As(err, &api) && (api.status == 403 || api.status == 429) {
		return "limit" // too many questions in an hour, from this network
	}
	var pe *os.PathError
	if errors.As(err, &pe) {
		return "disk"
	}
	return "net"
}

type config struct{ repo, token, app string }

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
	return c
}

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

// quitOnCable ends the program as soon as a cable is plugged in, whatever it
// was doing: Nickel can only share the storage if nothing holds it (see "USB
// cable" in core/src/platform/kobo/kobo.c). Every step can be taken up again.
func quitOnCable(quit func()) {
	paths, _ := filepath.Glob("/sys/class/power_supply/*/online")
	read := func(p string) string {
		text, _ := os.ReadFile(p)
		return strings.TrimSpace(string(text))
	}
	last := map[string]string{}
	for _, p := range paths {
		last[p] = read(p)
	}
	go func() {
		for range time.Tick(300 * time.Millisecond) {
			for _, p := range paths {
				now := read(p)
				if now != last[p] && now != "0" && now != "" {
					quit()
				}
				last[p] = now
			}
		}
	}()
}

var logPath string

// log opens the file for one line only.
func log(err error) {
	line := fmt.Sprintf("%s inkapp-sync: %v\n", time.Now().Format("2006-01-02 15:04:05"), err)
	if f, ferr := os.OpenFile(logPath, os.O_WRONLY|os.O_CREATE|os.O_APPEND, 0o644); ferr == nil {
		f.WriteString(line)
		f.Close()
		return
	}
	fmt.Fprint(os.Stderr, line)
}

func main() {
	if len(os.Args) < 2 {
		fmt.Fprintln(os.Stderr, "usage: inkapp-sync send|check|get|install|undo|erase --adds DIR --config FILE --run DIR")
		os.Exit(2)
	}
	verb := os.Args[1]
	fs := flag.NewFlagSet(verb, flag.ExitOnError)
	adds := fs.String("adds", "/mnt/onboard/.adds", "folder holding mathlab/ and inkapp/")
	conf := fs.String("config", "", "repo=, token= (docs/sync.md)")
	run := fs.String("run", "/tmp/inkapp-sync", "folder of the files the screen reads")
	version := fs.String("version", "", "version to download, such as v0.2.0")
	fs.StringVar(&logPath, "log", "", "log file")
	fs.Parse(os.Args[2:])

	set := func(code, arg string) {
		path := filepath.Join(*run, verb)
		if os.WriteFile(path+".tmp", []byte(strings.TrimSpace(code+" "+arg)+"\n"), 0o644) == nil {
			os.Rename(path+".tmp", path)
		}
	}
	// the screen stops a download with this
	os.WriteFile(filepath.Join(*run, verb+".pid"), []byte(fmt.Sprint(os.Getpid())), 0o644)
	quitOnCable(func() {
		set("fail", "cable")
		os.Exit(1)
	})

	cfg := readConfig(*conf)
	public := &github{api: "https://api.github.com", client: http.DefaultClient, limit: time.Minute} // no token: the app repository is public
	u := &updater{adds: *adds, skip: filepath.Join(filepath.Dir(*conf), "skip.txt")}
	arg, err := "", error(nil)
	set("wait", "")
	switch verb {
	case "send", "check":
		if err = waitNetwork("api.github.com:443", 45*time.Second); err != nil {
			break
		}
		if verb == "check" {
			err = check(public, cfg.app, filepath.Join(filepath.Dir(*conf), "releases.txt"))
			break
		}
		gh := &github{api: public.api, client: http.DefaultClient, token: cfg.token, limit: 5 * time.Minute}
		var n int
		n, err = upload(gh, cfg.repo, *adds, func(done, total int) { set("run", fmt.Sprintf("%d/%d", done, total)) })
		arg = fmt.Sprint(n)
		if err == nil {
			err = os.WriteFile(filepath.Join(filepath.Dir(*conf), "sent.txt"), []byte(arg+"\n"), 0o644) // its date is what counts
		}
		if err == nil {
			// the notes are safe: trouble with the models is no failure of the whole
			last := -1
			got, merr := models(gh, cfg.repo, *adds, func(percent int) {
				if percent != last {
					last = percent
					set("models", fmt.Sprint(percent))
				}
			})
			if merr != nil {
				log(merr)
				arg += " " + codeOf(merr)
			} else if got > 0 {
				arg += " new"
			}
		}
	case "get":
		arg = *version
		err = u.get(public, cfg.app, *version, set)
	case "install":
		arg, err = u.install()
	case "undo":
		err = u.undo()
		arg = u.installed()
	case "erase":
		err = u.erase()
	default:
		err = fail("release", "unknown verb %q", verb)
	}
	if err != nil {
		log(err)
		set("fail", codeOf(err))
		os.Exit(1)
	}
	set("ok", arg)
}
