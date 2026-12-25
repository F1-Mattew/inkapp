package main

import (
	"bytes"
	"crypto/sha1"
	"encoding/base64"
	"encoding/hex"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"
)

const (
	maxFile = 20 << 20 // larger files are left out
	maxLog  = 1 << 20  // only the end of a longer log is sent
)

// The apps' data folders, in .adds/, and their name in the repository. The
// system trace (.adds/inkapp-trace) is not here on purpose: it names the books
// Nickel opens. Nor is Sync's own data folder, which holds the token.
var sources = []struct{ dir, name string }{
	{"mathlab/data", "mathlab"},
	{"inkapp/data", "inkapp"},
	{"inkapp/chess/data", "chess"},
}

// collect reads every file to send: repository path -> content.
func collect(adds string) (map[string][]byte, error) {
	files := map[string][]byte{}
	for _, s := range sources {
		root := filepath.Join(adds, s.dir)
		err := filepath.WalkDir(root, func(path string, d fs.DirEntry, err error) error {
			if errors.Is(err, fs.ErrNotExist) {
				return nil // an app that is not installed, a file just replaced
			}
			if err != nil {
				return err
			}
			name := d.Name()
			if d.IsDir() {
				if path != root && (name == "sessions" || strings.HasPrefix(name, ".")) {
					return filepath.SkipDir
				}
				return nil
			}
			if !d.Type().IsRegular() || strings.HasPrefix(name, ".") || strings.HasSuffix(name, ".tmp") || strings.HasSuffix(name, ".bak") {
				return nil
			}
			info, err := d.Info()
			if err != nil || info.Size() > maxFile {
				return nil
			}
			text, err := os.ReadFile(path)
			if err != nil {
				return err
			}
			// attempts.log is data, not a log: keep all of it
			if strings.HasSuffix(name, ".log") && name != "attempts.log" && len(text) > maxLog {
				text = text[len(text)-maxLog:]
				if i := bytes.IndexByte(text, '\n'); i >= 0 {
					text = text[i+1:]
				}
			}
			rel, err := filepath.Rel(root, path)
			if err != nil {
				return err
			}
			files[s.name+"/"+filepath.ToSlash(rel)] = text
			return nil
		})
		if err != nil {
			return nil, err
		}
	}
	return files, nil
}

// blobSHA is the name git gives to a content: equal names, nothing to send.
func blobSHA(text []byte) string {
	h := sha1.New()
	fmt.Fprintf(h, "blob %d\x00", len(text))
	h.Write(text)
	return hex.EncodeToString(h.Sum(nil))
}

type treeEntry struct {
	Path string `json:"path"`
	Mode string `json:"mode"`
	Type string `json:"type"`
	SHA  string `json:"sha"`
}

// upload sends what changed as one commit and returns how many files. Files
// that are gone from the Kobo stay in the repository.
func upload(g *github, repo, adds string, progress func(done, total int)) (int, error) {
	if repo == "" || g.token == "" {
		return 0, fail("setup", "repo or token missing in the configuration")
	}
	var info struct {
		Private bool   `json:"private"`
		Branch  string `json:"default_branch"`
	}
	if err := g.call("GET", "/repos/"+repo, nil, &info); err != nil {
		var api *apiError
		if errors.As(err, &api) && (api.status == 401 || api.status == 403 || api.status == 404) {
			return 0, fail("token", "%w", err)
		}
		return 0, err
	}
	if !info.Private {
		return 0, fail("public", "%s is public: nothing sent", repo)
	}
	files, err := collect(adds)
	if err != nil {
		return 0, err
	}
	base := "/repos/" + repo + "/git"
	var ref struct {
		Object struct{ SHA string } `json:"object"`
	}
	if err := g.call("GET", base+"/ref/heads/"+info.Branch, nil, &ref); err != nil {
		return 0, err
	}
	var parent struct {
		Tree struct{ SHA string } `json:"tree"`
	}
	if err := g.call("GET", base+"/commits/"+ref.Object.SHA, nil, &parent); err != nil {
		return 0, err
	}
	var tree struct {
		Tree []treeEntry `json:"tree"`
	}
	if err := g.call("GET", base+"/trees/"+parent.Tree.SHA+"?recursive=1", nil, &tree); err != nil {
		return 0, err
	}
	for _, e := range tree.Tree {
		if text, ok := files[e.Path]; ok && blobSHA(text) == e.SHA {
			delete(files, e.Path)
		}
	}
	if len(files) == 0 {
		return 0, nil
	}
	var changed []treeEntry
	for path, text := range files {
		progress(len(changed), len(files))
		var blob struct{ SHA string }
		in := map[string]string{"content": base64.StdEncoding.EncodeToString(text), "encoding": "base64"}
		if err := g.call("POST", base+"/blobs", in, &blob); err != nil {
			var api *apiError
			if errors.As(err, &api) && (api.status == 403 || api.status == 404) {
				return 0, fail("token", "the token cannot write: %w", err)
			}
			return 0, err
		}
		changed = append(changed, treeEntry{path, "100644", "blob", blob.SHA})
	}
	var made, commit struct{ SHA string }
	if err := g.call("POST", base+"/trees", map[string]any{"base_tree": parent.Tree.SHA, "tree": changed}, &made); err != nil {
		return 0, err
	}
	in := map[string]any{"message": fmt.Sprintf("Kobo: %d file(s)", len(changed)), "tree": made.SHA, "parents": []string{ref.Object.SHA}}
	if err := g.call("POST", base+"/commits", in, &commit); err != nil {
		return 0, err
	}
	var moved any
	if err := g.call("PATCH", base+"/refs/heads/"+info.Branch, map[string]string{"sha": commit.SHA}, &moved); err != nil {
		return 0, err
	}
	return len(changed), nil
}
