package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"os"
	"path"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"syscall"
)

const (
	maxZip      = 200 << 20
	versionFile = "inkapp/version.txt"
)

// updater installs a release over the apps in adds (.adds on the Kobo).
//
//	.inkapp-update/new/    the release, complete once .inkapp-update/ready exists
//	.inkapp-update/old/    the files it replaced: "previous version"
//
// Each file is replaced by a rename, and the version file goes last. If the
// Kobo stops halfway, the next sync finds "ready" and finishes the job.
// Nothing under a data/ folder is ever written.
type updater struct{ adds string }

func (u *updater) path(parts ...string) string {
	return filepath.Join(append([]string{u.adds}, parts...)...)
}
func (u *updater) stage(parts ...string) string {
	return u.path(append([]string{".inkapp-update"}, parts...)...)
}

func (u *updater) installed() string {
	text, _ := os.ReadFile(u.path(versionFile))
	return strings.TrimSpace(string(text))
}

var releaseTag = regexp.MustCompile(`^v(\d+)\.(\d+)\.(\d+)$`)

func newer(a, b string) bool {
	x, y := releaseTag.FindStringSubmatch(a), releaseTag.FindStringSubmatch(b)
	for i := 1; i <= 3; i++ {
		m, _ := strconv.Atoi(x[i])
		n, _ := strconv.Atoi(y[i])
		if m != n {
			return m > n
		}
	}
	return false
}

// update returns what happened (a code for the screen) and the version.
func (u *updater) update(g *github, repo, skip string, set func(code, arg string)) (string, string, error) {
	if ready, err := os.ReadFile(u.stage("ready")); err == nil { // stopped halfway last time
		set("install", "")
		if err := u.apply(); err != nil {
			return "", "", err
		}
		return "ok", strings.TrimSpace(string(ready)), nil
	}
	set("check", "")
	var rel struct {
		Tag    string `json:"tag_name"`
		Assets []struct {
			Name   string `json:"name"`
			URL    string `json:"browser_download_url"`
			Digest string `json:"digest"`
		} `json:"assets"`
	}
	if err := g.call("GET", "/repos/"+repo+"/releases/latest", nil, &rel); err != nil {
		var api *apiError
		if errors.As(err, &api) && api.status == 404 {
			return "none", "", nil // nothing published yet
		}
		return "", "", err
	}
	have := u.installed()
	switch {
	case !releaseTag.MatchString(rel.Tag):
		return "", "", fail("release", "unexpected version %q", rel.Tag)
	case !releaseTag.MatchString(have):
		return "dev", have, nil // built by hand: never replaced behind its owner's back
	case !newer(rel.Tag, have):
		return "same", have, nil
	case rel.Tag == skip:
		return "skipped", rel.Tag, nil
	}
	for _, a := range rel.Assets {
		if a.Name != "inkapp-"+rel.Tag+".zip" {
			continue
		}
		want, ok := strings.CutPrefix(a.Digest, "sha256:")
		if !ok {
			return "", "", fail("release", "%s has no check sum", a.Name)
		}
		archive, err := u.download(g.client, a.URL, want, func(pct int) { set("get", strconv.Itoa(pct)) })
		if err != nil {
			return "", "", err
		}
		set("install", "")
		if err := u.unpack(archive, rel.Tag); err != nil {
			return "", "", err
		}
		if err := u.apply(); err != nil {
			return "", "", err
		}
		return "ok", rel.Tag, nil
	}
	return "", "", fail("release", "%s has no Kobo package", rel.Tag)
}

// download keeps the archive in memory (about 70 MB; the Kobo has 680 MB free).
func (u *updater) download(client *http.Client, url, want string, progress func(pct int)) ([]byte, error) {
	resp, err := client.Get(url)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 {
		return nil, fmt.Errorf("download: HTTP %d", resp.StatusCode)
	}
	if resp.ContentLength > maxZip {
		return nil, fail("release", "package too large")
	}
	var buf bytes.Buffer
	if resp.ContentLength > 0 {
		buf.Grow(int(resp.ContentLength) + bytes.MinRead)
	}
	last := -1
	for {
		n, err := io.CopyN(&buf, resp.Body, 256<<10)
		if resp.ContentLength > 0 {
			if pct := int(int64(buf.Len()) * 100 / resp.ContentLength); pct/10 != last/10 || last < 0 {
				last = pct
				progress(pct)
			}
		}
		if buf.Len() > maxZip {
			return nil, fail("release", "package too large")
		}
		if err == io.EOF {
			break
		}
		if err != nil {
			return nil, fmt.Errorf("download stopped after %d bytes: %w", buf.Len()+int(n), err)
		}
	}
	sum := sha256.Sum256(buf.Bytes())
	if hex.EncodeToString(sum[:]) != want {
		return nil, fail("release", "wrong check sum")
	}
	return buf.Bytes(), nil
}

// target checks a path of the archive: "" if Sync must not write it.
func target(name string) string {
	rel, ok := strings.CutPrefix(name, ".adds/")
	if !ok || path.Clean(rel) != rel || strings.Contains(rel, "\\") || !fs.ValidPath(rel) {
		return ""
	}
	if !strings.HasPrefix(rel, "mathlab/") && !strings.HasPrefix(rel, "inkapp/") {
		return ""
	}
	for _, part := range strings.Split(rel, "/") {
		if part == "data" {
			return ""
		}
	}
	return rel
}

func (u *updater) unpack(archive []byte, version string) error {
	zr, err := zip.NewReader(bytes.NewReader(archive), int64(len(archive)))
	if err != nil {
		return fail("release", "%w", err)
	}
	if err := os.RemoveAll(u.stage("new")); err != nil {
		return err
	}
	for _, f := range zr.File {
		if f.FileInfo().IsDir() {
			continue
		}
		rel := target(f.Name)
		if rel == "" {
			return fail("release", "unexpected file %q", f.Name)
		}
		r, err := f.Open()
		if err != nil {
			return fail("release", "%w", err)
		}
		text, err := io.ReadAll(io.LimitReader(r, maxZip))
		r.Close()
		if err != nil {
			return fail("release", "%s: %w", f.Name, err)
		}
		if err := writeFile(u.stage("new", rel), text); err != nil {
			return err
		}
	}
	got, _ := os.ReadFile(u.stage("new", versionFile))
	if strings.TrimSpace(string(got)) != version {
		return fail("release", "the package says version %q, not %q", got, version)
	}
	// the files it will replace are the "previous version" from now on
	if err := os.RemoveAll(u.stage("old")); err != nil {
		return err
	}
	syscall.Sync()
	return writeFile(u.stage("ready"), []byte(version+"\n"))
}

func (u *updater) apply() error {
	files, err := listFiles(u.stage("new"))
	if err != nil {
		return err
	}
	for _, rel := range files {
		from, to, old := u.stage("new", rel), u.path(rel), u.stage("old", rel)
		next, err := os.ReadFile(from)
		if err != nil {
			return err
		}
		now, err := os.ReadFile(to)
		exists := err == nil
		// apps.txt is a list its owner may have changed
		if exists && (rel == "inkapp/apps.txt" || bytes.Equal(now, next)) {
			if err := os.Remove(from); err != nil {
				return err
			}
			continue
		}
		if exists {
			if err := writeFile(old, now); err != nil {
				return err
			}
		}
		if err := os.MkdirAll(filepath.Dir(to), 0o755); err != nil {
			return err
		}
		if err := os.Rename(from, to); err != nil {
			return err
		}
	}
	syscall.Sync()
	if err := os.Remove(u.stage("ready")); err != nil {
		return err
	}
	return os.RemoveAll(u.stage("new"))
}

// undo puts the replaced files back. Files the update added stay: nothing
// refers to them any more.
func (u *updater) undo() error {
	if _, err := os.Stat(u.stage("ready")); err == nil {
		if err := u.apply(); err != nil { // finish first, so that "old" is complete
			return err
		}
	}
	files, err := listFiles(u.stage("old"))
	if err != nil {
		return err
	}
	if len(files) == 0 {
		return fail("release", "no previous version")
	}
	for _, rel := range files {
		if err := os.Rename(u.stage("old", rel), u.path(rel)); err != nil {
			return err
		}
	}
	syscall.Sync()
	return os.RemoveAll(u.stage("old"))
}

// listFiles returns paths relative to root, the version file last.
func listFiles(root string) ([]string, error) {
	var files []string
	err := filepath.WalkDir(root, func(p string, d fs.DirEntry, err error) error {
		if err != nil {
			if errors.Is(err, fs.ErrNotExist) {
				return nil
			}
			return err
		}
		if !d.IsDir() && !strings.HasSuffix(p, ".tmp") {
			rel, err := filepath.Rel(root, p)
			if err != nil {
				return err
			}
			files = append(files, filepath.ToSlash(rel))
		}
		return nil
	})
	sort.Slice(files, func(i, j int) bool {
		if (files[i] == versionFile) != (files[j] == versionFile) {
			return files[j] == versionFile
		}
		return files[i] < files[j]
	})
	return files, err
}

// writeFile is atomic: temporary file, fsync, rename.
func writeFile(name string, text []byte) error {
	if err := os.MkdirAll(filepath.Dir(name), 0o755); err != nil {
		return err
	}
	f, err := os.Create(name + ".tmp")
	if err != nil {
		return err
	}
	_, err = f.Write(text)
	if err == nil {
		err = f.Sync()
	}
	if cerr := f.Close(); err == nil {
		err = cerr
	}
	if err != nil {
		return err
	}
	return os.Rename(name+".tmp", name)
}
