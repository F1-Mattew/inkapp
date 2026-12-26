# Sync

Over Wi-Fi, and only when you tap:

- **My notes**: your notes, answers, progress and the apps' logs go to a **private** GitHub repository of yours. The same tap fetches the models trained on your own handwriting, if there are any.
- **Apps**: see the published versions and what they change, download one, and install it when you want. You can also go back to an older one.

Opening Sync only looks up which versions exist. Without a key, nothing can be sent and the updates still work.

Sync has its own place at the bottom of the inkapp list, which shows when a newer version has been seen. It speaks English or French, like the list: the button at the top of the list changes the language there and in Math Lab.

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

From the inkapp list, Sync cannot turn Wi-Fi on: only Nickel does that, and we leave the Wi-Fi chip to it.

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

## Your handwriting models

Models trained on your hand ([tools/personal](../tools/personal/README.md)) go in the folder `training/models/` of the private repository, on its main branch: `math.seq`, `math.pte`, `line.pte`, `line-fr.pte`. After sending the notes, Sync makes `.adds/mathlab/models/mine/` the same as that folder:

- only files that changed are downloaded, and checked against the name git gives to their content;
- they are used together, once all have arrived, the next time Math Lab opens;
- a model removed from the folder is removed from the Kobo, and Math Lab goes back to the general one. If the folder does not exist, nothing is touched.

They never go through a release: the releases are public.

## How an update works

Like the updates of a phone, in separate steps. Everything is in `.adds/.inkapp-update/` until you install.

1. **Look.** Sync lists the last six releases on GitHub. Drafts and pre-releases are not shown. For each: its date, its size, and what is new (`releases/vX.Y.Z.md`, in your language).
2. **Download.** It goes on in the background when you leave Sync, and stops for a USB cable or when you pause it. A lost connection is tried again for ten minutes without progress. It always starts again where it stopped. While Sync is open, the Kobo does not go to sleep during a download.
3. **Check.** The package must have the SHA-256 that GitHub gives. It is unpacked next to the apps: only `mathlab/` and `inkapp/` are accepted, and nothing under a `data/` folder. Checksums detect damage; they do not protect against someone who controls the GitHub account, as the packages are not signed.
4. **Install.** The unpacked files are checked again, then each one replaces the old one by a rename, `version.txt` last. If the Kobo stops halfway, the next start of any of the apps finishes the job. `apps.txt` is left as it is.
5. **Trial.** Each app must show its screen once after an update. If it has not after two starts, the third puts the previous version back (`apps/sync/packaging/trial.sh`), and Sync says so. An app that starts but misbehaves is for you to judge: use **Go back**.

The replaced files stay in `old/` for **Go back**. Any published version can also be downloaded again. v0.1.0 is special: its Sync updates by itself as soon as it opens, except to the version you came from.

Kobo's own system is never touched. If nothing starts any more, copy a package over USB.

A release is built with ExecuTorch and the readers of text ([executorch.md](executorch.md)), so the package is about 80 MB. An update needs about five times that in free space.

## Publishing a version

1. Write what is new for the reader in `releases/vX.Y.Z.md`, under `## English` and `## Français`: short lines, one per change. Without that file, the titles of the pull requests are shown.
2. On GitHub, open **Actions > release > Run workflow** and type the version, such as `v0.2.0`. The workflow (`.github/workflows/release.yml`) tests, builds and publishes what is on `main`.

## Code

`apps/sync/src/sync.c` draws the screen. `apps/sync/helper/` (Go) does the work, one run per action, detached from the screen: it writes what it is doing to a small file in `/tmp/inkapp-sync`, which the screen reads once a second, and a lock tells whether it is still running. It runs from `/tmp` and never keeps a file of the storage open, so that Nickel can share it over USB. `make test-sync` tests the helper against a fake GitHub, the screen with a stand-in for the helper, and the trial of a new version with the real one.
