package main

import (
	"errors"
	"fmt"
	"regexp"
	"sort"
	"strings"
)

type release struct {
	Tag    string `json:"tag_name"`
	Date   string `json:"published_at"`
	Notes  string `json:"body"`
	Draft  bool   `json:"draft"`
	Pre    bool   `json:"prerelease"`
	Assets []struct {
		Name   string `json:"name"`
		Size   int64  `json:"size"`
		URL    string `json:"browser_download_url"`
		Digest string `json:"digest"`
	} `json:"assets"`
}

// pack is the Kobo package of a release.
type pack struct {
	version, url, sha256 string
	size                 int64
}

func (r *release) pack() (pack, error) {
	if !releaseTag.MatchString(r.Tag) || r.Draft || r.Pre {
		return pack{}, fail("release", "%q is not a version", r.Tag)
	}
	for _, a := range r.Assets {
		if a.Name != "inkapp-"+r.Tag+".zip" {
			continue
		}
		sum, ok := strings.CutPrefix(a.Digest, "sha256:")
		if !ok || len(sum) != 64 || a.Size <= 0 || a.Size > maxZip {
			return pack{}, fail("release", "%s: no check sum, or a wrong size", a.Name)
		}
		return pack{r.Tag, a.URL, sum, a.Size}, nil
	}
	return pack{}, fail("release", "%s has no Kobo package", r.Tag)
}

// find asks GitHub for one version, or fails with "release" if it is not there.
func find(g *github, repo, version string) (pack, error) {
	if !releaseTag.MatchString(version) {
		return pack{}, fail("release", "%q is not a version", version)
	}
	var r release
	err := g.call("GET", "/repos/"+repo+"/releases/tags/"+version, nil, &r)
	var api *apiError
	if errors.As(err, &api) && api.status == 404 {
		return pack{}, fail("release", "%s is not published any more", version)
	}
	if err != nil {
		return pack{}, err
	}
	return r.pack()
}

const maxListed = 6

// check writes the published versions, newest first, for the screen:
//
//	= v0.2.0 2026-12-25 81100352
//	* a line of what is new
//	en the same, in English only
//	fr the same, in French only
func check(g *github, repo, path string) error {
	var all []release
	if err := g.call("GET", "/repos/"+repo+"/releases?per_page=30", nil, &all); err != nil {
		return err
	}
	sort.SliceStable(all, func(i, j int) bool {
		return releaseTag.MatchString(all[i].Tag) && (!releaseTag.MatchString(all[j].Tag) || newer(all[i].Tag, all[j].Tag))
	})
	var b strings.Builder
	n := 0
	for _, r := range all {
		p, err := r.pack()
		if err != nil || n == maxListed {
			continue
		}
		n++
		fmt.Fprintf(&b, "= %s %.10s %d\n", p.version, r.Date+"-         ", p.size)
		for _, line := range notes(r.Notes) {
			b.WriteString(line + "\n")
		}
	}
	return writeFile(path, []byte(b.String()))
}

var (
	credit = regexp.MustCompile(` by @\S+ in https?://\S+$`)
	link   = regexp.MustCompile(`\[([^\]]*)\]\([^)]*\)`)
)

// notes turns the Markdown of a release into short lines of text. Under a
// heading "English" or "Français" (releases/*.md), they are for that language.
func notes(body string) []string {
	var out []string
	lang, n := "*", 0
	for _, line := range strings.Split(body, "\n") {
		line = strings.TrimSpace(line)
		if heading, ok := strings.CutPrefix(line, "#"); ok {
			lang, n = "*", 0
			switch strings.TrimSpace(strings.TrimLeft(heading, "#")) {
			case "English":
				lang = "en"
			case "Français":
				lang = "fr"
			}
		}
		if line == "" || strings.HasPrefix(line, "#") || strings.HasPrefix(line, "**Full Changelog") || strings.HasPrefix(line, "<!--") || strings.Contains(line, "made their first contribution") {
			continue
		}
		line = credit.ReplaceAllString(line, "")
		line = link.ReplaceAllString(line, "$1")
		line = strings.NewReplacer("**", "", "`", "").Replace(line)
		line = strings.TrimSpace(strings.TrimLeft(line, "*-= "))
		if line != "" && n < 12 {
			out = append(out, lang+" "+line)
			n++
		}
	}
	return out
}
