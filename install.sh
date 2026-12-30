#!/usr/bin/env bash
# Linux Essentials Bootstrap - portable Bash CLI toolkit installer
# License: MIT
set -o pipefail
set -u

readonly VERSION='0.5.3'
readonly SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
readonly SCRIPT_NAME=${0##*/}

declare -a TOOLS=(
  git gh curl wget openssh rsync unzip zip
  fzf fd ripgrep bat eza lsd yazi
  btop htop fastfetch hyfetch pv zoxide duf dust ncdu jq
  git-delta lazygit tmux byobu shellcheck shfmt tealdeer lsof nmap strace
  cproj cmdvault nadar srvpulse gitpublish cmedia dotfiles-sync clipvault taskman musik skreensaver
  uv chafa ffmpeg python3 cmake make pkg-config g++ zlib-dev postgresql-dev
  qt6-base qt6-wayland wayland wayland-protocols libglvnd pulse-audio-utils
)
declare -a PERSONAL_TOOLS=(cproj cmdvault nadar srvpulse gitpublish cmedia dotfiles-sync clipvault taskman musik skreensaver)
declare -A TOOL_SOURCES=()
declare -A KNOWN=() SELECTED=() STATUS=() PACKAGE=()
for _tool in "${TOOLS[@]}"; do KNOWN[$_tool]=1; done

PM='' DISTRO=''
PROFILE='' FROM_FILE='' EXPORT_FILE='' SHOW_ALL=0
YES=0 DRY_RUN=0 AUR=0 FORCE=0 SUMMARY_ONLY=0
UPGRADE_TOOLS=0 SHELL_INTEGRATION=0 ENABLE_SERVICES=0 LATEST=0
LATEST_CACHE=
NO_COLOR=${NO_COLOR:-}
C_RESET='' C_PURPLE='' C_TEAL='' C_GREEN='' C_YELLOW='' C_RED='' C_MUTED='' C_BLUE=''

setup_colors() {
  if [[ -t 1 && -z $NO_COLOR && ${TERM:-dumb} != dumb ]]; then
    C_RESET=$'\033[0m'
    C_PURPLE=$'\033[38;2;194;156;255m'
    C_TEAL=$'\033[38;2;100;225;203m'
    C_GREEN=$'\033[38;2;111;226;168m'
    C_YELLOW=$'\033[38;2;255;201;123m'
    C_RED=$'\033[38;2;255;124;145m'
    C_MUTED=$'\033[38;2;145;156;185m'
    C_BLUE=$'\033[38;2;101;197;254m'
  fi
}
info() { printf '%b%s%b\n' "$C_TEAL" "$*" "$C_RESET"; }
warn() { printf '%b%s%b\n' "$C_YELLOW" "$*" "$C_RESET" >&2; }
error() { printf '%bError: %s%b\n' "$C_RED" "$*" "$C_RESET" >&2; }
die() { error "$*"; exit 1; }

usage() {
  cat <<EOF
LINUX ESSENTIALS BOOTSTRAP v$VERSION
Portable terminal toolkit installer for Arch, Debian, Ubuntu and Fedora.

Usage:
  $SCRIPT_NAME                         Interactive profile selection
  $SCRIPT_NAME --profile PROFILE       Select minimal|desktop|developer|server|all
  $SCRIPT_NAME --profile server --yes  Noninteractive installation
  $SCRIPT_NAME --profile all --dry-run Preview, never install
  $SCRIPT_NAME --profile developer --source cmdvault=/path/to/cmdvault
  $SCRIPT_NAME --profile developer --source skreensaver=/path/to/Skreensaver
  $SCRIPT_NAME --import <(printf "cmedia\n") --source cmedia=~/Code/cmedia
  $SCRIPT_NAME --profile developer --upgrade-tools --latest
  $SCRIPT_NAME --import <(printf "clipvault\n") --yes --latest
  $SCRIPT_NAME --profile all --summary Show status, never install
  $SCRIPT_NAME --list                  Show the complete toolkit catalog
  $SCRIPT_NAME --export [FILE]         Export detected installed tools to a list
  $SCRIPT_NAME --import FILE           Install tools from an exported list

Options:
  -p, --profile PROFILE   Select a predefined profile
  -i, --import FILE       Read tool IDs from a plain-text list
  -e, --export [FILE]     Write installed tool IDs (default: XDG config dir)
      --list              Display all available tool IDs and status
      --summary           Report only; install nothing
      --dry-run           Preview actions; install nothing
  -y, --yes               Approve installation without an extra prompt
      --aur               Permit AUR installs via existing yay/paru (Arch only)
      --force             Allow --export to overwrite an existing file
      --source NAME=DIR   Use a local project directory/file for a personal tool
      --reinstall         Reinstall selected personal tools even if already installed
      --upgrade-tools     Alias for --reinstall (backward compatible)
      --latest            Install personal tools from their latest GitHub default branch
                          (does not mutate your existing ~/Code checkouts)
      --shell-integration  Add the CPROJ source line to ~/.bashrc (opt-in)
      --enable-services   Enable/start NADAR and dotfiles-sync user units (opt-in)
  -h, --help              Show this help

Notes:
  • Only known tool IDs are accepted in imports (never sourced as shell code).
  • Missing tools are installed from configured system repositories.
  • Arch's Byobu is normally an AUR package; --aur is opt-in.
  • On Debian/Ubuntu, the fd/bat binaries may be named fdfind/batcat.
  • Bundled: CPROJ, NADAR, SRVPULSE, GitPublish, Taskman Neon, Skreensaver, Cmedia V2 renderer, Clipvault GUI, and CmdVault logo.
  • CmdVault full sources come from ~/Code/cmdvault or GitHub; its exact logo is bundled.
  • Clipvault requires a graphical session, PostgreSQL and Python >=3.15 via uv.
  • Cmedia requires git, uv, python3, ffmpeg and chafa; uv handles Python >=3.13.
  • GitPublish requires git, gh and a one-time gh auth login.
  • dotfiles-sync installs a standalone user-local executable (no /Tools copy or symlink).
  • SRVPULSE requires a full ~/Code/srvpulse checkout or Git access to its private repo.
  • Personal tools install under ~/.local/bin (srvpulse uses an isolated venv).
  • Taskman creates a missing local PostgreSQL login and taskman database via sudo. Set TASKMAN_DATABASE_URL to use an existing connection.
  • MusiK installs its Python/Qt6 application in an isolated uv environment.
  • Skreensaver builds its Qt6/Wayland screensaver and installs a desktop-menu entry.
  • Cmedia V2 installs its launcher via uv tool into ~/.local/bin/cmedia.
  • Shell integration and systemd activation are explicit opt-ins.
  • The script never adds package repositories.
EOF
}

parse_args() {
  while (( $# )); do
    case $1 in
      -p|--profile)
        (( $# >= 2 )) || die "$1 requires a profile"
        PROFILE=$2; shift 2 ;;
      -i|--import)
        (( $# >= 2 )) || die "$1 requires a file"
        FROM_FILE=$2; shift 2 ;;
      -e|--export)
        EXPORT_FILE="${XDG_CONFIG_HOME:-$HOME/.config}/linux-essentials/tools.list"
        if (( $# >= 2 )) && [[ $2 != -* ]]; then EXPORT_FILE=$2; shift; fi
        shift ;;
      --list) SHOW_ALL=1; shift ;;
      --summary) SUMMARY_ONLY=1; shift ;;
      --dry-run) DRY_RUN=1; shift ;;
      -y|--yes) YES=1; shift ;;
      --aur) AUR=1; shift ;;
      --force) FORCE=1; shift ;;
      --reinstall|--upgrade-tools) UPGRADE_TOOLS=1; shift ;;
      --latest) LATEST=1; shift ;;
      --shell-integration) SHELL_INTEGRATION=1; shift ;;
      --enable-services) ENABLE_SERVICES=1; shift ;;
      --source)
        (( $# >= 2 )) || die '--source requires NAME=DIR'
        local spec=$2 name path
        [[ $spec == *=* ]] || die '--source requires NAME=DIR'
        name=${spec%%=*}; path=${spec#*=}
        case $name in cproj|cmdvault|nadar|srvpulse|gitpublish|cmedia|dotfiles-sync|clipvault|taskman|musik|skreensaver) ;; *) die "Unknown personal tool: $name" ;; esac
        [[ -n $path ]] || die '--source requires a nonempty directory or file path'
        TOOL_SOURCES[$name]=$path
        shift 2 ;;
      -h|--help) usage; exit 0 ;;
      *) die "Unknown option: $1 (see --help)" ;;
    esac
  done
  [[ -z $PROFILE || -z $FROM_FILE ]] || die '--profile and --import are mutually exclusive'
  if [[ -n $EXPORT_FILE ]]; then
    [[ -z $PROFILE && -z $FROM_FILE && $SHOW_ALL == 0 ]] || die '--export cannot be combined with profile/import/list'
  fi
}

detect_os() {
  local id='' like=''
  local os_release=${LE_OS_RELEASE:-/etc/os-release}
  [[ -r $os_release ]] || die "Cannot read $os_release"
  # /etc/os-release contains shell-style assignments (from the OS, not user input).
  # Parse just ID and ID_LIKE; do not source arbitrary text.
  local line val
  while IFS= read -r line || [[ -n $line ]]; do
    case $line in
      ID=*) val=${line#ID=}; id=${val//\"/}; id=${id//\'/} ;;
      ID_LIKE=*) val=${line#ID_LIKE=}; like=${val//\"/}; like=${like//\'/} ;;
    esac
  done < "$os_release"
  DISTRO=${id:-unknown}
  case " $id $like " in
    *' arch '*|*' manjaro '*|*' endeavouros '*) PM=pacman ;;
    *' debian '*|*' ubuntu '*|*' linuxmint '*|*' pop '*) PM=apt ;;
    *' fedora '*|*' rhel '*|*' centos '*) PM=dnf ;;
    *) die "Unsupported distribution: $DISTRO (ID_LIKE: $like)" ;;
  esac
  local bin
  case $PM in pacman) bin=pacman ;; apt) bin=apt-get ;; dnf) bin=dnf ;; esac
  command -v "$bin" >/dev/null 2>&1 || die "Package manager not found: $bin"
}

package_for() {
  local id=$1
  if is_personal_tool "$id"; then
    local source_dir
    if source_dir=$(personal_source "$id"); then
      if [[ $source_dir == "$SCRIPT_DIR/vendor/$id" ]]; then
        printf 'LOCAL:bundled'
      else
        printf 'LOCAL:source'
      fi
    elif [[ $id == srvpulse && -z ${TOOL_SOURCES[$id]:-} ]]; then
      printf 'GitHub:private'
    else
      printf 'LOCAL:missing'
    fi
    return 0
  fi
  case "$PM:$id" in
    apt:fd) printf 'fd-find' ;;
    apt:git-delta|pacman:git-delta|dnf:git-delta) printf 'git-delta' ;;
    apt:openssh) printf 'openssh-client' ;;
    pacman:openssh) printf 'openssh' ;;
    dnf:openssh) printf 'openssh-clients' ;;
    pacman:byobu) printf 'AUR:byobu' ;;
    pacman:gh) printf 'github-cli' ;;
    pacman:g++) printf 'gcc' ;;
    dnf:g++) printf 'gcc-c++' ;;
    apt:postgresql-dev) printf 'libpq-dev' ;;
    dnf:postgresql-dev) printf 'libpq-devel' ;;
    pacman:postgresql-dev) printf 'postgresql-libs' ;;
    apt:zlib-dev) printf 'zlib1g-dev' ;;
    dnf:zlib-dev) printf 'zlib-devel' ;;
    pacman:zlib-dev) printf 'zlib' ;;
    apt:qt6-base) printf 'qt6-base-dev' ;;
    dnf:qt6-base) printf 'qt6-qtbase-devel' ;;
    pacman:qt6-base) printf 'qt6-base' ;;
    apt:qt6-wayland) printf 'qt6-wayland-dev' ;;
    dnf:qt6-wayland) printf 'qt6-qtwayland-devel' ;;
    pacman:qt6-wayland) printf 'qt6-wayland' ;;
    apt:wayland) printf 'libwayland-dev' ;;
    dnf:wayland) printf 'wayland-devel' ;;
    pacman:wayland) printf 'wayland' ;;
    apt:wayland-protocols) printf 'wayland-protocols' ;;
    dnf:wayland-protocols) printf 'wayland-protocols-devel' ;;
    pacman:wayland-protocols) printf 'wayland-protocols' ;;
    apt:libglvnd) printf 'libglvnd-dev' ;;
    dnf:libglvnd) printf 'libglvnd-devel' ;;
    pacman:libglvnd) printf 'libglvnd' ;;
    apt:pkg-config) printf 'pkgconf' ;;
    dnf:pkg-config) printf 'pkgconf-pkg-config' ;;
    pacman:pkg-config) printf 'pkgconf' ;;
    apt:pulse-audio-utils|dnf:pulse-audio-utils) printf 'pulseaudio-utils' ;;
    pacman:pulse-audio-utils) printf 'libpulse' ;;
    *) printf '%s' "$id" ;;
  esac
}

is_personal_tool() {
  case $1 in cproj|cmdvault|nadar|srvpulse|gitpublish|cmedia|dotfiles-sync|clipvault|taskman|musik|skreensaver) return 0 ;; *) return 1 ;; esac
}

srvpulse_complete() {
  local module
  [[ -f $1/pyproject.toml ]] || return 1
  for module in cli remote gui_launcher gui gui_config gui_probe askpass; do
    [[ -s $1/src/srvpulse/$module.py ]] || return 1
  done
  grep -Fq -- '--show-targets' "$1/src/srvpulse/cli.py"
}

personal_source() {
  local id=$1 base candidate
  if [[ -n ${TOOL_SOURCES[$id]:-} ]]; then
    candidate=${TOOL_SOURCES[$id]}
    candidate=${candidate/#\~/$HOME}
    [[ -e $candidate ]] || return 1
    printf '%s' "$candidate"
    return 0
  fi
  if [[ $id == srvpulse ]]; then
    for candidate in "$HOME/Code/srvpulse" /Tools/srvpulse "$SCRIPT_DIR/vendor/srvpulse"; do
      if srvpulse_complete "$candidate"; then printf '%s' "$candidate"; return 0; fi
    done
    return 1
  fi
  # Prefer a developer's checkout over the bundled installer for cmedia.
  # The vendor folder contains a patch/installer, not the upstream source tree.
  if [[ $id == cmedia ]]; then
    for candidate in "$HOME/Code/cmedia" "/Tools/cmedia"; do
      if [[ -f $candidate/src/cmedia/app.py && -f $candidate/pyproject.toml ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  # CmdVault is a full package with src/ modules and a Kitty logo; prefer
  # the user's own checkout before the vendor directory (which only has art).
  if [[ $id == cmdvault ]]; then
    for candidate in "$HOME/Code/cmdvault" "/Tools/cmdvault"; do
      if [[ -f $candidate/cmdvault && -f $candidate/install.sh && -f $candidate/src/visuals/picker.py ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  # The local dotfiles-sync checkout is canonical when present. Both executable
  # entry points will be symlinks to it, not independently copied scripts.
  if [[ $id == dotfiles-sync && -f $HOME/Code/dotfiles-sync/dotfiles-sync &&
        -f $HOME/Code/dotfiles-sync/dotfiles-sync.service &&
        -f $HOME/Code/dotfiles-sync/dotfiles-sync.timer ]]; then
    printf '%s' "$HOME/Code/dotfiles-sync"
    return 0
  fi
  # Clipvault is a complete project. Without --latest,
  # prefer an existing source checkout when available.
  if [[ $id == clipvault ]]; then
    for candidate in "$HOME/Code/Clipvault" "$HOME/Code/clipvault" "/Tools/Clipvault"; do
      if [[ -f $candidate/pyproject.toml && -f $candidate/clipvault_gui.py && -f $candidate/database.py ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  if [[ $id == taskman ]]; then
    for candidate in "$HOME/Code/taskman" "/Tools/taskman"; do
      if [[ -f $candidate/CMakeLists.txt && -f $candidate/neon.cpp && -f $candidate/logo.png ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  if [[ $id == musik ]]; then
    for candidate in "$HOME/Code/MusiK" "/Tools/MusiK"; do
      if [[ -f $candidate/musik.py && -f $candidate/pyproject.toml && -f $candidate/uv.lock ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  if [[ $id == skreensaver ]]; then
    # Prefer a refreshed bundle over an unrelated developer checkout.
    if [[ -s $SCRIPT_DIR/vendor/skreensaver/VERSION && -f $SCRIPT_DIR/vendor/skreensaver/src/main.cpp ]]; then
      printf '%s' "$SCRIPT_DIR/vendor/skreensaver"
      return 0
    fi
    for candidate in "$HOME/Code/Skreensaver" "/Tools/Skreensaver"; do
      if [[ -s $candidate/VERSION && -f $candidate/CMakeLists.txt && -f $candidate/src/main.cpp && -d $candidate/shaders ]]; then
        printf '%s' "$candidate"; return 0
      fi
    done
  fi
  base="$SCRIPT_DIR/vendor/$id"
  if [[ -d $base ]]; then
    case $id in
      cmdvault) [[ -f $base/cmdvault || -f $base/cmdvault.py || -f $base/pyproject.toml ]] || return 1 ;;
      gitpublish) [[ -f $base/gitpublish ]] || return 1 ;;
      cmedia) [[ -f $base/install.sh && -f $base/patch_cmedia.py ]] || return 1 ;;
      dotfiles-sync) [[ -f $base/dotfiles-sync && -f $base/dotfiles-sync.timer && -f $base/dotfiles-sync.service ]] || return 1 ;;
      clipvault) [[ -f $base/clipvault_gui.py && -f $base/clipvault.png ]] || return 1 ;;
      taskman) [[ -f $base/CMakeLists.txt && -f $base/neon.cpp && -f $base/logo.png ]] || return 1 ;;
      musik) [[ -f $base/musik.py && -f $base/pyproject.toml && -f $base/uv.lock ]] || return 1 ;;
      skreensaver) [[ -f $base/CMakeLists.txt && -f $base/src/main.cpp && -f $base/assets/skreensaver.png && -d $base/shaders ]] || return 1 ;;
    esac
    printf '%s' "$base"
    return 0
  fi
  # Reuse a local checkout for a tool without a bundled copy.
  for candidate in "$HOME/Code/$id" "/Tools/$id"; do
    if [[ -d $candidate ]]; then printf '%s' "$candidate"; return 0; fi
  done
  return 1
}

binary_present() {
  local id=$1; local names=()
  case $id in
    openssh) names=(ssh) ;;
    ripgrep) names=(rg) ;;
    fd) names=(fd fdfind) ;;
    bat) names=(bat batcat) ;;
    git-delta) names=(delta) ;;
    gh) names=(gh) ;;
    tealdeer) names=(tealdeer tldr) ;;
    *) names=("$id") ;;
  esac
  local n
  for n in "${names[@]}"; do
    if command -v "$n" >/dev/null 2>&1; then return 0; fi
  done
  return 1
}

package_installed() {
  local pkg=$1
  pkg=${pkg#AUR:}
  case $PM in
    pacman) pacman -Qq "$pkg" >/dev/null 2>&1 ;;
    apt) [[ $(dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null) == 'install ok installed' ]] ;;
    dnf) rpm -q "$pkg" >/dev/null 2>&1 ;;
  esac
}

package_available() {
  local pkg=$1
  case $PM in
    pacman) pacman -Si "$pkg" >/dev/null 2>&1 ;;
    apt) apt-cache show "$pkg" >/dev/null 2>&1 ;;
    dnf) return 0 ;; # DNF availability checked by the installer itself.
  esac
}

status_for() {
  local id=$1 pkg=${PACKAGE[$1]}
  if is_personal_tool "$id"; then
    # Personal tools are managed in ~/.local/bin even if an older copy
    # happens to be installed somewhere else on PATH.
    if [[ -x "$HOME/.local/bin/$id" ]]; then
      printf 'installed'
    elif personal_source "$id" >/dev/null; then
      printf 'local pending'
    elif (( LATEST )) || [[ $id == srvpulse ]]; then
      printf 'GitHub pending'
    else
      printf 'source needed'
    fi
    return 0
  fi
  if package_installed "$pkg" || binary_present "$id"; then
    printf 'installed'
  elif [[ $pkg == AUR:* ]]; then
    if (( AUR )) && { command -v yay >/dev/null || command -v paru >/dev/null; }; then
      printf 'AUR pending'
    else
      printf 'AUR skipped'
    fi
  elif [[ $PM == apt && $id == uv ]] && ! apt-cache show uv 2>/dev/null | grep -Fx 'Package: uv' >/dev/null; then
    printf 'via pipx'
  elif package_available "$pkg"; then
    printf 'missing'
  else
    printf 'unavailable'
  fi
}

refresh_status() {
  local tool
  for tool in "${TOOLS[@]}"; do
    PACKAGE[$tool]=$(package_for "$tool")
    STATUS[$tool]=$(status_for "$tool")
  done
}

select_profile() {
  local name=$1; local pick=''
  case $name in
    minimal)
      pick='git curl wget unzip zip openssh fzf fd ripgrep bat eza lsd pv jq' ;;
    desktop)
      pick='git gh curl wget unzip zip openssh rsync fzf fd ripgrep bat eza lsd yazi btop htop fastfetch hyfetch pv zoxide duf dust ncdu jq tmux byobu tealdeer cproj cmdvault nadar srvpulse gitpublish cmedia dotfiles-sync clipvault taskman musik skreensaver' ;;
    developer)
      pick='git gh curl wget openssh rsync unzip zip fzf fd ripgrep bat eza lsd yazi btop htop fastfetch hyfetch pv zoxide duf dust ncdu jq git-delta lazygit tmux byobu shellcheck shfmt tealdeer lsof nmap strace cproj cmdvault nadar srvpulse gitpublish cmedia dotfiles-sync clipvault taskman musik skreensaver' ;;
    server)
      pick='git curl wget openssh rsync unzip zip fzf fd ripgrep bat lsd pv htop ncdu jq tmux byobu lsof nmap strace srvpulse' ;;
    all)
      pick="${TOOLS[*]}" ;;
    *) die "Unknown profile '$name' (minimal, desktop, developer, server, all)" ;;
  esac
  local tool
  for tool in $pick; do SELECTED[$tool]=1; done
}

import_tools() {
  local path=$1 line tool lineno=0
  [[ -r $path ]] || die "Cannot read import file: $path"
  while IFS= read -r line || [[ -n $line ]]; do
    ((++lineno))
    line=${line%%#*}
    line=${line//$'\r'/}
    tool=${line#"${line%%[![:space:]]*}"}
    tool=${tool%"${tool##*[![:space:]]}"}
    [[ -n $tool ]] || continue
    [[ -n ${KNOWN[$tool]:-} ]] || die "Unknown tool '$tool' in $path:$lineno"
    SELECTED[$tool]=1
  done < "$path"
  (( ${#SELECTED[@]} )) || die 'Import file contains no known tools'
}

export_tools() {
  local target=$1 tmp tool count=0
  if [[ -e $target && $FORCE -ne 1 ]]; then
    die "File exists: $target (use --force to overwrite)"
  fi
  mkdir -p -- "$(dirname -- "$target")" || die 'Cannot create export directory'
  tmp=$(mktemp "${target}.tmp.XXXXXX") || die 'Could not create temporary export file'
  {
    printf '# Linux Essentials Bootstrap v%s - installed tools\n' "$VERSION"
    printf '# Generated: %(%Y-%m-%dT%H:%M:%S%z)T\n' -1
    printf '# Reinstall with: ./install.sh --import this-file\n'
    for tool in "${TOOLS[@]}"; do
      if [[ ${STATUS[$tool]} == installed ]]; then
        printf '%s\n' "$tool"
        ((++count))
      fi
    done
  } > "$tmp"
  mv -f -- "$tmp" "$target" || die 'Could not write export file'
  info "Exported $count installed tools to $target"
}

show_banner() {
  printf '%b╭─────────────────────────────────────────────────────────╮%b\n' "$C_PURPLE" "$C_RESET"
  printf '%b│  ◈  LINUX ESSENTIALS  /  BOOTSTRAP v%-20s│%b\n' "$C_PURPLE" "$VERSION" "$C_RESET"
  printf '%b╰─────────────────────────────────────────────────────────╯%b\n' "$C_PURPLE" "$C_RESET"
  printf '%b  SYSTEM%b %-18s %bMANAGER%b %s\n' "$C_MUTED" "$C_RESET" "$DISTRO" "$C_MUTED" "$C_RESET" "$PM"
}

show_summary() {
  local all=${1:-0} tool stat pkg color selected=0 present=0 pending=0 unsupported=0
  printf '\n%b  ◈ TOOLKIT SUMMARY  [%s]%b\n' "$C_PURPLE" "${PROFILE:-custom}" "$C_RESET"
  printf '%b%-20s %-23s %-15s%b\n' "$C_MUTED" 'TOOL' 'SYSTEM PACKAGE' 'STATUS' "$C_RESET"
  printf '%b%s%b\n' "$C_MUTED" '───────────────────────────────────────────────────────────' "$C_RESET"
  for tool in "${TOOLS[@]}"; do
    if (( !all )) && [[ -z ${SELECTED[$tool]:-} ]]; then continue; fi
    ((++selected))
    stat=${STATUS[$tool]}; pkg=${PACKAGE[$tool]}
    color=$C_YELLOW
    case $stat in
      installed) color=$C_GREEN; ((++present)) ;;
      missing|'via pipx'|'AUR pending'|'local pending'|'GitHub pending') ((++pending)) ;;
      unavailable|'AUR skipped'|'source needed') color=$C_RED; ((++unsupported)) ;;
    esac
    printf '%b%-20s%b %-23s %b%-15s%b\n' "$C_BLUE" "$tool" "$C_RESET" "$pkg" "$color" "$stat" "$C_RESET"
  done
  printf '%b%s%b\n' "$C_MUTED" '───────────────────────────────────────────────────────────' "$C_RESET"
  printf '  %b%d selected%b   %b%d installed%b   %b%d to install%b   %b%d skipped%b\n' \
    "$C_BLUE" "$selected" "$C_RESET" "$C_GREEN" "$present" "$C_RESET" "$C_YELLOW" "$pending" "$C_RESET" "$C_RED" "$unsupported" "$C_RESET"
}

prompt_profile() {
  [[ -t 0 && -r /dev/tty ]] || die 'Interactive terminal required; use --profile and --yes or --dry-run'
  printf '\n%b  SELECT AN INSTALLATION PROFILE%b\n' "$C_PURPLE" "$C_RESET"
  cat <<'EOF'
  [1] Minimal     Core tools for any installation
  [2] Desktop     Colorful terminal, files and system monitoring
  [3] Developer   Desktop + Git, debugging and Bash utilities
  [4] Server      SSH, diagnostics, monitoring and Byobu
  [5] All         Every supported tool in the catalog
  [Q] Quit
EOF
  local selection
  while :; do
    printf '%b  Choice [3]: %b' "$C_TEAL" "$C_RESET"
    IFS= read -r selection </dev/tty || exit 130
    case ${selection:-3} in
      1) PROFILE=minimal; break ;; 2) PROFILE=desktop; break ;;
      3) PROFILE=developer; break ;; 4) PROFILE=server; break ;;
      5) PROFILE=all; break ;; [qQ]) exit 0 ;;
      *) warn 'Please select 1–5 or Q' ;;
    esac
  done
  select_profile "$PROFILE"
}

toggle_tool() {
  local item=$1
  [[ -n ${KNOWN[$item]:-} ]] || { warn "Unknown tool: $item"; return 1; }
  if [[ -n ${SELECTED[$item]:-} ]]; then unset 'SELECTED[$item]'; else SELECTED[$item]=1; fi
}

resolve_dependencies() {
  # GitPublish wraps git and the GitHub CLI; ensure both are included even if
  # gitpublish was selected alone in an imported list.
  if [[ -n ${SELECTED[gitpublish]:-} ]]; then
    SELECTED[git]=1
    SELECTED[gh]=1
  fi
  if [[ -n ${SELECTED[dotfiles-sync]:-} ]]; then
    SELECTED[git]=1
  fi
  if [[ -n ${SELECTED[clipvault]:-} ]]; then
    SELECTED[git]=1
    SELECTED[uv]=1
    SELECTED[python3]=1
  fi
  if [[ -n ${SELECTED[taskman]:-} ]]; then
    SELECTED[git]=1
    SELECTED[cmake]=1
    SELECTED[g++]=1
    SELECTED[zlib-dev]=1
    SELECTED[postgresql-dev]=1
  fi
  if [[ -n ${SELECTED[musik]:-} ]]; then
    SELECTED[uv]=1
    SELECTED[python3]=1
  fi
  if [[ -n ${SELECTED[skreensaver]:-} ]]; then
    SELECTED[cmake]=1
    SELECTED[make]=1
    SELECTED[pkg-config]=1
    SELECTED[g++]=1
    SELECTED[qt6-base]=1
    SELECTED[qt6-wayland]=1
    SELECTED[wayland]=1
    SELECTED[wayland-protocols]=1
    SELECTED[libglvnd]=1
    SELECTED[pulse-audio-utils]=1
    SELECTED[git]=1
    if [[ $PM == apt ]]; then
      SELECTED[libxcb1-dev]=1
      SELECTED[libsdl2-2.0-0]=1
      if package_available libsdl3-dev; then SELECTED[libsdl3-dev]=1; fi
    elif [[ $PM == pacman ]]; then
      SELECTED[sdl3]=1
    elif [[ $PM == dnf ]]; then
      SELECTED[SDL3-devel]=1
    fi
  fi
  if [[ -n ${SELECTED[cmedia]:-} ]]; then
    SELECTED[git]=1
    SELECTED[uv]=1
    SELECTED[python3]=1
    SELECTED[chafa]=1
    SELECTED[ffmpeg]=1
  fi
  if [[ $PM == apt && -n ${SELECTED[python3]:-}${SELECTED[srvpulse]:-}${SELECTED[cmdvault]:-} ]]; then
    SELECTED[python3-venv]=1
  fi
}

confirm_install() {
  (( YES || DRY_RUN || SUMMARY_ONLY )) && return 0
  [[ -r /dev/tty ]] || die 'No interactive terminal. Use --yes to approve or --dry-run.'
  local ans tool list
  while :; do
    printf '\n%b  [I] Install missing   [R] Reinstall   [C] Customize   [Q] Quit  > %b' "$C_TEAL" "$C_RESET"
    IFS= read -r ans </dev/tty || exit 130
    case ${ans,,} in
      i|yes|y) return 0 ;;
      r|reinstall)
        UPGRADE_TOOLS=1
        info 'Reinstalling selected personal tools (existing configurations preserved).'
        return 0 ;;
      q|n|no) info 'No changes made.'; exit 0 ;;
      c)
        printf '  Toggle tools (comma-separated IDs, e.g. lsd,byobu): '
        IFS= read -r list </dev/tty || exit 130
        local -a parts=()
        IFS=',' read -r -a parts <<< "$list"
        for tool in "${parts[@]}"; do
          tool=${tool//[[:space:]]/}
          [[ -z $tool ]] || toggle_tool "$tool" || true
        done
        show_summary
        ;;
      *) warn 'Choose I, R, C or Q' ;;
    esac
  done
}

sudo_prefix() {
  if (( EUID == 0 )); then
    ROOT_CMD=()
  elif command -v sudo >/dev/null 2>&1; then
    ROOT_CMD=(sudo)
  else
    die 'Root access is required to install packages (install sudo or run as root).'
  fi
}

install_repo_packages() {
  local -a pkgs=("$@")
  (( ${#pkgs[@]} )) || return 0
  local -a cmd=()
  case $PM in
    pacman)
      cmd=("${ROOT_CMD[@]}" pacman -S --needed)
      (( YES )) && cmd+=(--noconfirm)
      cmd+=(-- "${pkgs[@]}") ;;
    apt)
      cmd=("${ROOT_CMD[@]}" apt-get install)
      (( YES )) && cmd+=(-y)
      cmd+=(-- "${pkgs[@]}") ;;
    dnf)
      cmd=("${ROOT_CMD[@]}" dnf install)
      (( YES )) && cmd+=(-y)
      cmd+=(-- "${pkgs[@]}") ;;
  esac
  "${cmd[@]}"
}

install_aur_package() {
  local pkg=$1 helper=''
  if command -v yay >/dev/null 2>&1; then helper=yay
  elif command -v paru >/dev/null 2>&1; then helper=paru
  else return 1; fi
  if (( EUID == 0 )); then error 'AUR helpers must not run as root'; return 1; fi
  local -a cmd=("$helper" -S --needed)
  (( YES )) && cmd+=(--noconfirm)
  cmd+=(-- "$pkg")
  "${cmd[@]}"
}

make_debian_aliases() {
  [[ $PM == apt ]] || return 0
  local dest="$HOME/.local/bin" name origin
  for name in fd bat; do
    [[ -n ${SELECTED[$name]:-} ]] || continue
    if command -v "$name" >/dev/null 2>&1 || [[ -e $dest/$name || -L $dest/$name ]]; then continue; fi
    case $name in fd) origin=$(command -v fdfind || :) ;; bat) origin=$(command -v batcat || :) ;; esac
    [[ -n $origin ]] || continue
    mkdir -p -- "$dest" || continue
    ln -s -- "$origin" "$dest/$name" && info "Created alias: $dest/$name → $origin"
  done
  case :$PATH: in *":$HOME/.local/bin:"*) ;; *) warn "Add $HOME/.local/bin to PATH to use the new fd/bat aliases." ;; esac
}

# All repositories in this mapping are owned by the same account. --latest fetches
# into a fresh, temporary directory; never git-pulls the user's worktree.
latest_repo_name() {
  case $1 in
    cproj) printf 'cproj:root' ;;
    cmdvault) printf 'cmdvault:root' ;;
    nadar) printf 'nadar:root' ;;
    srvpulse) printf 'srvpulse:root' ;;
    gitpublish) printf 'git-publish:main' ;;
    cmedia) printf 'cmedia:root' ;;
    dotfiles-sync) printf 'dotfiles-sync:root' ;;
    clipvault) printf 'Clipvault:root' ;;
    skreensaver) printf 'Skreensaver:root' ;;
    *) return 1 ;;
  esac
}

fetch_latest_personal_source() {
  local id=$1 spec repo branch dir
  spec=$(latest_repo_name "$id") || return 1
  repo=${spec%%:*}
  branch=${spec#*:}
  [[ -n $LATEST_CACHE && -d $LATEST_CACHE ]] || return 1
  dir="$LATEST_CACHE/$id"
  command -v git >/dev/null 2>&1 || { error 'git is required for --latest'; return 1; }
  if [[ ! -d $dir/.git ]]; then
    info "Fetching $id from shS83/$repo ($branch)..." >&2
    git clone --quiet --depth 1 --branch "$branch" "https://github.com/shS83/$repo.git" "$dir" || return 1
  fi
  if [[ $id == srvpulse ]] && ! srvpulse_complete "$dir"; then
    # Until the direct-target release reaches root, use the tested fix.
    info 'SRVPULSE root lacks direct targets or GUI files. Fetching fix/srvpulse-ssh-gui.' >&2
    git -C "$dir" fetch --quiet --depth 1 origin refs/heads/fix/srvpulse-ssh-gui || return 1
    git -C "$dir" checkout --quiet --detach FETCH_HEAD || return 1
    srvpulse_complete "$dir" || { error 'Incomplete SRVPULSE source'; return 1; }
  fi
  local sha
  sha=$(git -C "$dir" rev-parse --short=12 HEAD) || return 1
  info "GitHub snapshot: shS83/$repo @ $sha" >&2
  printf '%s' "$dir"
}

source_for_install() {
  local id=$1
  if [[ -n ${TOOL_SOURCES[$id]:-} ]]; then
    personal_source "$id"
  elif [[ $id == nadar && -f $SCRIPT_DIR/vendor/nadar/nadar ]] && (( LATEST )); then
    local latest_nadar
    latest_nadar=$(fetch_latest_personal_source "$id") || return 1
    if [[ -f $latest_nadar/nadar-remote-watch.timer && -f $latest_nadar/nadar-remote-watch.service ]] &&
       grep -Fq 'REMOTE_WATCH_PORTS)' "$latest_nadar/nadar"; then
      printf '%s' "$latest_nadar"
    else
      warn 'NADAR upstream lacks the bundled configuration support. Using vendor/nadar.' >&2
      printf '%s' "$SCRIPT_DIR/vendor/nadar"
    fi
  elif [[ $id == taskman ]]; then
    personal_source "$id"
  elif [[ $id == musik ]]; then
    personal_source "$id"
  elif (( LATEST )); then
    fetch_latest_personal_source "$id"
  elif [[ $id == srvpulse ]]; then
    personal_source "$id" || fetch_latest_personal_source "$id"
  elif [[ $id == skreensaver ]]; then
    local sk_source
    if sk_source=$(personal_source "$id") && [[ -s $sk_source/VERSION ]]; then
      printf '%s' "$sk_source"
    else
      fetch_latest_personal_source "$id"
    fi
  elif [[ $id == clipvault || $id == cmdvault ]]; then
    local source
    if ! source=$(personal_source "$id"); then
      fetch_latest_personal_source "$id"
    elif [[ $id == clipvault && $source == "$SCRIPT_DIR/vendor/clipvault" && ! -f $source/database.py ]] || \
         [[ $id == cmdvault && $source == "$SCRIPT_DIR/vendor/cmdvault" && ! -f $source/cmdvault ]]; then
      fetch_latest_personal_source "$id"
    else
      printf '%s' "$source"
    fi
  else
    personal_source "$id"
  fi
}

# Local/personal tool installation never needs root. Bundled sources are versioned
# within this repository; custom sources must be explicitly supplied by the user.
install_personal_tool() {
  local id=$1 src=$2 bindir="$HOME/.local/bin"
  mkdir -p -- "$bindir" || return 1
  case $id in
    skreensaver)
      [[ -d $src && -f $src/CMakeLists.txt && -f $src/src/main.cpp &&
         -f $src/assets/skreensaver.png && -d $src/shaders ]] || {
        error 'Skreensaver source requires CMakeLists.txt, src/main.cpp, assets/skreensaver.png and shaders/'; return 1;
      }
      local skreensaver_data="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/skreensaver"
      local skreensaver_build="$LATEST_CACHE/sk-build"
      local -a sk_options=()
      if [[ -s $src/VERSION ]]; then
        info "Building Skreensaver $(head -n1 "$src/VERSION") from $src"
      fi
      if [[ $PM == apt ]] && grep -q 'find_package(SDL3' "$src/CMakeLists.txt" &&
         ! pkg-config --exists sdl3 && ! package_installed libsdl3-dev && [[ -z ${SDL3_DIR:-} ]]; then
        local prefix="$skreensaver_data/sdl3-3.2.28"
        if [[ ! -s $prefix/lib/cmake/SDL3/SDL3Config.cmake ]]; then
          info 'Building private SDL3 for Skreensaver gamepad support...'
          git clone --depth 1 --branch release-3.2.28 https://github.com/libsdl-org/SDL.git "$LATEST_CACHE/SDL" || return 1
          [[ $(git -C "$LATEST_CACHE/SDL" rev-parse HEAD) == 7f3ae3d57459e59943a4ecfefc8f6277ec6bf540 ]] || return 1
          cmake -S "$LATEST_CACHE/SDL" -B "$LATEST_CACHE/sdl-build" \
            -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_INSTALL_LIBDIR=lib \
            -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF \
            -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_X11=OFF -DSDL_WAYLAND=OFF || return 1
          cmake --build "$LATEST_CACHE/sdl-build" --parallel 2 || return 1
          cmake --install "$LATEST_CACHE/sdl-build" || return 1
        fi
        sk_options+=("-DSDL3_DIR=$prefix/lib/cmake/SDL3")
      fi
      if [[ $PM == apt ]] && grep -q 'SKREENSAVER_REQUIRE_PROJECTM' "$src/CMakeLists.txt"; then
        sk_options+=(-DSKREENSAVER_REQUIRE_PROJECTM=ON -DSKREENSAVER_MILKDROP=ON)
        local pm="$skreensaver_data/projectM-4.1.6"
        local pm_src="$LATEST_CACHE/projectM" pm_build="$LATEST_CACHE/pm-build"
        local pm_commit=3158ee615eaafd93a8912b5f6dd84a9c47b2e00a
        if pkg-config --atleast-version=4.0 projectM-4; then
          pm=$(pkg-config --variable=prefix projectM-4) || return 1
          sk_options+=("-DCMAKE_PREFIX_PATH=$pm" "-DCMAKE_INSTALL_RPATH=$(pkg-config --variable=libdir projectM-4)")
        else
          if [[ ! -s $pm/include/projectM-4/projectM.h || ! -s $pm/lib/libprojectM-4.so || ! -f $pm/.complete ]]; then
            info 'Building projectM 4.1.6 for MilkDrop...'
            git clone --depth 1 --branch v4.1.6 https://github.com/projectM-visualizer/projectm.git "$pm_src" || return 1
            if [[ $(git -C "$pm_src" rev-parse HEAD) != "$pm_commit" ]]; then
              error 'Unexpected projectM revision'
              return 1
            fi
            git -C "$pm_src" submodule update --init --recursive || return 1
            cmake -S "$pm_src" -B "$pm_build" -DCMAKE_BUILD_TYPE=Release \
              -DCMAKE_INSTALL_PREFIX="$pm" -DCMAKE_INSTALL_LIBDIR=lib \
              -DBUILD_SHARED_LIBS=ON -DENABLE_INSTALL=ON -DENABLE_SYSTEM_PROJECTM_EVAL=OFF \
              -DENABLE_PLAYLIST=OFF -DENABLE_SDL_UI=OFF -DBUILD_TESTING=OFF || return 1
            cmake --build "$pm_build" --parallel 2 || return 1
            cmake --install "$pm_build" || return 1
            [[ -s $pm/include/projectM-4/projectM.h && -s $pm/lib/libprojectM-4.so ]] || {
              error 'projectM installation is missing its header or shared library'
              return 1
            }
            touch "$pm/.complete" || return 1
          fi
          sk_options+=("-DPROJECTM_INCLUDE_DIR=$pm/include" "-DPROJECTM_LIBRARY=$pm/lib/libprojectM-4.so"
                      "-DCMAKE_INSTALL_RPATH=$pm/lib")
        fi
      fi
      mkdir -p -- "$skreensaver_data" || return 1
      cmake -S "$src" -B "$skreensaver_build" "${sk_options[@]}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$HOME/.local" \
        -DCMAKE_INSTALL_BINDIR=bin \
        -DCMAKE_INSTALL_DATADIR=share || return 1
      cmake --build "$skreensaver_build" --parallel 2 || return 1
      cmake --install "$skreensaver_build" || return 1
      [[ -x $bindir/skreensaver ]] || { error 'Skreensaver build did not install ~/.local/bin/skreensaver'; return 1; }
      info 'Skreensaver installed; launch from the app menu or with skreensaver.'
      ;;
    taskman)
      [[ -d $src && -f $src/CMakeLists.txt && -f $src/neon.cpp && -f $src/main.cpp && -f $src/logo.png ]] || {
        error 'Taskman source requires CMakeLists.txt, main.cpp, neon.cpp and logo.png'; return 1;
      }
      local taskman_data="$HOME/.local/share/linux-essentials/taskman"
      local taskman_build="$taskman_data/build"
      mkdir -p -- "$taskman_data" || return 1
      cmake -S "$src" -B "$taskman_build" -DCMAKE_BUILD_TYPE=Release || return 1
      cmake --build "$taskman_build" --parallel 2 || return 1
      [[ -x $taskman_build/taskman && -x $taskman_build/taskman-cli && -s $taskman_build/logo.png ]] || {
        error 'Taskman build did not produce both executables and logo.png'; return 1;
      }
      bash "$SCRIPT_DIR/vendor/taskman/setup-db.sh" || return 1
      install -Dm755 -- "$taskman_build/taskman" "$bindir/taskman" || return 1
      install -Dm755 -- "$taskman_build/taskman-cli" "$bindir/taskman-cli" || return 1
      info 'Taskman installed: taskman (Neon TUI) and taskman-cli (legacy CLI).'
      ;;
    musik)
      [[ -d $src && -f $src/musik.py && -f $src/pyproject.toml && -f $src/uv.lock && -d $src/musik ]] || {
        error 'MusiK source requires musik.py, pyproject.toml, uv.lock and the musik package'; return 1;
      }
      command -v uv >/dev/null 2>&1 || { error 'MusiK requires uv'; return 1; }
      local musik_app="$HOME/.local/share/linux-essentials/musik"
      mkdir -p -- "$musik_app" || return 1
      for file in musik.py pyproject.toml uv.lock; do
        install -Dm644 -- "$src/$file" "$musik_app/$file" || return 1
      done
      cp -a -- "$src/musik" "$musik_app/" || return 1
      [[ ! -d $src/shaders ]] || cp -a -- "$src/shaders" "$musik_app/" || return 1
      [[ ! -f $src/MusiK-logo.png ]] || install -Dm644 -- "$src/MusiK-logo.png" "$musik_app/MusiK-logo.png" || return 1
      uv sync --project "$musik_app" --frozen --no-install-project || return 1
      [[ -x $musik_app/.venv/bin/python ]] || { error 'MusiK uv environment was not created'; return 1; }
      printf '#!/usr/bin/env bash\napp="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/musik"\nexec "$app/.venv/bin/python" "$app/musik.py" "$@"\n' > "$bindir/musik" || return 1
      chmod 755 -- "$bindir/musik" || return 1
      info 'MusiK installed; launch with musik.'
      ;;
    cproj)
      [[ -d $src && -f $src/cproj && -f $src/shell/cproj.bash ]] || {
        error 'CPROJ source requires cproj and shell/cproj.bash'; return 1;
      }
      install -Dm755 -- "$src/cproj" "$bindir/cproj" || return 1
      install -Dm644 -- "$src/shell/cproj.bash" "$HOME/.config/cproj/cproj.bash" || return 1
      if [[ ! -e $HOME/.config/cproj/cproj.conf && -f $src/cproj.conf ]]; then
        install -Dm600 -- "$src/cproj.conf" "$HOME/.config/cproj/cproj.conf" || return 1
      fi
      if (( SHELL_INTEGRATION )); then
        local line='source "$HOME/.config/cproj/cproj.bash"'
        touch -- "$HOME/.bashrc" || return 1
        if ! grep -Fxq -- "$line" "$HOME/.bashrc"; then
          cp -p -- "$HOME/.bashrc" "$HOME/.bashrc.cproj-backup-$(date +%Y%m%d%H%M%S)" || return 1
          printf '\n# CPROJ: project teleportation and automatic venv activation\n%s\n' "$line" >> "$HOME/.bashrc" || return 1
        fi
      else
        warn 'CPROJ: to enable cd/venv in this Bash shell, source ~/.config/cproj/cproj.bash in ~/.bashrc (or use --shell-integration).'
      fi
      ;;
    nadar)
      [[ -d $src && -f $src/nadar && -f $src/nadar.service && -f $src/nadar-remote-watch.timer && -f $src/nadar-remote-watch.service ]] || {
        error 'NADAR source is missing the executable or systemd units'; return 1;
      }
      grep -Fq 'REMOTE_WATCH_PORTS)' "$src/nadar" || {
        error 'NADAR source is incompatible with the bundled configuration. Use the complete vendor/nadar package.'
        return 1
      }
      install -Dm755 -- "$src/nadar" "$bindir/nadar" || return 1
      for unit in nadar.service nadar-remote-watch.service nadar-remote-watch.timer; do
        install -Dm644 -- "$src/$unit" "$HOME/.config/systemd/user/$unit" || return 1
      done
      if [[ ! -e $HOME/.config/nadar/nadar.conf && -f $src/nadar.conf ]]; then
        install -Dm600 -- "$src/nadar.conf" "$HOME/.config/nadar/nadar.conf" || return 1
      fi
      if command -v systemctl >/dev/null 2>&1 && [[ -n ${XDG_RUNTIME_DIR:-} ]]; then
        systemctl --user daemon-reload || warn 'NADAR: could not reload the user systemd manager'
        if (( ENABLE_SERVICES )); then
          systemctl --user enable --now nadar.service nadar-remote-watch.timer || return 1
        fi
      elif (( ENABLE_SERVICES )); then
        warn 'NADAR: no active user systemd manager; units installed but not enabled.'
      fi
      ;;
    cmedia)
      # The checked-in vendor component is a patch/installer, NOT a copy of
      # the user's cmedia source. Preserve the original source layout and
      # install the proper Python console entry point using uv tool.
      local cmedia_installer="$SCRIPT_DIR/vendor/cmedia/install.sh"
      [[ -f $cmedia_installer && -f $SCRIPT_DIR/vendor/cmedia/patch_cmedia.py ]] || {
        error 'The bundled cmedia patch installer is missing'; return 1;
      }
      if [[ $src == "$SCRIPT_DIR/vendor/cmedia" && -f $src/upstream/src/cmedia/app.py ]]; then
        # The patcher edits its input. Keep the bundled snapshot pristine.
        (
          project=$(mktemp -d) || exit 1
          trap 'rm -rf -- "$project"' EXIT
          cp -a -- "$src/upstream/." "$project/" || exit 1
          bash "$cmedia_installer" "$project"
        ) || return 1
      elif [[ $src == "$SCRIPT_DIR/vendor/cmedia" ]]; then
        bash "$cmedia_installer" || return 1
      else
        [[ -d $src && -f $src/src/cmedia/app.py && -f $src/pyproject.toml ]] || {
          error 'Cmedia source must contain src/cmedia/app.py and pyproject.toml'; return 1;
        }
        bash "$cmedia_installer" "$src" || return 1
      fi
      ;;
    gitpublish)
      local file=$src
      if [[ -d $src ]]; then file="$src/gitpublish"; fi
      [[ -f $file ]] || { error 'GitPublish source requires a gitpublish script'; return 1; }
      bash -n "$file" || { error 'GitPublish has invalid Bash syntax'; return 1; }
      install -Dm755 -- "$file" "$bindir/gitpublish" || return 1
      ;;
    dotfiles-sync)
      [[ -f $src/dotfiles-sync && -f $src/dotfiles-sync.service && -f $src/dotfiles-sync.timer ]] || {
        error 'dotfiles-sync source is incomplete'; return 1;
      }
      # Always install an independent file, never a symlink to the development
      # checkout. Remove an old symlink first to avoid following it into source.
      [[ ! -L $bindir/dotfiles-sync ]] || rm -- "$bindir/dotfiles-sync" || return 1
      install -Dm755 -- "$src/dotfiles-sync" "$bindir/dotfiles-sync" || return 1
      for unit in dotfiles-sync.service dotfiles-sync.timer; do
        install -Dm644 -- "$src/$unit" "$HOME/.config/systemd/user/$unit" || return 1
      done
      # Normalize older service units; newer upstream already uses this path.
      sed -i 's|^ExecStart=/Tools/dotfiles-sync$|ExecStart=%h/.local/bin/dotfiles-sync|' \
        "$HOME/.config/systemd/user/dotfiles-sync.service" || return 1
      if [[ ! -e $HOME/.dotfiles-sync && -f $src/.dotfiles-sync ]]; then
        install -Dm600 -- "$SCRIPT_DIR/vendor/dotfiles-sync/.dotfiles-sync" "$HOME/.dotfiles-sync" || return 1
      fi
      # Initialize a machine-specific local bare repo only when absent.
      # No home-directory files are staged, and no GitHub repository is created.
      local df_host df_repo
      df_host=$(uname -n)
      df_host=${df_host%%.*}
      df_repo="$HOME/.dotfiles-sync-${df_host}.git"
      if [[ ! -e $df_repo ]]; then
        git init --bare --initial-branch=main "$df_repo" || return 1
        git --git-dir="$df_repo" config status.showUntrackedFiles no || return 1
      elif [[ $(git --git-dir="$df_repo" rev-parse --is-bare-repository 2>/dev/null || :) != true ]]; then
        error "dotfiles-sync: $df_repo exists but is not a bare Git repo"; return 1
      fi
      if command -v systemctl >/dev/null 2>&1 && [[ -n ${XDG_RUNTIME_DIR:-} ]]; then
        systemctl --user daemon-reload || warn 'dotfiles-sync: user systemd reload unavailable'
        if (( ENABLE_SERVICES )); then
          systemctl --user enable --now dotfiles-sync.timer || return 1
        fi
      elif (( ENABLE_SERVICES )); then
        warn 'dotfiles-sync: no active user systemd manager; timer not enabled'
      fi
      ;;
    clipvault)
      # Use the upstream installer for database dependencies and schema. The
      # existing Linux Essentials GUI installer still handles its own overlay.
      if [[ ! -f $src/install.sh ]]; then
        error 'Clipvault checkout is missing install.sh; update ~/Code/Clipvault (git pull --ff-only) or use --latest'
        return 1
      fi
      local -a cv_args=(--db-only)
      (( ! YES )) || cv_args+=(--yes)
      bash "$src/install.sh" "${cv_args[@]}" || return 1
      install_clipvault "$src" || return 1
      ;;
    srvpulse|cmdvault)
      if [[ $id == cmdvault && -f $src/install.sh && -f $src/src/visuals/picker.py && -f $src/cmdvault ]]; then
        # Do not use a single-script install: the complete CmdVault app is needed.
        # If an older checkout has no logo, stage a temporary copy with the
        # verified GitHub PNG bundled under vendor/cmdvault. Never touch ~/Code.
        local cmd_source="$src" staged_cmdvault=''
        if [[ ! -s $src/cmdvault.png ]]; then
          staged_cmdvault=$(mktemp -d "${TMPDIR:-/tmp}/cmdvault-install.XXXXXXXX") || return 1
          if ! (cd -- "$src" && tar --exclude='./.git' --exclude='./.venv' \
                    --exclude='./__pycache__' -cf - .) | tar -xf - -C "$staged_cmdvault"; then
            rm -rf -- "$staged_cmdvault"; error 'CmdVault staging failed'; return 1
          fi
          install -Dm644 -- "$SCRIPT_DIR/vendor/cmdvault/cmdvault.png" "$staged_cmdvault/cmdvault.png" || {
            rm -rf -- "$staged_cmdvault"; return 1;
          }
          cmd_source="$staged_cmdvault"
          info 'CmdVault: restored missing logo from the bundled verified PNG'
        fi
        local cmd_status=0
        bash "$cmd_source/install.sh" || cmd_status=$?
        [[ -z $staged_cmdvault ]] || rm -rf -- "$staged_cmdvault"
        (( cmd_status == 0 )) || return "$cmd_status"
        # Installer uses the original repository's PNG when available and
        # falls back to the bundled byte-for-byte GitHub asset otherwise.
        [[ -s ${XDG_DATA_HOME:-$HOME/.local/share}/cmdvault/app/cmdvault.png ]] || {
          error 'CmdVault installation completed without cmdvault.png'; return 1;
        }
      elif [[ -d $src && -f $src/pyproject.toml ]]; then
        install_python_tool "$id" "$src" || return 1
      elif [[ $id == cmdvault ]]; then
        local file=$src
        if [[ -d $src ]]; then
          if [[ -f $src/cmdvault ]]; then file=$src/cmdvault
          elif [[ -f $src/cmdvault.py ]]; then file=$src/cmdvault.py
          else error 'CmdVault source requires cmdvault, cmdvault.py or pyproject.toml'; return 1
          fi
        fi
        [[ -f $file ]] || { error 'CmdVault source is not a regular file'; return 1; }
        if [[ $file == *.py ]] && [[ $(head -c 2 -- "$file") != '#!' ]]; then
          local data_dir="$HOME/.local/share/linux-essentials/cmdvault"
          install -Dm644 -- "$file" "$data_dir/cmdvault.py" || return 1
          printf '#!/usr/bin/env bash\nexec python3 %q "$@"\n' "$data_dir/cmdvault.py" > "$bindir/cmdvault" || return 1
          chmod 755 "$bindir/cmdvault" || return 1
        else
          install -Dm755 -- "$file" "$bindir/cmdvault" || return 1
        fi
      else
        error 'SRVPULSE requires a Python project with pyproject.toml'; return 1
      fi
      ;;
  esac
  case :$PATH: in *":$bindir:"*) ;; *) warn "Add $bindir to PATH to run personal tools." ;; esac
}

# Isolated Clipvault GUI installation; its PostgreSQL bootstrap is performed
# separately by the upstream install.sh --db-only before this function.
install_clipvault_database_module() {
  local source=$1 target=$2 tmp
  if [[ -f $target ]]; then
    tmp=$(mktemp "${target}.XXXXXXXX") || return 1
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
      error 'Could not preserve the existing Clipvault database.py CONNINFO setting'
      return 1
    fi
    install -Dm644 -- "$tmp" "$target" || { rm -f -- "$tmp"; return 1; }
    rm -f -- "$tmp"
    info 'Clipvault: preserved existing CONNINFO and updated database.py API'
  else
    install -Dm644 -- "$source" "$target" || return 1
  fi
}

install_clipvault() {
  local src=$1 app="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/clipvault/app"
  local f
  [[ -f $src/database.py && -f $src/pyproject.toml && -f $src/clipvault_gui.py ]] || {
    error 'Clipvault needs a complete source checkout; use --latest or --source clipvault=~/Code/Clipvault'
    return 1
  }
  command -v uv >/dev/null 2>&1 || { error 'Clipvault requires uv'; return 1; }
  mkdir -p -- "$app" "$HOME/.local/bin" || return 1
  for f in \
    clipvault.py clipvault_gui.py clipvault_gui_finnish.py clipboard_watcher.py \
    clipboard_capture.py media_store.py database.py database_actions.py \
    security.py syntax.py pyproject.toml uv.lock clipvault.png; do
    [[ -f $src/$f ]] || continue
    if [[ $f == database.py ]]; then
      install_clipvault_database_module "$src/$f" "$app/$f" || return 1
      continue
    fi
    install -Dm644 -- "$src/$f" "$app/$f" || return 1
  done
  if [[ -f $src/uv.lock ]]; then
    uv sync --project "$app" --frozen || return 1
  else
    uv sync --project "$app" || return 1
  fi
  [[ -x $app/.venv/bin/python ]] || { error 'Clipvault environment missing (Python >=3.15 required)'; return 1; }
  cat > "$HOME/.local/bin/clipvault" <<'CLIPVAULT_LAUNCHER'
#!/usr/bin/env bash
set -euo pipefail
app="${XDG_DATA_HOME:-$HOME/.local/share}/linux-essentials/clipvault/app"
if [[ ${1:-} == --cli ]]; then
    shift
    exec "$app/.venv/bin/python" "$app/clipvault.py" "$@"
fi
exec "$app/.venv/bin/python" "$app/clipvault_gui.py" "$@"
CLIPVAULT_LAUNCHER
  chmod 755 -- "$HOME/.local/bin/clipvault" || return 1
  info 'Clipvault installed; PostgreSQL setup completed by upstream installer.'
}

install_python_tool() {
  local id=$1 src=$2 venv="$HOME/.local/share/linux-essentials/venvs/$1"
  command -v python3 >/dev/null 2>&1 || { error 'python3 is required'; return 1; }
  local requirement=$src config="${XDG_CONFIG_HOME:-$HOME/.config}/srvpulse/config.toml"
  if [[ $id == srvpulse ]]; then
    srvpulse_complete "$src" || {
      error 'SRVPULSE requires 0.1.1+ with --show-targets and GUI modules. Use --source srvpulse=/path/to/srvpulse'
      return 1
    }
    requirement="$src[gui]"
  fi
  mkdir -p -- "$(dirname -- "$venv")" || return 1
  if command -v uv >/dev/null 2>&1; then
    uv venv --allow-existing "$venv" || return 1
    if [[ $id == srvpulse ]]; then
      uv pip install --python "$venv/bin/python" --reinstall-package srvpulse -- "$requirement" || return 1
    else
      uv pip install --python "$venv/bin/python" -- "$src" || return 1
    fi
  else
    if [[ ! -x $venv/bin/python ]] || ! "$venv/bin/python" -m pip --version >/dev/null 2>&1; then
      python3 -m venv "$venv" || { error 'python3 -m venv failed; install python3-venv'; return 1; }
    fi
    "$venv/bin/python" -m pip install -- "$requirement" || { error 'pip missing in venv; install python3-pip/venv or uv'; return 1; }
  fi
  [[ -x $venv/bin/$id ]] || { error "Python project did not expose CLI '$id'"; return 1; }
  if [[ $id == srvpulse ]]; then
    "$venv/bin/srvpulse" --help | grep -F -- '--show-targets' >/dev/null &&
      [[ -x $venv/bin/srvpulse-askpass ]] &&
      "$venv/bin/python" -I -c 'from srvpulse import gui_launcher, gui, gui_probe, askpass' &&
      "$venv/bin/srvpulse-gui" --help >/dev/null || {
        error 'SRVPULSE GUI verification failed. Check Qt libraries and the selected checkout.'
        return 1
      }
  fi
  # Replace links themselves, never write through an existing uv tool symlink.
  if [[ $id == srvpulse ]]; then
    local entry
    for entry in srvpulse srvpulse-gui srvpulse-askpass; do
      ln -sfnT -- "$venv/bin/$entry" "$HOME/.local/bin/$entry" || return 1
    done
    "$HOME/.local/bin/srvpulse" --version || return 1
    "$HOME/.local/bin/srvpulse-gui" --version || return 1
    info "Verified CLI and GUI in $HOME/.local/bin"
  else
    printf '#!/usr/bin/env bash\nexec %q "$@"\n' "$venv/bin/$id" > "$HOME/.local/bin/$id" || return 1
    chmod 755 -- "$HOME/.local/bin/$id"
  fi
  if [[ $id == srvpulse && ! -e $config ]]; then
    if [[ -f $src/config.example.toml ]]; then
      install -Dm600 -- "$src/config.example.toml" "$config" || return 1
    else
      warn 'SRVPULSE: no config.example.toml in custom source; run srvpulse --init-config.'
    fi
  fi
}

run_install() {
  local -a repo_packages=() aur_packages=() failures=()
  local tool pkg status source
  local use_pipx=0
  for tool in "${TOOLS[@]}"; do
    [[ -n ${SELECTED[$tool]:-} ]] || continue
    pkg=${PACKAGE[$tool]}; status=${STATUS[$tool]}
    if is_personal_tool "$tool"; then continue; fi
    case $status in
      'via pipx')
        use_pipx=1
        command -v pipx >/dev/null 2>&1 || repo_packages+=(pipx)
        ;;
      missing) repo_packages+=("$pkg") ;;
      'AUR pending') aur_packages+=("${pkg#AUR:}") ;;
      unavailable|'AUR skipped') warn "Skipping $tool ($status; package: $pkg)" ;;
    esac
  done
  if (( DRY_RUN )); then
    info 'DRY RUN: no changes will be made.'
    if [[ -n ${SELECTED[taskman]:-} && -z ${TASKMAN_DATABASE_URL:-} &&
          ( ${STATUS[taskman]} != installed || $UPGRADE_TOOLS == 1 ) ]]; then
      info "Taskman: create missing local PostgreSQL login $(id -un) and database taskman via sudo."
    fi
    (( ! use_pipx )) || info 'User install: pipx install uv'
    ((${#repo_packages[@]})) && printf '  Repository install: %s\n' "${repo_packages[*]}"
    ((${#aur_packages[@]})) && printf '  AUR install:        %s\n' "${aur_packages[*]}"
    for tool in "${PERSONAL_TOOLS[@]}"; do
      [[ -n ${SELECTED[$tool]:-} ]] || continue
      if [[ ${STATUS[$tool]} == installed && $UPGRADE_TOOLS != 1 ]]; then
        info "Skipping $tool (already installed). Use --reinstall to update."
        continue
      fi
      if (( LATEST )) && [[ -z ${TOOL_SOURCES[$tool]:-} ]]; then
        printf '  Personal install:   %-12s from GitHub shS83/%s (--latest)\n' "$tool" "$(latest_repo_name "$tool")"
      elif [[ $tool == srvpulse && -z ${TOOL_SOURCES[$tool]:-} ]] && ! personal_source srvpulse >/dev/null; then
        printf '  Personal install:   srvpulse from private GitHub shS83/srvpulse:root (requires Git access)\n'
      elif [[ $tool == skreensaver && -z ${TOOL_SOURCES[$tool]:-} && ! -s $(personal_source skreensaver)/VERSION ]]; then
        printf '  Personal install:   skreensaver from GitHub shS83/Skreensaver:root\n'
      elif [[ $tool == clipvault && -z ${TOOL_SOURCES[$tool]:-} ]] &&
           [[ $(personal_source "$tool" || :) == "$SCRIPT_DIR/vendor/clipvault" ]]; then
        printf '  Personal install:   %-12s from bundled ClipVault source\n' "$tool"
      elif source=$(personal_source "$tool"); then
        printf '  Personal install:   %-12s from %s\n' "$tool" "$source"
      else
        printf '  Personal missing:   %-12s (provide --source %s=DIR)\n' "$tool" "$tool"
      fi
    done
    return 0
  fi
  if (( ${#repo_packages[@]} )); then
    sudo_prefix
    info "Installing ${#repo_packages[@]} repository packages via $PM..."
    if ! install_repo_packages "${repo_packages[@]}"; then
      warn 'Batch installation failed. Retrying individually to identify problem packages.'
      for pkg in "${repo_packages[@]}"; do
        info "  ↓ $pkg"
        if ! install_repo_packages "$pkg"; then
          failures+=("$pkg")
          error "Install failed: $pkg"
        fi
      done
    fi
  fi
  for pkg in "${aur_packages[@]}"; do
    info "  ↓ AUR:$pkg"
    if ! install_aur_package "$pkg"; then
      failures+=("AUR:$pkg")
      error "AUR install failed: $pkg"
    fi
  done
  make_debian_aliases
  if (( use_pipx )) && ! command -v uv >/dev/null 2>&1; then
    info 'Installing uv from PyPI via pipx for the current user...'
    if ! pipx install uv || ! uv --version; then
      error 'uv installation failed. Check pipx and PATH before retrying.'
      failures+=("uv:pipx")
    fi
  fi
  if (( LATEST )) || [[ -n ${SELECTED[clipvault]:-}${SELECTED[skreensaver]:-}${SELECTED[srvpulse]:-} ]]; then
    LATEST_CACHE=$(mktemp -d "${TMPDIR:-/tmp}/linux-essentials-latest.XXXXXXXX") || return 1
    trap '[[ -z ${LATEST_CACHE:-} ]] || rm -rf -- "$LATEST_CACHE"' EXIT
  fi
  for tool in "${PERSONAL_TOOLS[@]}"; do
    [[ -n ${SELECTED[$tool]:-} ]] || continue
    if [[ ${STATUS[$tool]} == installed && $UPGRADE_TOOLS != 1 ]] && \
       ! { [[ $tool == cproj && $SHELL_INTEGRATION == 1 ]] || [[ $tool == nadar && $ENABLE_SERVICES == 1 ]]; }; then
      info "Skipping $tool (already installed). Use --reinstall to update."
      continue
    fi
    case $tool in
      cmedia|clipvault|musik)
        if ! command -v uv >/dev/null 2>&1; then
          error "Skipping $tool: uv is not on PATH."
          failures+=("$tool:uv")
          continue
        fi ;;
    esac
    if ! source=$(source_for_install "$tool"); then
      failures+=("$tool:source")
      error "Source for $tool is missing; use --source $tool=/path/to/project (or add vendor/$tool)."
      continue
    fi
    info "Installing personal tool $tool from $source..."
    if ! install_personal_tool "$tool" "$source"; then
      failures+=("$tool:install")
      error "Personal tool installation failed: $tool"
    fi
  done
  refresh_status
  show_summary
  if (( ${#failures[@]} )); then
    error "${#failures[@]} package(s) failed: ${failures[*]}"
    return 1
  fi
  info 'Installation completed. Existing user configuration was preserved (except any requested shell integration).'
}

main() {
  setup_colors
  parse_args "$@"
  detect_os
  case $PM in
    apt) TOOLS+=(libsdl3-dev libsdl2-2.0-0 libxcb1-dev) ;;
    pacman) TOOLS+=(sdl3) ;;
    dnf) TOOLS+=(SDL3-devel) ;;
  esac
  local dep
  for dep in "${TOOLS[@]}"; do KNOWN[$dep]=1; done
  if [[ $PM == apt ]]; then
    export PATH="$PATH:${PIPX_BIN_DIR:-$HOME/.local/bin}"
    TOOLS+=(python3-venv)
    KNOWN[python3-venv]=1
  fi
  refresh_status
  show_banner
  if [[ -n $EXPORT_FILE ]]; then export_tools "$EXPORT_FILE"; return; fi
  if (( SHOW_ALL )); then PROFILE=catalog; show_summary 1; return; fi
  if [[ -n $FROM_FILE ]]; then PROFILE=import; import_tools "$FROM_FILE"
  elif [[ -n $PROFILE ]]; then select_profile "$PROFILE"
  else prompt_profile
  fi
  resolve_dependencies
  show_summary
  if [[ -n ${SELECTED[skreensaver]:-} ]]; then
    if [[ -z ${TOOL_SOURCES[skreensaver]:-} ]] && { (( LATEST )) || [[ ! -s $(personal_source skreensaver)/VERSION ]]; }; then
      info 'Skreensaver source: GitHub shS83/Skreensaver (root)'
    fi
    if [[ $PM == apt ]] && ! pkg-config --atleast-version=4.0 projectM-4 2>/dev/null; then
      info 'MilkDrop: use a private projectM 4.1.6 build (download once from GitHub).'
    fi
    if [[ $PM == apt ]] && ! package_available libsdl3-dev; then
      info 'If SDL3 is missing, build it privately from libsdl-org/SDL release-3.2.28.'
    fi
  fi
  (( SUMMARY_ONLY )) && return 0
  confirm_install
  resolve_dependencies
  run_install
}
main "$@"
