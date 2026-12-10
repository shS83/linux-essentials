#!/usr/bin/env bash
# ClipVault installer: local PostgreSQL bootstrap + GUI/CLI installation.
# Re-runnable: never drops databases, tables, or existing clipboard history.
set -Eeuo pipefail

SRC_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
APP_DIR="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/clipvault/app"
BIN_DIR="$HOME/.local/bin"
PGPASS="$HOME/.pgpass"
DB_ONLY=0 SKIP_DB=0 RESET_PASSWORD=0 ASSUME_YES=0

usage() {
  cat <<'HELP'
Usage: ./install.sh [--db-only] [--skip-db] [--reset-db-password] [--yes]
  --db-only           Install/setup local PostgreSQL, role, database and tables only
  --yes               Do not ask for package manager confirmation
  --skip-db           Install ClipVault GUI/CLI without PostgreSQL setup
  --reset-db-password Explicitly rotate the existing local clipvault role password
                        (may disrupt other clients using this database role)

Existing databases and table data are never dropped or replaced.
Credentials use ~/.pgpass (mode 0600), not Git-tracked project files.
HELP
}

for arg in "$@"; do
  case $arg in
    --db-only) DB_ONLY=1 ;;
    --skip-db) SKIP_DB=1 ;;
    --reset-db-password) RESET_PASSWORD=1 ;;
    --yes) ASSUME_YES=1 ;;
    -h|--help) usage; exit 0 ;;
    *) printf 'Unknown option: %s\n' "$arg" >&2; usage >&2; exit 2 ;;
  esac
done
(( ! DB_ONLY || ! SKIP_DB )) || { echo '--db-only and --skip-db cannot be combined' >&2; exit 2; }
(( ! RESET_PASSWORD || ! SKIP_DB )) || { echo '--reset-db-password needs database setup' >&2; exit 2; }

info() { printf 'ClipVault: %s\n' "$*"; }
die() { printf 'ClipVault: ERROR: %s\n' "$*" >&2; exit 1; }

as_root() {
  if (( EUID == 0 )); then "$@";
  else command -v sudo >/dev/null 2>&1 || die 'sudo is required for PostgreSQL setup'; sudo "$@";
  fi
}
as_postgres() {
  if (( EUID == 0 )); then
    command -v runuser >/dev/null 2>&1 || die 'runuser is required when invoked as root'
    runuser -u postgres -- "$@"
  else
    command -v sudo >/dev/null 2>&1 || die 'sudo is required for PostgreSQL setup'
    sudo -u postgres -- "$@"
  fi
}

install_postgres_packages() {
  local distro='' like=''
  if [[ -r /etc/os-release ]]; then
    # os-release is supplied by the distribution; do not source arbitrary code.
    distro=$(sed -n 's/^ID=//p' /etc/os-release | head -1 | tr -d '"')
    like=$(sed -n 's/^ID_LIKE=//p' /etc/os-release | head -1 | tr -d '"')
  fi
  case " $distro $like " in
    *' arch '*|*' manjaro '*)
      info 'Installing PostgreSQL server/client on Arch Linux if needed'
      if ! pacman -Qq postgresql >/dev/null 2>&1; then
        local -a cmd=(pacman -S --needed)
        (( ! ASSUME_YES )) || cmd+=(--noconfirm)
        as_root "${cmd[@]}" postgresql
      fi
      if ! systemctl is-active --quiet postgresql.service; then
        if ! as_root test -f /var/lib/postgres/data/PG_VERSION; then
          info 'Initializing a new PostgreSQL data cluster'
          # initdb refuses an occupied data directory; no existing data is removed.
          as_postgres initdb -D /var/lib/postgres/data --locale=C.UTF-8 --encoding=UTF8 \
            --auth-local=peer --auth-host=scram-sha-256
        fi
      fi
      ;;
    *' debian '*|*' ubuntu '*|*' linuxmint '*|*' pop '*)
      info 'Installing PostgreSQL server/client on Debian-based Linux if needed'
      if [[ $(dpkg-query -W -f='${Status}' postgresql 2>/dev/null || :) != "install ok installed" ]] || \
         [[ $(dpkg-query -W -f='${Status}' postgresql-client 2>/dev/null || :) != "install ok installed" ]]; then
        local -a cmd=(apt-get install)
        (( ! ASSUME_YES )) || cmd+=(-y)
        as_root "${cmd[@]}" postgresql postgresql-client
      fi
      ;;
    *' fedora '*|*' rhel '*|*' centos '*)
      info 'Installing PostgreSQL server/client on Fedora-based Linux if needed'
      if ! rpm -q postgresql-server postgresql >/dev/null 2>&1; then
        local -a cmd=(dnf install)
        (( ! ASSUME_YES )) || cmd+=(-y)
        as_root "${cmd[@]}" postgresql-server postgresql
      fi
      if ! systemctl is-active --quiet postgresql.service && ! as_root test -f /var/lib/pgsql/data/PG_VERSION; then
        as_root postgresql-setup --initdb
      fi
      ;;
    *)
      command -v psql >/dev/null 2>&1 || die 'Unsupported distribution; install PostgreSQL server and client manually'
      info 'Using PostgreSQL already installed on this system'
      ;;
  esac
  command -v psql >/dev/null 2>&1 || die 'psql not found after package installation'
  command -v systemctl >/dev/null 2>&1 || die 'systemctl is required for local PostgreSQL'
  as_root systemctl enable --now postgresql.service || die 'Could not start PostgreSQL (existing cluster may require a manual major-version upgrade)'
  as_postgres psql -X -w -d postgres -v ON_ERROR_STOP=1 -Atqc 'SELECT 1' >/dev/null || \
    die 'PostgreSQL administration connection failed (check local authentication)'
}

admin_sql() {
  as_postgres psql -X -w -d postgres -v ON_ERROR_STOP=1 -Atqc "$1"
}

client_sql() {
  PGCONNECT_TIMEOUT=4 psql -X -w -h localhost -U clipvault -d clipvault -v ON_ERROR_STOP=1 "$@"
}

write_pgpass() {
  local password=$1 tmp
  [[ ! -L $PGPASS ]] || die 'Refusing to modify a symlinked ~/.pgpass'
  [[ ! -e $PGPASS || -f $PGPASS ]] || die 'Refusing to replace non-file ~/.pgpass'
  umask 077
  tmp=$(mktemp "$HOME/.pgpass.clipvault.XXXXXXXX") || die 'Could not create temporary credential file'
  if [[ -f $PGPASS ]]; then
    # Preserve all unrelated PostgreSQL connections. Replace only exact ClipVault entry.
    awk -F: '!($1=="localhost" && $2=="5432" && $3=="clipvault" && $4=="clipvault")' \
      "$PGPASS" > "$tmp" || { rm -f -- "$tmp"; die 'Could not read ~/.pgpass'; }
  fi
  printf 'localhost:5432:clipvault:clipvault:%s\n' "$password" >> "$tmp"
  chmod 600 "$tmp"
  mv -f -- "$tmp" "$PGPASS" || die 'Could not write ~/.pgpass'
}

setup_database() {
  install_postgres_packages
  local role_exists db_exists password
  role_exists=$(admin_sql "SELECT 1 FROM pg_roles WHERE rolname='clipvault'")
  db_exists=$(admin_sql "SELECT 1 FROM pg_database WHERE datname='clipvault'")

  if [[ $role_exists != 1 ]]; then
    info 'Creating a dedicated PostgreSQL role: clipvault'
    password=$(od -An -N32 -tx1 /dev/urandom | tr -d '[:space:]')
    [[ ${#password} == 64 ]] || die 'Could not generate a database password'
    as_postgres psql -X -w -d postgres -v ON_ERROR_STOP=1 >/dev/null <<SQL
CREATE ROLE clipvault LOGIN NOSUPERUSER NOCREATEDB NOCREATEROLE NOREPLICATION PASSWORD '$password';
SQL
    write_pgpass "$password"
  elif (( RESET_PASSWORD )); then
    info 'Rotating the existing clipvault role password (--reset-db-password requested)'
    password=$(od -An -N32 -tx1 /dev/urandom | tr -d '[:space:]')
    [[ ${#password} == 64 ]] || die 'Could not generate a database password'
    as_postgres psql -X -w -d postgres -v ON_ERROR_STOP=1 >/dev/null <<SQL
ALTER ROLE clipvault PASSWORD '$password';
SQL
    write_pgpass "$password"
  fi

  if [[ $db_exists != 1 ]]; then
    info 'Creating database clipvault (owner: clipvault)'
    as_postgres createdb --owner=clipvault clipvault
  fi

  if ! client_sql -Atqc 'SELECT 1' >/dev/null 2>&1; then
    die 'clipvault login failed. Existing role passwords are never silently changed. Check ~/.pgpass or explicitly run ./install.sh --db-only --reset-db-password'
  fi

  info 'Ensuring clipboard table and index exist (existing entries untouched)'
  client_sql >/dev/null <<'SQL'
CREATE TABLE IF NOT EXISTS public.clipboard (
    id BIGSERIAL PRIMARY KEY,
    content TEXT NOT NULL,
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS clipboard_created_at_idx
    ON public.clipboard (created_at DESC);
CREATE TABLE IF NOT EXISTS public.clipboard_media (
    id BIGSERIAL PRIMARY KEY,
    entry_id BIGINT NOT NULL
        REFERENCES public.clipboard(id) ON DELETE CASCADE,
    media_path TEXT NOT NULL,
    mime_type TEXT NOT NULL,
    original_name TEXT NOT NULL,
    size_bytes BIGINT NOT NULL CHECK (size_bytes >= 0),
    created_at TIMESTAMPTZ NOT NULL DEFAULT NOW()
);
CREATE INDEX IF NOT EXISTS clipboard_media_entry_id_idx
    ON public.clipboard_media (entry_id);
SQL
  client_sql -Atqc 'SELECT id, content, created_at FROM public.clipboard LIMIT 0' >/dev/null || \
    die 'Existing clipboard table does not match the expected schema'
  info 'PostgreSQL is ready; existing clipboard history preserved'
}

install_database_module() {
  local source=$1 target=$2 tmp
  if [[ -f $target ]]; then
    tmp=$(mktemp "${target}.XXXXXXXX") || die 'Could not create temporary database module'
    if ! awk '
      FNR == NR {
        if (!found && /^[[:space:]]*CONNINFO[[:space:]]*=/) {
          conninfo = $0
          found = 1
        }
        next
      }
      found && /^[[:space:]]*CONNINFO[[:space:]]*=/ {
        print conninfo
        replaced = 1
        next
      }
      { print }
      END { if (!found || !replaced) exit 1 }
    ' "$target" "$source" > "$tmp"; then
      rm -f -- "$tmp"
      die 'Could not preserve the existing database.py CONNINFO setting'
    fi
    install -Dm644 -- "$tmp" "$target" || die 'Could not update database.py'
    rm -f -- "$tmp"
    info 'Preserved existing CONNINFO and updated database.py'
  else
    install -Dm644 -- "$source" "$target"
  fi
}

install_application() {
  command -v uv >/dev/null 2>&1 || die 'uv is required for Python >=3.15; install uv before installing the GUI'
  [[ -f $SRC_DIR/pyproject.toml && -f $SRC_DIR/database.py && -f $SRC_DIR/clipvault_gui.py ]] || \
    die 'Incomplete ClipVault checkout (missing pyproject.toml, database.py or clipvault_gui.py)'
  mkdir -p -- "$APP_DIR" "$BIN_DIR"
  local file
  for file in \
    clipvault.py clipvault_gui.py clipvault_gui_finnish.py clipboard_watcher.py \
    clipboard_capture.py media_store.py database.py database_actions.py \
    security.py syntax.py pyproject.toml uv.lock clipvault.png; do
    [[ -f $SRC_DIR/$file ]] || continue
    if [[ $file == database.py ]]; then
      install_database_module "$SRC_DIR/$file" "$APP_DIR/$file"
      continue
    fi
    install -Dm644 -- "$SRC_DIR/$file" "$APP_DIR/$file"
  done
  if [[ -f $APP_DIR/uv.lock ]]; then
    env -u VIRTUAL_ENV uv sync --project "$APP_DIR" --frozen
  else
    env -u VIRTUAL_ENV uv sync --project "$APP_DIR"
  fi
  [[ -x $APP_DIR/.venv/bin/python ]] || die 'Missing Python environment after uv sync'
  cat > "$BIN_DIR/clipvault" <<'LAUNCHER'
#!/usr/bin/env bash
set -euo pipefail
app="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/clipvault/app"
if [[ ${1:-} == --cli ]]; then
    shift
    exec "$app/.venv/bin/python" "$app/clipvault.py" "$@"
fi
exec "$app/.venv/bin/python" "$app/clipvault_gui.py" "$@"
LAUNCHER
  chmod 755 "$BIN_DIR/clipvault"
  info "Installed GUI/CLI launcher: $BIN_DIR/clipvault"
}

if (( ! SKIP_DB )); then setup_database; fi
if (( ! DB_ONLY )); then install_application; fi
info 'Installation complete'
