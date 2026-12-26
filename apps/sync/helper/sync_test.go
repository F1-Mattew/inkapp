package main

import (
	"archive/zip"
	"bytes"
	"crypto/sha256"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"math/rand"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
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
	private  bool
	files    map[string]string // path -> blob sha
	blobs    map[string]string
	pending  []treeEntry
	commits  int
	releases []string          // JSON, newest last
	zip      []byte            // of the last one
	cut      int               // bytes sent before the connection breaks, 0 = all of them
	ranges   []string          // Range headers received
	models   map[string]string // name -> content, nil = no such folder
	asked    int               // blobs downloaded
}

func (f *fakeGitHub) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	reply := func(v any) { json.NewEncoder(w).Encode(v) }
	sha := func(s string) map[string]any { return map[string]any{"sha": s} }
	p := strings.TrimPrefix(r.URL.Path, "/repos/me/data")
	switch {
	case r.URL.Path == "/zip":
		f.ranges = append(f.ranges, r.Header.Get("Range"))
		if f.cut > 0 {
			w = &cutWriter{w, f.cut}
		}
		http.ServeContent(w, r, "", time.Time{}, bytes.NewReader(f.zip))
	case r.URL.Path == "/repos/me/app/releases":
		fmt.Fprintf(w, "[%s]", strings.Join(f.releases, ","))
	case strings.HasPrefix(r.URL.Path, "/repos/me/app/releases/tags/"):
		tag := fmt.Sprintf("%q", strings.TrimPrefix(r.URL.Path, "/repos/me/app/releases/tags/"))
		for i := len(f.releases) - 1; i >= 0; i-- {
			if strings.Contains(f.releases[i], tag) {
				fmt.Fprint(w, f.releases[i])
				return
			}
		}
		http.Error(w, "", 404)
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
	case p == "/contents/training/models":
		if f.models == nil {
			http.Error(w, "", 404)
			return
		}
		list := []modelFile{{"old", "dir", "x", 0}}
		for name, text := range f.models {
			list = append(list, modelFile{name, "file", blobSHA([]byte(text)), int64(len(text))})
		}
		reply(list)
	case strings.HasPrefix(p, "/git/blobs/"):
		f.asked++
		if f.cut > 0 {
			w = &cutWriter{w, f.cut}
			f.cut = 0
		}
		for _, text := range f.models {
			if blobSHA([]byte(text)) == strings.TrimPrefix(p, "/git/blobs/") {
				w.Write([]byte(text))
			}
		}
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

// cutWriter breaks the connection after some bytes, as Wi-Fi does.
type cutWriter struct {
	http.ResponseWriter
	left int
}

func (c *cutWriter) Write(p []byte) (int, error) {
	if len(p) > c.left {
		c.ResponseWriter.Write(p[:c.left])
		c.ResponseWriter.(http.Flusher).Flush()
		panic(http.ErrAbortHandler)
	}
	c.left -= len(p)
	return c.ResponseWriter.Write(p)
}

func start(t *testing.T) (*fakeGitHub, *github, string) {
	f := &fakeGitHub{private: true, files: map[string]string{}, blobs: map[string]string{}}
	srv := httptest.NewServer(f)
	t.Cleanup(srv.Close)
	return f, &github{api: srv.URL, client: srv.Client(), token: "good", limit: time.Minute}, t.TempDir()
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

func TestModels(t *testing.T) {
	pause = time.Millisecond
	f, g, adds := start(t)
	get := func(count int) {
		t.Helper()
		f.asked = 0
		if n, err := models(g, "me/data", adds, func(int) {}); err != nil || n != count {
			t.Fatalf("%d models (%v), want %d", n, err, count)
		}
	}
	put(t, adds, "mathlab/models/math.seq", "general")
	put(t, adds, "mathlab/models/mine/math.seq", "copied by hand")
	get(0) // no such folder in the repository: nothing is touched
	want(t, adds, "mathlab/models/mine/math.seq", "copied by hand")

	f.models = map[string]string{"math.seq": "mine 1", "line-fr.pte": strings.Repeat("x", 5000), "README.md": "no", "..seq": "no"}
	f.cut = 1000 // a lost connection
	get(2)
	want(t, adds, "mathlab/models/mine/math.seq", "mine 1")
	want(t, adds, "mathlab/models/mine/line-fr.pte", f.models["line-fr.pte"])
	want(t, adds, "mathlab/models/math.seq", "general")
	entries, _ := os.ReadDir(filepath.Join(adds, "mathlab/models/mine"))
	if len(entries) != 2 {
		t.Fatalf("%v", entries)
	}
	get(0)
	if f.asked != 0 {
		t.Fatal("downloaded again")
	}

	// stopped by a cable after one file: only the other one is still to come
	f.models["math.seq"], f.models["math.pte"] = "mine 2", "program 2"
	put(t, adds, "mathlab/models/mine.new/math.seq", "mine 2")
	want(t, adds, "mathlab/models/mine/math.seq", "mine 1")
	get(2)
	if f.asked != 1 {
		t.Fatalf("%d downloads", f.asked)
	}
	want(t, adds, "mathlab/models/mine/math.seq", "mine 2")

	// taken out of the repository: back to the general model
	delete(f.models, "math.seq")
	get(0)
	if _, err := os.Stat(filepath.Join(adds, "mathlab/models/mine/math.seq")); err == nil {
		t.Fatal("kept a model that is gone")
	}
	g.token = "bad"
	if _, err := models(g, "me/data", adds, func(int) {}); err == nil {
		t.Fatal("no key, no models")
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
	f.releases = append(f.releases, fmt.Sprintf(`{"tag_name":%q,"published_at":"2026-12-26T10:00:00Z","body":"## What's Changed\n* Faster **pen** by @me in https://github.com/me/app/pull/9\n\n**Full Changelog**: x","assets":[{"name":"inkapp-%s.zip","size":%d,"browser_download_url":"%s/zip","digest":"sha256:%x"}]}`,
		tag, tag, len(f.zip), api, sha256.Sum256(f.zip)))
}

func quiet(string, string) {}

func TestCheck(t *testing.T) {
	f, g, dir := start(t)
	file := filepath.Join(dir, "releases.txt")
	if err := check(g, "me/app", file); err != nil {
		t.Fatal(err)
	}
	want(t, dir, "releases.txt", "")
	for _, tag := range []string{"v0.10.0", "v0.9.0", "baseline"} {
		f.publish(g.api, tag, nil)
	}
	if err := check(g, "me/app", file); err != nil {
		t.Fatal(err)
	}
	want(t, dir, "releases.txt", "= v0.10.0 2026-12-26 22\n* Faster pen\n= v0.9.0 2026-12-26 22\n* Faster pen\n")
	got := strings.Join(notes("## English\n- One\n## Français\n- Un\n"), "|")
	if got != "en One|fr Un" {
		t.Fatal(got)
	}
}

func newUpdater(adds string) *updater {
	return &updater{adds: adds, skip: filepath.Join(adds, "skip.txt")}
}

func TestUpdate(t *testing.T) {
	f, g, adds := start(t)
	u := newUpdater(adds)
	get := func(version, code string) {
		t.Helper()
		err := u.get(g, "me/app", version, quiet)
		if (err == nil) != (code == "") || err != nil && codeOf(err) != code {
			t.Fatalf("get %s: %v, want %q", version, err, code)
		}
	}
	install := func(version string) {
		t.Helper()
		if got, err := u.install(); err != nil || got != version {
			t.Fatalf("installed %q (%v), want %s", got, err, version)
		}
	}
	put(t, adds, "inkapp/version.txt", "f7309e1\n") // even over a version built by hand: it was asked for
	put(t, adds, "inkapp/apps.txt", "mine")
	put(t, adds, "mathlab/mathlab-bin", "old")
	put(t, adds, "mathlab/data/progress.txt", "mine")
	if _, err := u.install(); codeOf(err) != "release" {
		t.Fatal(err)
	}
	get("v0.10.0", "release")
	f.publish(g.api, "v0.10.0", map[string]string{
		".adds/inkapp/version.txt": "v0.10.0\n", ".adds/inkapp/apps.txt": "theirs",
		".adds/mathlab/mathlab-bin": "new", ".adds/mathlab/content/a.lesson": "added",
	})
	get("v0.10.0", "")
	want(t, adds, "mathlab/mathlab-bin", "old") // downloading changes nothing
	get("v0.10.0", "")
	if len(f.ranges) != 1 {
		t.Fatal("downloaded twice")
	}
	install("v0.10.0")
	want(t, adds, "mathlab/mathlab-bin", "new")
	want(t, adds, "mathlab/content/a.lesson", "added")
	want(t, adds, "inkapp/apps.txt", "mine")
	want(t, adds, "mathlab/data/progress.txt", "mine")
	want(t, adds, ".inkapp-update/trial-mathlab", "")
	if err := u.undo(); err != nil {
		t.Fatal(err)
	}
	want(t, adds, "mathlab/mathlab-bin", "old")
	want(t, adds, "inkapp/version.txt", "f7309e1\n")
	if _, err := os.Stat(u.stage("trial-mathlab")); err == nil {
		t.Fatal("still on trial after going back")
	}
	if err := u.undo(); err == nil {
		t.Fatal("went back twice")
	}

	// stopped halfway: finished later, and going back still works
	get("v0.10.0", "")
	put(t, adds, ".inkapp-update/ready", "v0.10.0\n")
	put(t, adds, ".inkapp-update/old/mathlab/mathlab-bin", "old")
	os.Rename(u.stage("new/mathlab/mathlab-bin"), u.path("mathlab/mathlab-bin"))
	get("v0.10.0", "release")
	if err := u.erase(); err == nil {
		t.Fatal("erased an installation under way")
	}
	install("v0.10.0")
	want(t, adds, "inkapp/version.txt", "v0.10.0\n")

	// an older version, on purpose; the first Sync would have updated again
	f.publish(g.api, "v0.9.0", map[string]string{".adds/inkapp/version.txt": "v0.9.0\n", ".adds/mathlab/mathlab-bin": "older"})
	get("v0.9.0", "")
	install("v0.9.0")
	want(t, adds, "mathlab/mathlab-bin", "older")
	want(t, adds, "skip.txt", "v0.10.0\n")
	if err := u.undo(); err != nil {
		t.Fatal(err)
	}
	want(t, adds, "mathlab/mathlab-bin", "new")

	// a file damaged while it waited
	get("v0.9.0", "")
	put(t, adds, ".inkapp-update/new/mathlab/mathlab-bin", "oldes")
	if _, err := u.install(); codeOf(err) != "damaged" {
		t.Fatal(err)
	}
	want(t, adds, "mathlab/mathlab-bin", "new")
	if _, err := u.install(); codeOf(err) != "release" {
		t.Fatal("kept a damaged download")
	}
}

func TestResume(t *testing.T) {
	pause = time.Millisecond
	f, g, adds := start(t)
	u := newUpdater(adds)
	big := make([]byte, 3*chunk+chunk/2)
	rand.New(rand.NewSource(1)).Read(big)
	f.publish(g.api, "v0.2.0", map[string]string{".adds/inkapp/version.txt": "v0.2.0", ".adds/mathlab/big": string(big)})
	f.cut = chunk + chunk/4
	var seen []string
	if err := u.get(g, "me/app", "v0.2.0", func(code, arg string) { seen = append(seen, code) }); err != nil {
		t.Fatal(err)
	}
	if len(f.ranges) != 3 || f.ranges[0] != "" || f.ranges[1] != fmt.Sprintf("bytes=%d-", f.cut) || !strings.Contains(strings.Join(seen, " "), "again") {
		t.Fatalf("ranges %q, states %q", f.ranges, seen)
	}
	want(t, adds, ".inkapp-update/new/mathlab/big", string(big))

	// stopped by the learner or a cable, the end written badly: noticed, and downloaded again
	if err := u.erase(); err != nil {
		t.Fatal(err)
	}
	r := release{}
	json.Unmarshal([]byte(f.releases[0]), &r)
	p, _ := r.pack()
	if err := u.prepare(p); err != nil {
		t.Fatal(err)
	}
	put(t, adds, ".inkapp-update/part/zip", string(make([]byte, chunk)))
	f.cut, f.ranges = 0, nil
	if err := u.get(g, "me/app", "v0.2.0", quiet); err != nil {
		t.Fatal(err)
	}
	if len(f.ranges) != 2 || f.ranges[0] == "" || f.ranges[1] != "" {
		t.Fatalf("ranges %q", f.ranges)
	}

	// no network at all: gives up, and keeps what is there
	patience = 5 * time.Millisecond
	u.erase()
	u.prepare(p)
	put(t, adds, ".inkapp-update/part/zip", string(f.zip[:chunk]))
	dead := &github{api: "http://127.0.0.1:1", client: http.DefaultClient, limit: time.Second}
	if err := u.get(dead, "me/app", "v0.2.0", quiet); codeOf(err) != "net" {
		t.Fatal(err)
	}
	if u.partSize() != chunk {
		t.Fatal("lost the part already downloaded")
	}
}

func TestTooManyQuestions(t *testing.T) {
	srv := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) { http.Error(w, "", 403) }))
	defer srv.Close()
	g := &github{api: srv.URL, client: srv.Client(), limit: time.Second}
	if err := newUpdater(t.TempDir()).get(g, "me/app", "v0.2.0", quiet); codeOf(err) != "limit" {
		t.Fatal(err) // and at once, without asking again and again
	}
}

func TestBadReleases(t *testing.T) {
	f, g, adds := start(t)
	u := newUpdater(adds)
	put(t, adds, "inkapp/version.txt", "v0.1.0\n")
	for _, name := range []string{".adds/../x", ".adds/mathlab/data/progress.txt", ".adds/nm/config", "x", ".adds/mathlab/../../x"} {
		f.publish(g.api, "v0.2.0", map[string]string{".adds/inkapp/version.txt": "v0.2.0", name: "x"})
		if err := u.get(g, "me/app", "v0.2.0", quiet); codeOf(err) != "release" {
			t.Fatalf("%s: %v", name, err)
		}
	}
	f.publish(g.api, "v0.2.0", map[string]string{".adds/inkapp/version.txt": "v0.2.0"})
	f.zip[len(f.zip)-1] ^= 1
	if err := u.get(g, "me/app", "v0.2.0", quiet); codeOf(err) != "release" {
		t.Fatal("accepted a wrong check sum")
	}
	if _, err := u.install(); err == nil {
		t.Fatal("installed a bad download")
	}
	want(t, adds, "inkapp/version.txt", "v0.1.0\n")
}
