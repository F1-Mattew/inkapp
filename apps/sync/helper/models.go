package main

import (
	"context"
	"errors"
	"fmt"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
	"syscall"
	"time"
)

// The models trained on the learner's own hand (tools/personal/README.md): a
// folder of the private repository, copied into the one Math Lab prefers.
const (
	modelsThere = "training/models"
	modelsHere  = "mathlab/models/mine"
	maxModel    = 100 << 20 // as much as GitHub gives of a file
)

var modelName = regexp.MustCompile(`^[a-z][a-z0-9-]*\.(seq|pte)$`)

type modelFile struct {
	Name string `json:"name"`
	Type string `json:"type"`
	SHA  string `json:"sha"`
	Size int64  `json:"size"`
}

// models makes the folder of the Kobo the same as the one of the repository
// and returns how many files came. Without that folder there, nothing changes.
// Files arrive beside the ones in use and take their place together at the
// end; those already there are not asked for again.
func models(g *github, repo, adds string, progress func(percent int)) (int, error) {
	var list []modelFile
	err := g.call("GET", "/repos/"+repo+"/contents/"+modelsThere, nil, &list)
	var api *apiError
	if errors.As(err, &api) && api.status == 404 {
		return 0, nil
	}
	if err != nil {
		return 0, err
	}
	here, next := filepath.Join(adds, modelsHere), filepath.Join(adds, modelsHere+".new")
	wanted, missing, total := map[string]bool{}, []modelFile{}, int64(0)
	for _, f := range list {
		if f.Type != "file" || !modelName.MatchString(f.Name) || f.Size <= 0 || f.Size > maxModel {
			continue
		}
		wanted[f.Name] = true
		if !holds(filepath.Join(here, f.Name), f) {
			missing = append(missing, f)
			total += f.Size
		}
	}
	var disk syscall.Statfs_t
	if err := syscall.Statfs(adds, &disk); err == nil && int64(disk.Bavail)*int64(disk.Bsize) < total+maxFile {
		return 0, fail("space", "%d MB of models", total>>20)
	}
	done := int64(0)
	for _, f := range missing {
		if !holds(filepath.Join(next, f.Name), f) {
			text, err := g.blob(repo, f, func(n int64) { progress(int((done + n) * 100 / total)) })
			if err != nil {
				return 0, err
			}
			if err := writeFile(filepath.Join(next, f.Name), text); err != nil {
				return 0, err
			}
		}
		done += f.Size
	}
	for _, f := range missing {
		if err := os.MkdirAll(here, 0o755); err != nil {
			return 0, err
		}
		if err := os.Rename(filepath.Join(next, f.Name), filepath.Join(here, f.Name)); err != nil {
			return 0, err
		}
	}
	// a model that left the repository leaves the Kobo: the general one is back
	entries, _ := os.ReadDir(here)
	for _, e := range entries {
		if !wanted[e.Name()] {
			if err := os.RemoveAll(filepath.Join(here, e.Name())); err != nil {
				return 0, err
			}
		}
	}
	syscall.Sync()
	return len(missing), os.RemoveAll(next)
}

// holds tells whether a file is the one of the repository.
func holds(path string, f modelFile) bool {
	info, err := os.Stat(path)
	if err != nil || info.Size() != f.Size {
		return false
	}
	text, err := os.ReadFile(path)
	return err == nil && blobSHA(text) == f.SHA
}

// blob downloads one file, tried again a few times: it only fits in memory,
// so a lost connection starts it over.
func (g *github) blob(repo string, f modelFile, progress func(n int64)) ([]byte, error) {
	for try := 0; ; try++ {
		text, err := g.blobOnce(repo, f, progress)
		if err == nil || codeOf(err) != "net" || try == 3 {
			return text, err
		}
		log(err)
		time.Sleep(pause << try)
	}
}

func (g *github) blobOnce(repo string, f modelFile, progress func(n int64)) ([]byte, error) {
	ctx, cancel := context.WithCancel(context.Background())
	defer cancel()
	watch := time.AfterFunc(stall, cancel)
	defer watch.Stop()
	path := "/repos/" + repo + "/git/blobs/" + f.SHA
	req, err := http.NewRequestWithContext(ctx, "GET", g.api+path, nil)
	if err != nil {
		return nil, err
	}
	req.Header.Set("Accept", "application/vnd.github.raw+json")
	req.Header.Set("User-Agent", "inkapp-sync")
	req.Header.Set("Authorization", "Bearer "+g.token)
	resp, err := g.client.Do(req)
	if err != nil {
		return nil, err
	}
	defer resp.Body.Close()
	if resp.StatusCode != 200 {
		return nil, &apiError{resp.StatusCode, "GET " + path}
	}
	text := make([]byte, f.Size)
	for have := 0; have < len(text); {
		n, err := resp.Body.Read(text[have:min(have+chunk, len(text))])
		if n > 0 {
			watch.Reset(stall)
			have += n
			progress(int64(have))
		}
		if err != nil && have < len(text) {
			if errors.Is(err, io.EOF) {
				err = io.ErrUnexpectedEOF
			}
			return nil, fmt.Errorf("%s stopped at %d of %d bytes: %w", f.Name, have, len(text), err)
		}
	}
	if blobSHA(text) != f.SHA {
		return nil, fmt.Errorf("%s: damaged on the way", f.Name)
	}
	return text, nil
}
