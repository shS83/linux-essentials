# ClipVault

Clipboard history GUI/CLI backed by a local PostgreSQL database. Text entries,
clipboard images, and copied local media files (including video and audio) are
stored with their database links. Media files are kept under `media/` beside
the running ClipVault application. Images preview in the history pane, and
audio/video files can be played there with Qt Multimedia.

## Install

Run as your **normal user** from the ClipVault checkout:

```bash
./install.sh
```

The installer checks and installs PostgreSQL on Arch Linux, Debian/Ubuntu or
Fedora, starts the local PostgreSQL service, then creates the `clipvault` login
role and database **only if absent**. It ensures the `public.clipboard` table,
its timestamp index, and the linked `public.clipboard_media` table exist.
Existing clipboard records are not deleted, databases are not dropped, and
existing database role passwords are never silently changed.

A new role is assigned a random password. Connection credentials are stored
in `~/.pgpass` with permissions `0600`. The GUI uses
`dbname=clipvault user=clipvault host=localhost` from `database.py`.
The GUI and CLI launcher are installed in `~/.local/bin/clipvault`,
with the application under
`~/.local/share/linux-essentials/clipvault/app`.
Python dependencies are installed via `uv` (Python >=3.15).

### Database-only setup (e.g. if GUI already installed)

```bash
./install.sh --db-only
```

Only when intentionally rotating a local ClipVault database role password:

```bash
./install.sh --db-only --reset-db-password
```

For GUI-only installs without modifying PostgreSQL:

```bash
./install.sh --skip-db
```

Use `--yes` only if non-interactive package installation is intended.
A pre-existing PostgreSQL role/database must already be compatible. If
authentication fails, the installer stops without overwriting that role's
password; use the explicit reset option only when appropriate.

Do not run the installer under `sudo`: it uses `sudo` internally for
system packages and PostgreSQL administration while keeping app files and
`~/.pgpass` under your own home directory.

**Privacy:** Text is stored as plaintext in PostgreSQL, and media files are
stored as ordinary files under `media/`. Protect database and file access.

### Verify

```bash
pg_isready -h localhost
psql -h localhost -U clipvault -d clipvault -c 'SELECT count(*) FROM clipboard;'
clipvault
```

The installer does **not** overwrite existing `database.py` in the app
directory. If it contains custom connection settings, inspect those settings
before running the GUI.

The Linux Essentials installer can also call this repository's
`./install.sh --db-only` during ClipVault installation.
