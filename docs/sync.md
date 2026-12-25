# Sync

One button, over Wi-Fi:

- **Kobo → GitHub**: your notes, answers, progress and the apps' logs go to a **private** repository of yours.
- **GitHub → Kobo**: the latest published release of the apps is installed.

Without a key, nothing is sent and the updates still work.

## Set it up

1. Create a private repository on GitHub, with a README so that it has a first commit.
2. Create a [fine-grained token](https://github.com/settings/personal-access-tokens/new): **Only select repositories**, that repository alone, and the permission **Contents: Read and write**. Nothing else.
3. On the Kobo drive, create `.adds/inkapp/sync/data/config.txt`:

   ```
   repo=your-name/your-private-repository
   token=github_pat_...
   ```

4. Add these lines to `.adds/nm/inkapp`, so that the Kobo menu turns Wi-Fi on and then opens Sync:

   ```
   menu_item :main :Sync :nickel_wifi :autoconnect
   chain_success :cmd_spawn :quiet :exec /mnt/onboard/.adds/inkapp/sync/sync.sh
   ```

Anyone who plugs in the Kobo can read the token. That is why it must open one repository only. If the Kobo is lost, delete the token on GitHub.

Sync is also in the inkapp list. From there it cannot turn Wi-Fi on: only Nickel does that, and we leave the Wi-Fi chip to it.

## What is sent

| On the Kobo | In the repository |
|---|---|
| `.adds/mathlab/data/` | `mathlab/`: `ink/` (what you wrote under each card), `attempts.log`, `progress.txt`, `mastery.txt`, `runs/`, settings and logs |
| `.adds/inkapp/chess/data/` | `chess/` |
| `.adds/inkapp/data/` | `inkapp/` |

Only files that changed are sent, in one commit. A file deleted on the Kobo stays in the repository. Of a long log, the last megabyte is sent.

Never sent: the token, recorded sessions, and the system trace (`.adds/inkapp-trace`), which names the books you open. Sync refuses to send anything to a public repository.

To read the notes, turn them into pictures:

```bash
tools/ink2svg.py build/notes path/to/private-repository/mathlab/ink
```

`ideas/slope/2-p1.svg` is page 1 of what was written under card `2` of the lesson `slope`. The ink files keep the pen's points and pressure, so they can also serve as training data later.

## How an update is installed

1. Sync asks GitHub for the latest release and compares it with `.adds/inkapp/version.txt`. Drafts and pre-releases are not seen. A version built by hand (not `vX.Y.Z`) is never replaced.
2. The package is downloaded in memory and compared with the SHA-256 that GitHub gives. This detects a damaged download. It does not protect against someone who controls the GitHub account: the packages are not signed.
3. It is unpacked in `.adds/.inkapp-update/new/`. Only `mathlab/` and `inkapp/` are accepted, and nothing under a `data/` folder.
4. Each file replaces the old one by a rename, `version.txt` last. If the Kobo stops halfway, the next sync finishes. `apps.txt` is left as it is.
5. The replaced files stay in `.adds/.inkapp-update/old/`. **Go back to the previous version** puts them back, and that version is not offered again.

Kobo's own system is never touched. If Sync itself does not start after an update, copy the previous package over USB.

A release is built with ExecuTorch and the readers of text ([executorch.md](executorch.md)), so the package is about 70 MB.

## Publishing a version

On GitHub, open **Actions > release > Run workflow** and type a version such as `v0.1.0`. The workflow (`.github/workflows/release.yml`) tests, builds and publishes what is on `main`; the Kobos see it at their next sync.

## Code

`apps/sync/src/sync.c` draws the screen and runs `apps/sync/helper/` (Go) as its background job. The helper writes its state to a small file, which the screen reads once a second. Closing the screen or plugging in a cable stops it. `make test-sync` tests both against a fake GitHub.
