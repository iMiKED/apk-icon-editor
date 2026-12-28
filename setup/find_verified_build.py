"""Find a completed master build of the tagged commit, or request a fresh build."""

import json
import re
import subprocess
import sys


def api(path):
    return json.loads(subprocess.check_output(["gh", "api", path], timeout=30))


def find_build(repo, commit, version):
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise ValueError("Expected a full commit SHA")
    prefix = f"apk-icon-editor-reborn-{version}"
    expected = {prefix + suffix for suffix in
                ("-win64", "-linux", "-rpm", "_macos-x86_64", "_macos-arm64")}
    expected.add("SHA256SUMS")
    actions = f"repos/{repo}/actions"
    runs = api(f"{actions}/workflows/build.yml/runs?event=push&branch=master"
               f"&head_sha={commit}&status=success&per_page=10")
    for run in runs["workflow_runs"]:
        if (run["event"] != "push" or run["head_branch"] != "master"
                or run["path"] != ".github/workflows/build.yml"
                or run["head_sha"] != commit or run["status"] != "completed"
                or run["conclusion"] != "success" or run["repository"]["full_name"] != repo
                or run["head_repository"]["full_name"] != repo):
            continue
        # Never combine artifacts from different runs, even for the same commit.
        run_id = int(run["id"])
        data = api(f"{actions}/runs/{run_id}/artifacts")
        items = data["artifacts"]
        if data["total_count"] != len(expected) or {item["name"] for item in items} != expected:
            continue
        if all(not item["expired"] and item["size_in_bytes"] > 0
               and item["workflow_run"]["id"] == run_id
               and item["workflow_run"]["head_sha"] == commit for item in items):
            return run_id
    return None


if __name__ == "__main__":
    try:
        candidate = find_build(*sys.argv[1:])
    except (OSError, subprocess.SubprocessError, json.JSONDecodeError):
        print("Build lookup unavailable; building all packages.", file=sys.stderr)
    else:
        if candidate:
            print(candidate)
