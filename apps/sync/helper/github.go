package main

import (
	"bytes"
	"context"
	"encoding/json"
	"fmt"
	"io"
	"net/http"
	"time"
)

// github is the little of GitHub's REST API that Sync needs.
type github struct {
	api    string
	client *http.Client
	token  string
	limit  time.Duration // of one call
}

type apiError struct {
	status int
	path   string
}

func (e *apiError) Error() string { return fmt.Sprintf("%s: HTTP %d", e.path, e.status) }

// call sends in (if any) as JSON and decodes the answer into out.
func (g *github) call(method, path string, in, out any) error {
	var body io.Reader
	if in != nil {
		text, err := json.Marshal(in)
		if err != nil {
			return err
		}
		body = bytes.NewReader(text)
	}
	ctx, cancel := context.WithTimeout(context.Background(), g.limit)
	defer cancel()
	req, err := http.NewRequestWithContext(ctx, method, g.api+path, body)
	if err != nil {
		return err
	}
	req.Header.Set("Accept", "application/vnd.github+json")
	req.Header.Set("User-Agent", "inkapp-sync")
	if g.token != "" {
		req.Header.Set("Authorization", "Bearer "+g.token)
	}
	resp, err := g.client.Do(req)
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode/100 != 2 {
		return &apiError{resp.StatusCode, method + " " + path}
	}
	return json.NewDecoder(resp.Body).Decode(out)
}
