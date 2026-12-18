"""Downloads the repositories listed in corpus.json at their pinned commits.

Each goes into its own new folder under evaluation/corpus/ (ignored by git). Only git
is run: nothing from the repositories is built, installed or executed.

usage: python -I fetch_corpus.py
"""
import json
import pathlib
import shutil
import subprocess
import sys

here = pathlib.Path(__file__).resolve().parent
manifest = json.loads((here / "corpus.json").read_text(encoding="utf-8"))
corpus = here / "corpus"


def git(*args, cwd):
    done = subprocess.run(["git", *args], cwd=cwd, capture_output=True, text=True)
    if done.returncode != 0:
        raise RuntimeError(f"git {' '.join(args)} failed: {done.stderr.strip()}")
    return done.stdout.strip()


def fetch(repository):
    target = corpus / repository["name"]
    commit = repository["commit"]
    if (target / ".git").is_dir() and git("rev-parse", "HEAD", cwd=target) == commit:
        print(f"{repository['name']}: already at {commit[:10]}")
        return
    shutil.rmtree(target, ignore_errors=True)
    target.mkdir(parents=True)
    git("init", "-q", cwd=target)
    git("remote", "add", "origin", repository["url"], cwd=target)
    for attempt in range(3):
        try:
            git("fetch", "-q", "--depth", "1", "origin", commit, cwd=target)
            break
        except RuntimeError:
            if attempt == 2:
                raise
    git("-c", "advice.detachedHead=false", "checkout", "-q", "FETCH_HEAD", cwd=target)
    print(f"{repository['name']}: fetched {commit[:10]}")


if __name__ == "__main__":
    corpus.mkdir(exist_ok=True)
    missing = [r["name"] for r in manifest["repositories"] if not r["commit"]]
    if missing:
        sys.exit(f"no commit pinned for: {', '.join(missing)}")
    for repository in manifest["repositories"]:
        fetch(repository)
