"""Optional REST fallback for build images without the GitHub CLI."""
import json
import os
import re
import sys
import urllib.parse
import urllib.request

BRANCH = re.compile(r"release/yw-v[0-9]+\.[0-9]+\.[0-9]+")
ARTIFACT = re.compile(r"yw-ccache-v1-(windows-msys2|macos-(arm64|x86_64)|android-arm64|arch-x86_64|macos-universal|linux-appimage(-wayland)?)")

def choose(artifacts, fetch_run, current_run):
    eligible = []
    for artifact in artifacts:
        run = artifact.get("workflow_run") or {}
        if artifact.get("expired") is not False or not run.get("repository_id"):
            continue
        if run["repository_id"] != run.get("head_repository_id") or not BRANCH.fullmatch(run.get("head_branch") or ""):
            continue
        if str(run.get("id", "")) == current_run or not str(run.get("id", "")).isdigit() or not str(artifact.get("id", "")).isdigit():
            continue
        eligible.append(artifact)
    for artifact in sorted(eligible, key=lambda a: a.get("created_at") or "", reverse=True)[:12]:
        run_id = artifact["workflow_run"]["id"]
        try:
            run = fetch_run(run_id)
        except Exception:
            continue
        if (run.get("status") == "completed" and run.get("conclusion") == "success"
                and run.get("event") == "push" and BRANCH.fullmatch(run.get("head_branch") or "")
                and run.get("path") == ".github/workflows/yw-release.yml"):
            return run_id
    return None

def main():
    name = sys.argv[1]
    if not ARTIFACT.fullmatch(name):
        return 2
    repo = os.environ["GITHUB_REPOSITORY"]
    token = os.environ["GH_TOKEN"]
    def get(path):
        request = urllib.request.Request("https://api.github.com/repos/" + repo + path,
            headers={"Authorization": "Bearer " + token, "Accept": "application/vnd.github+json",
                     "X-GitHub-Api-Version": "2022-11-28", "User-Agent": "azahar-yw-ci"})
        with urllib.request.urlopen(request, timeout=15) as response:
            return json.load(response)
    try:
        query = urllib.parse.urlencode({"name": name, "per_page": 100})
        artifacts = get("/actions/artifacts?" + query)["artifacts"]
        run_id = choose(artifacts, lambda rid: get("/actions/runs/" + str(rid)), os.getenv("GITHUB_RUN_ID", ""))
        if run_id is not None:
            with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
                output.write(f"run_id={run_id}\n")
            print(f"Cross-release ccache: selected run {run_id} (REST fallback).")
        else:
            print("Cross-release ccache: no successful release seed; cold build.")
    except (OSError, ValueError, KeyError, TypeError):
        print("Cross-release ccache: lookup failed; cold build.")
    return 0

if __name__ == "__main__":
    sys.exit(main())
