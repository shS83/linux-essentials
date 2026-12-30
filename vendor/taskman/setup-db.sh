#!/usr/bin/env bash
# Shared by the Taskman installer and Linux Essentials. Run as the desktop user.
set -euo pipefail

if [[ -n ${TASKMAN_DATABASE_URL:-} ]]; then
    echo 'Taskman: TASKMAN_DATABASE_URL is set. Skipping local database setup.'
    exit 0
fi
if (( EUID == 0 )); then
    echo 'Taskman: run the installer as your login user, without sudo.' >&2
    exit 1
fi

role=$(id -un)
for tool in psql createuser createdb; do
    command -v "$tool" >/dev/null || {
        echo "Taskman: missing $tool. Install PostgreSQL and start the local server." >&2
        exit 1
    }
done

# A working database needs no administrator privileges, even on reinstall.
check_access() {
    psql -X -w -qAt -v ON_ERROR_STOP=1 -d taskman -c \
        "SELECT has_schema_privilege(current_schema(), 'USAGE') AND has_schema_privilege(current_schema(), 'CREATE')" |
        grep -qx t
}
if check_access 2>/dev/null; then
    echo 'Taskman: existing database is accessible.'
    exit 0
fi

# Avoid provisioning a different cluster if libpq is pointed elsewhere.
if [[ -n ${PGHOST:-}${PGHOSTADDR:-}${PGSERVICE:-} || ${PGPORT:-5432} != 5432 || ${PGUSER:-$role} != "$role" ]]; then
    echo 'Taskman: custom PostgreSQL connection detected. Set TASKMAN_DATABASE_URL or use the default local cluster.' >&2
    exit 1
fi
command -v sudo >/dev/null || { echo 'Taskman: sudo is required for local database setup.' >&2; exit 1; }
admin=(sudo -u postgres --)
query() {
    "${admin[@]}" psql -X -w -qAt -v ON_ERROR_STOP=1 -v "role=$role" -d postgres <<< "$1"
}

if ! login=$(query "SELECT rolcanlogin FROM pg_roles WHERE rolname = :'role';"); then
    echo 'Taskman: cannot access local PostgreSQL as postgres. Check that the server is running.' >&2
    exit 1
fi
case "$login" in
    '') echo "Taskman: creating PostgreSQL login $role"
        "${admin[@]}" createuser --login --no-superuser --no-createdb --no-createrole -- "$role" ;;
    t) ;;
    *) echo "Taskman: existing role $role cannot log in. No privileges changed." >&2; exit 1 ;;
esac
exists=$(query "SELECT 1 FROM pg_database WHERE datname = 'taskman';")
if [[ -z $exists ]]; then
    echo "Taskman: creating database taskman for $role"
    "${admin[@]}" createdb --owner="$role" taskman
fi
if ! check_access; then
    echo "Taskman: $role needs access to database taskman and permission to create tables. Existing ownership and grants were preserved." >&2
    exit 1
fi
echo 'Taskman: PostgreSQL ready.'
