package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func put(t *testing.T, root, name, text string) {
	t.Helper()
	if err := writeFile(filepath.Join(root, name), []byte(text)); err != nil {
		t.Fatal(err)
	}
}

func want(t *testing.T, root, name, text string) {
	t.Helper()
	got, err := os.ReadFile(filepath.Join(root, name))
	if err != nil || string(got) != text {
		t.Fatalf("%s = %q (%v), want %q", name, got, err, text)
	}
}

// fakeGitHub holds one repository in memory.
type fakeGitHub struct {
	private bool
	files   map[string]string // path -> blob sha
	blobs   map[string]string
	pending []treeEntry
	commits int
	release string // JSON of releases/latest, "" = none
	zip     []byte
}

func (f *fakeGitHub) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	reply := func(v any) { json.NewEncoder(w).Encode(v) }
	sha := func(s string) map[string]any { return map[string]any{"sha": s} }
	p := strings.TrimPrefix(r.URL.Path, "/repos/me/data")
	switch {
	case r.URL.Path == "/zip":
		w.Write(f.zip)
	case r.URL.Path == "/repos/me/app/releases/latest":
		if f.release == "" {
			http.Error(w, "", 404)
			return
		}
		fmt.Fprint(w, f.release)
	case r.Header.Get("Authorization") != "Bearer good":
		http.Error(w, "", 401)
	case p == "":
		reply(map[string]any{"private": f.private, "default_branch": "main"})
	case p == "/git/ref/heads/main":
		reply(map[string]any{"object": sha("c0")})
	case p == "/git/commits/c0":
		reply(map[string]any{"tree": sha("t0")})
	case p == "/git/trees/t0":
		var list []treeEntry
		for path, s := range f.files {
			list = append(list, treeEntry{path, "100644", "blob", s})
		}
		reply(map[string]any{"tree": list})
	case p == "/git/blobs":
		var in struct{ Content string }
		json.NewDecoder(r.Body).Decode(&in)
		text, _ := base64.StdEncoding.DecodeString(in.Content)
		f.blobs[blobSHA(text)] = string(text)
		reply(sha(blobSHA(text)))
	case p == "/git/trees":
		var in struct{ Tree []treeEntry }
		json.NewDecoder(r.Body).Decode(&in)
		f.pending = in.Tree
		reply(sha("t1"))
	case p == "/git/commits":
		reply(sha("c1"))
	case p == "/git/refs/heads/main" && r.Method == "PATCH":
		for _, e := range f.pending {
			f.files[e.Path] = e.SHA
		}
		f.commits++
		reply(sha("c1"))
	default:
		http.Error(w, r.URL.Path, 500)
	}
}

func start(t *testing.T) (*fakeGitHub, *github, string) {
	f := &fakeGitHub{private: true, files: map[string]string{}, blobs: map[string]string{}}
	srv := httptest.NewServer(f)
	t.Cleanup(srv.Close)
	return f, &github{api: srv.URL, client: srv.Client(), token: "good"}, t.TempDir()
}

func TestUpload(t *testing.T) {
	f, g, adds := start(t)
	put(t, adds, "mathlab/data/ink/ideas/slope/2.ink", "MBINK4\n\x00\xff")
	put(t, adds, "mathlab/data/attempts.log", "one\n")
	put(t, adds, "mathlab/data/mathlab.log", "first\n"+strings.Repeat("x", maxLog)+"\nlast\n")
	put(t, adds, "mathlab/data/progress.txt.bak", "no")
	put(t, adds, "mathlab/data/sessions/1/session.rec", "no")
	put(t, adds, "inkapp/sync/data/config.txt", "token=secret")
	put(t, adds, "inkapp-trace/trace.log", "book titles")
	none := func(int, int) {}
	n, err := upload(g, "me/data", adds, none)
	if err != nil || n != 3 {
		t.Fatalf("first upload: %d, %v", n, err)
	}
	if got := f.blobs[f.files["mathlab/ink/ideas/slope/2.ink"]]; got != "MBINK4\n\x00\xff" {
		t.Fatalf("ink sent as %q", got)
	}
	if got := f.blobs[f.files["mathlab/mathlab.log"]]; got != "last\n" {
		t.Fatalf("long log: %d bytes sent", len(got))
	}
	for _, text := range f.blobs {
		if strings.Contains(text, "secret") || strings.Contains(text, "book") || text == "no" {
			t.Fatalf("sent %q", text)
		}
	}
	if n, err = upload(g, "me/data", adds, none); err != nil || n != 0 || f.commits != 1 {
		t.Fatalf("nothing changed: %d, %v, %d commits", n, err, f.commits)
	}
	put(t, adds, "mathlab/data/attempts.log", "one\ntwo\n")
	if n, err = upload(g, "me/data", adds, none); err != nil || n != 1 {
		t.Fatalf("one change: %d, %v", n, err)
	}
}

func TestUploadRefusals(t *testing.T) {
	f, g, adds := start(t)
	put(t, adds, "mathlab/data/attempts.log", "one\n")
	none := func(int, int) {}
	if _, err := upload(g, "", adds, none); codeOf(err) != "setup" {
		t.Fatal(err)
	}
	f.private = false
	if _, err := upload(g, "me/data", adds, none); codeOf(err) != "public" || len(f.blobs) != 0 {
		t.Fatal("sent to a public repository")
	}
	g.token = "bad"
	if _, err := upload(g, "me/data", adds, none); codeOf(err) != "token" {
		t.Fatal(err)
	}
}

func (f *fakeGitHub) publish(api, tag string, files map[string]string) {
	var buf bytes.Buffer
	zw := zip.NewWriter(&buf)
	for name, text := range files {
		w, _ := zw.Create(name)
		w.Write([]byte(text))
	}
	zw.Close()
	f.zip = buf.Bytes()
	f.release = fmt.Sprintf(`{"tag_name":%q,"assets":[{"name":"inkapp-%s.zip","browser_download_url":"%s/zip","digest":"sha256:%x"}]}`,
		tag, tag, api, sha256.Sum256(f.zip))
}

func TestUpdate(t *testing.T) {
	f, g, adds := start(t)
	u := &updater{adds}
	set := func(string, string) {}
	check := func(skip, code, version string) {
		t.Helper()
		c, v, err := u.update(g, "me/app", skip, set)
		if err != nil || c != code || v != version {
			t.Fatalf("got %s %s (%v), want %s %s", c, v, err, code, version)
		}
	}
	put(t, adds, "inkapp/version.txt", "v0.9.0\n")
	put(t, adds, "inkapp/apps.txt", "mine")
	put(t, adds, "mathlab/mathlab-bin", "old")
	put(t, adds, "mathlab/data/progress.txt", "mine")
	check("", "none", "")
	files := map[string]string{
		".adds/inkapp/version.txt": "v0.10.0\n", ".adds/inkapp/apps.txt": "theirs",
		".adds/mathlab/mathlab-bin": "new", ".adds/mathlab/content/a.lesson": "added",
	}
	f.publish(g.api, "v0.10.0", files)
	check("v0.10.0", "skipped", "v0.10.0")
	check("", "ok", "v0.10.0")
	want(t, adds, "mathlab/mathlab-bin", "new")
	want(t, adds, "mathlab/content/a.lesson", "added")
	want(t, adds, "inkapp/apps.txt", "mine")
	want(t, adds, "mathlab/data/progress.txt", "mine")
	check("", "same", "v0.10.0")
	if err := u.undo(); err != nil {
		t.Fatal(err)
	}
	want(t, adds, "mathlab/mathlab-bin", "old")
	want(t, adds, "inkapp/version.txt", "v0.9.0\n")
	if err := u.undo(); err == nil {
		t.Fatal("went back twice")
	}
	// stopped halfway: the next sync finishes, and going back still works
	if err := u.unpack(f.zip, "v0.10.0"); err != nil {
		t.Fatal(err)
	}
	put(t, adds, ".inkapp-update/old/mathlab/mathlab-bin", "old")
	os.Rename(u.stage("new/mathlab/mathlab-bin"), u.path("mathlab/mathlab-bin"))
	check("", "ok", "v0.10.0")
	want(t, adds, "inkapp/version.txt", "v0.10.0\n")
	if err := u.undo(); err != nil {
		t.Fatal(err)
	}
	want(t, adds, "mathlab/mathlab-bin", "old")
	put(t, adds, "inkapp/version.txt", "f7309e1\n")
	check("", "dev", "f7309e1")
}

func TestBadReleases(t *testing.T) {
	f, g, adds := start(t)
	u := &updater{adds}
	put(t, adds, "inkapp/version.txt", "v0.1.0\n")
	set := func(string, string) {}
	for _, name := range []string{".adds/../x", ".adds/mathlab/data/progress.txt", ".adds/nm/config", "x", ".adds/mathlab/../../x"} {
		f.publish(g.api, "v0.2.0", map[string]string{".adds/inkapp/version.txt": "v0.2.0", name: "x"})
		if _, _, err := u.update(g, "me/app", "", set); codeOf(err) != "release" {
			t.Fatalf("%s: %v", name, err)
		}
	}
	f.publish(g.api, "v0.2.0", map[string]string{".adds/inkapp/version.txt": "v0.2.0"})
	f.zip = append(f.zip, 0)
	if _, _, err := u.update(g, "me/app", "", set); codeOf(err) != "release" {
		t.Fatal("accepted a wrong check sum")
	}
	want(t, adds, "inkapp/version.txt", "v0.1.0\n")
}
