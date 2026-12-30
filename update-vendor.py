#!/usr/bin/env python3
"""Refresh Linux Essentials sources. No installation, staging, commits or pushes."""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
REPOS = dict(cproj="cproj", cmdvault="cmdvault", nadar="nadar",
             srvpulse="srvpulse", gitpublish="git-publish", cmedia="cmedia",
             clipvault="Clipvault", taskman="taskman", musik="MusiK",
             skreensaver="Skreensaver")
REPOS["dotfiles-sync"] = "dotfiles-sync"
# Only these public projects may add paths to the bundle.
EXPAND = {"cmdvault", "cmedia", "musik", "skreensaver"}
KEEP = {".dotfiles-sync", "cproj.conf", "nadar.conf", "config.example.toml"}
REQUIRED = {
    "skreensaver": "VERSION CMakeLists.txt src/main.cpp assets/skreensaver.png skreensaver.desktop.in",
    "cmedia": "pyproject.toml src/cmedia/app.py",
    "cmdvault": "install.sh cmdvault src/visuals/picker.py",
    "musik": "musik.py pyproject.toml uv.lock",
    "taskman": "CMakeLists.txt main.cpp neon.cpp logo.png",
    "cproj": "cproj shell/cproj.bash", "gitpublish": "gitpublish",
    "dotfiles-sync": "dotfiles-sync dotfiles-sync.timer dotfiles-sync.service",
    "clipvault": "clipvault_gui.py clipvault.png", "nadar": "nadar",
    "srvpulse": "pyproject.toml",
}

def git(repo, *args):
    return subprocess.check_output(["git", "-C", str(repo), *args]).decode().strip("\n")

def check_clean():
    if (ROOT / "vendor").is_symlink() or git(ROOT, "status", "--porcelain", "--untracked-files=all", "--", "vendor"):
        raise ValueError("vendor/ sisältää muutoksia tai on linkki. Tarkista git status ensin.")

def allowed(tool, path):
    parts = Path(path).parts
    if any(p.startswith(".") or p in {"build","dist","__pycache__","node_modules"} for p in parts):
        return False
    if path.lower().endswith((".env",".pem",".key",".db",".sqlite",".bak",".pyc",".exe",".zip")):
        return False
    if tool == "skreensaver":
        return parts[0] in {"src","assets","cmake","presets","shaders","phosphene"} or path in REQUIRED[tool].split() or path.startswith("LICENSE")
    return True

def prepare(tool, opts, tmp, changes):
    # The complete private application is installed directly. Even the CLI
    # now contains workstation-specific connection settings.
    if tool == "srvpulse":
        print("srvpulse: ohitetaan julkinen vendor-kopio, asennus suoraan yksityisestä lähteestä")
        return
    name = REPOS[tool]
    ref = opts.sk_ref if tool == "skreensaver" else None
    if opts.code:
        src = opts.code / name
        if not (src / ".git").exists():
            src = opts.code / tool
        if not (src / ".git").exists():
            raise ValueError(f"{name}: paikallista Git-repoa ei löytynyt")
        if git(src, "status", "--porcelain"):
            print(f"{tool}: paikalliset muokkaukset jäävät pois")
        ref = ref or "HEAD"
    else:
        src = tmp / tool
        args = ["git","clone","-q","--no-checkout","--depth","1"]
        if ref:
            args += ["--branch",ref]
        subprocess.run(args + [f"https://github.com/shS83/{name}.git",str(src)],check=True)
        ref = "HEAD"
    sha = git(src, "rev-parse","--verify","--end-of-options",ref+"^{commit}")
    if tool == "nadar":
        entries = set(git(src, "ls-tree", "--name-only", sha).splitlines())
        if not {"nadar-remote-watch.timer", "nadar-remote-watch.service"} <= entries or "REMOTE_WATCH_PORTS)" not in git(src, "show", sha + ":nadar"):
            print("nadar: säilytetään yhteensopiva vendor-versio, lähde ei tue mukana tulevia asetuksia")
            return
    base = Path("vendor") / tool
    if tool == "cmedia":
        base /= "upstream"
    known = {str(Path(p).relative_to(base)) for p in git(ROOT,"ls-files","-z","--",str(base)).split("\0") if p}
    files = {}
    for entry in git(src,"ls-tree","-rz",sha).split("\0"):
        if not entry:
            continue
        meta, path = entry.split("\t",1)
        mode, kind, oid = meta.split()
        if path in KEEP or not (path in known or (tool in EXPAND and allowed(tool,path))):
            continue
        if mode not in ("100644","100755"):
            raise ValueError(f"{tool}/{path}: tarkista linkki tai alimoduuli")
        files[path] = (mode,oid)
    missing = set(REQUIRED[tool].split()) - files.keys()
    if missing:
        raise ValueError(f"{tool}: lähteestä tai sallituista poluista puuttuu {sorted(missing)}")
    stale = known - files.keys() - KEEP
    if stale:
        print(f"{tool}: säilytetään {len(stale)} omaa tai upstreamista poistunutta tiedostoa: {sorted(stale)[:5]}")
    before = len(changes)
    with subprocess.Popen(["git","-C",str(src),"cat-file","--batch"],stdin=subprocess.PIPE,stdout=subprocess.PIPE) as proc:
        for path,(mode,oid) in files.items():
            dest = ROOT / base / path
            if dest.resolve() != dest or (path not in known and dest.exists()):
                raise ValueError(f"Tarkista paikallinen tiedosto tai linkki: {dest}")
            proc.stdin.write((oid+"\n").encode())
            proc.stdin.flush()
            size = int(proc.stdout.readline().split()[2])
            if size >= 100*1024*1024:
                raise ValueError(f"Liian suuri tiedosto: {path}")
            data = proc.stdout.read(size)
            if proc.stdout.read(1) != b"\n" or data.startswith(b"version https://git-lfs.github.com/spec/"):
                raise ValueError(f"Tarkista Git-objekti: {path}")
            perm = int(mode,8) & 0o777
            if dest.is_file() and dest.stat().st_mode & 0o777 == perm and dest.read_bytes() == data:
                continue
            staged = tmp / "new" / base / path
            staged.parent.mkdir(parents=True,exist_ok=True)
            staged.write_bytes(data)
            staged.chmod(perm)
            changes.append((staged,dest))
            if opts.verbose:
                print("  " + str(base / path))
        proc.stdin.close()
    if proc.returncode:
        raise ValueError(f"{tool}: Git-luku epäonnistui")
    print(f"{tool:16} {sha[:12]}  {len(changes)-before} muutosta",flush=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--apply",action="store_true",help="kirjoita muutokset vendor-hakemistoon")
    parser.add_argument("--code",type=Path,help="käytä paikallisten Git-repojen HEAD-committeja")
    parser.add_argument("--sk-ref",help="Skreensaverin haara tai tagi")
    parser.add_argument("-v","--verbose",action="store_true")
    parser.add_argument("tools",nargs="*",help=", ".join(REPOS))
    opts = parser.parse_args()
    tools = list(dict.fromkeys(opts.tools or REPOS))
    if set(tools)-REPOS.keys():
        parser.error("Tuntematon työkalu: "+str(set(tools)-REPOS.keys()))
    check_clean()
    changes = []
    with tempfile.TemporaryDirectory(prefix="le-refresh-",dir=ROOT) as folder:
        tmp = Path(folder)
        for tool in tools:
            prepare(tool,opts,tmp,changes)
        if not opts.apply:
            print(f"Esikatselu: {len(changes)} muutosta. Kirjoita lisäämällä --apply.")
            return
        check_clean()
        undo = []
        try:
            for staged,dest in changes:
                dest.parent.mkdir(parents=True,exist_ok=True)
                backup = None
                if dest.exists():
                    backup = tmp / "old" / dest.relative_to(ROOT)
                    backup.parent.mkdir(parents=True,exist_ok=True)
                    shutil.copy2(dest,backup)
                undo.append((dest,backup))
                os.replace(staged,dest)
        except BaseException:
            for dest,backup in reversed(undo):
                if backup:
                    os.replace(backup,dest)
                else:
                    dest.unlink(missing_ok=True)
            raise
    print(f"{len(changes)} muutosta. Tarkista git status --short ja git diff -- vendor/ ennen julkaisua.")

if __name__ == "__main__":
    try:
        main()
    except (ValueError,OSError,subprocess.CalledProcessError) as exc:
        sys.exit(str(exc))
