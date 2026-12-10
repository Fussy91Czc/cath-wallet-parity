#!/usr/bin/env python3
"""Mirror four exact Linux 1.0.38 packages after archive and actual-upgrade QA.

This program is for the separate release workflow, never the wallet/GUI runner.
It does not execute downloaded native code. --publish is an explicit GitHub
mutation: it creates a fresh tag and a draft, uploads six verified assets,
then publishes a prerelease with make_latest=false. No object is overwritten.
"""
from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

from cath_linux_138_gate import (
    CHANNELS, GateError, LICENSE_NAME, LICENSE_SHA, REPOSITORY, SOURCE_COMMIT, SOURCE_TREE, STABLE_TAG,
    SUMS_NAME, TAG, need, read_bounded, sha256, verify_local,
)

API = "https://api.github.com"
UPLOADS = "https://uploads.github.com"
REPO_API = "/repos/" + REPOSITORY
RELEASE_BRANCH = "refs/heads/linux-1.0.38-release"
RELEASE_WORKFLOW = ".github/workflows/linux-1.0.38-release.yml"


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, request, fp, code, message, headers, new_url):
        return None


OPENER = urllib.request.build_opener(NoRedirect())


class GitHub:
    def __init__(self):
        self.token = os.environ.get("GH_TOKEN")
        need(bool(self.token), "The release-step token is missing")

    def request(self, method, path, body=None, raw=None, content_type=None, missing_ok=False, upload=False):
        need(path.startswith(REPO_API + "/"), "Unexpected GitHub repository API path")
        data = json.dumps(body).encode() if body is not None else raw
        headers = {"Authorization": "Bearer " + self.token, "Accept": "application/vnd.github+json",
                   "X-GitHub-Api-Version": "2026-03-10", "User-Agent": "CATH-Linux-preview-mirror"}
        if data is not None:
            headers["Content-Type"] = content_type or "application/json"
        request = urllib.request.Request((UPLOADS if upload else API) + path, data=data, headers=headers, method=method)
        try:
            with OPENER.open(request, timeout=180) as response:
                payload = response.read(8 * 1024 * 1024 + 1)
                need(len(payload) <= 8 * 1024 * 1024, "GitHub response exceeds the review bound")
                return json.loads(payload)
        except urllib.error.HTTPError as error:
            if missing_ok and error.code == 404:
                return None
            raise GateError("GitHub API request failed (HTTP " + str(error.code) + "); no retry or overwrite") from None

    def list_all(self, path, key=None):
        values = []
        separator = "&" if "?" in path else "?"
        for page in range(1, 101):
            response = self.request("GET", path + separator + "per_page=100&page=" + str(page))
            items = response[key] if key else response
            need(isinstance(items, list), "Unexpected paginated GitHub response")
            values.extend(items)
            if len(items) < 100:
                return values
        raise GateError("GitHub listing exceeds the bound; cannot prove absence")

def bounded_response(response, maximum):
    payload = response.read(maximum + 1)
    need(len(payload) <= maximum, "Download exceeds its allowed size")
    return payload

def verify_source_checkout(api, manifest, root):
    source = manifest["source"]
    original = api.request("GET", REPO_API + "/git/commits/" + source["commit"])
    need(original["sha"] == source["commit"], "Source commit identity differs")
    tree = api.request("GET", REPO_API + "/git/trees/" + original["tree"]["sha"] + "?recursive=1")
    need(tree["truncated"] is False, "Source tree listing is incomplete")
    expected = {(item["path"], item["mode"], item["sha"]) for item in tree["tree"]
                if item["type"] == "blob" and (item["path"].startswith("wallet/android/") or item["path"] == "qa/native/cath-pq-plan-step-137.patch")}
    need(source["files"] == 625 and len(expected) == 626, "Source file inventory changed")
    result = subprocess.run(["git", "ls-tree", "-r", "--full-tree", "HEAD", "wallet/android", "qa/native/cath-pq-plan-step-137.patch"],
                            cwd=root, capture_output=True, text=True, check=True)
    checked_out = set()
    for line in result.stdout.splitlines():
        metadata, path = line.split("\t", 1)
        mode, kind, digest = metadata.split()
        need(kind == "blob", "Unexpected source tree entry")
        checked_out.add((path, mode, digest))
    need(checked_out == expected, "Release checkout source differs from the exact built/tested source")
    subprocess.run(["git", "diff", "--quiet", "HEAD", "--"], cwd=root, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    actual_tree = subprocess.run(["git", "rev-parse", "HEAD:wallet/android"], cwd=root,
                                 capture_output=True, text=True, check=True).stdout.strip()
    need(actual_tree == SOURCE_TREE and source["commit"] == SOURCE_COMMIT,
         "Release checkout GUI tree differs from the exact built source")


def fetch_public_assets(root, staging, manifest):
    need(not staging.exists(), "Release staging already exists; refusing to replace it")
    staging.mkdir(parents=False)
    rows = {row["channel"]: row for row in manifest["artifacts"]}
    assets = {}
    sums = []
    for channel in CHANNELS:
        row = rows[channel]
        name, size, digest, url = row["name"], row["bytes"], row["sha256"], row["public_url"]
        target = staging / name
        with OPENER.open(url, timeout=180) as response, target.open("xb") as output:
            need(response.status == 200 and response.geturl() == url, "Unexpected public package response")
            count = 0
            while chunk := response.read(1024 * 1024):
                count += len(chunk)
                need(count <= size, "Public package exceeds the reviewed size")
                output.write(chunk)
        need(target.stat().st_size == size and sha256(target.read_bytes()) == digest,
             "Public package differs from the qualified exact archive")
        assets[name] = {"path": target, "size": size, "sha256": digest}
        sums.append(digest + "  " + name + "\n")
    expected_sums = "".join(sums).encode("ascii")
    sums_url = "https://lajkto.eu/cath/downloads/" + SUMS_NAME
    with OPENER.open(sums_url, timeout=30) as response:
        need(response.status == 200 and response.geturl() == sums_url, "Unexpected public checksum response")
        need(bounded_response(response, 4096) == expected_sums, "Separate official Linux checksum file differs")
    with (staging / SUMS_NAME).open("xb") as handle:
        handle.write(expected_sums)
    license_data = read_bounded(root, "LICENSE")
    need(sha256(license_data) == LICENSE_SHA, "License changed before asset preparation")
    with (staging / LICENSE_NAME).open("xb") as handle:
        handle.write(license_data)
    assets[SUMS_NAME] = {"path": staging / SUMS_NAME, "size": len(expected_sums), "sha256": sha256(expected_sums)}
    assets[LICENSE_NAME] = {"path": staging / LICENSE_NAME, "size": len(license_data), "sha256": LICENSE_SHA}
    return assets


def stable_identity(api):
    latest = api.request("GET", REPO_API + "/releases/latest")
    need(latest["tag_name"] == STABLE_TAG and latest["prerelease"] is False and latest["draft"] is False,
         "Latest stable release is no longer the expected 1.0.27")
    return latest["id"], latest["tag_name"]


def verify_new_tag(api, commit):
    ref = api.request("GET", REPO_API + "/git/ref/tags/" + TAG)
    need(ref["ref"] == "refs/tags/" + TAG and ref["object"]["type"] == "commit"
         and ref["object"]["sha"] == commit, "Preview tag does not point to this exact workflow commit")


def verify_release_branch(api, commit):
    ref = api.request("GET", REPO_API + "/git/ref/" + RELEASE_BRANCH.removeprefix("refs/"))
    need(ref["ref"] == RELEASE_BRANCH and ref["object"]["type"] == "commit"
         and ref["object"]["sha"] == commit,
         "Release branch advanced or changed; refusing to publish a stale workflow commit")


def verify_release(api, release_id, commit, assets, draft, complete):
    release = api.request("GET", REPO_API + "/releases/" + str(release_id))
    need(release["id"] == release_id and release["tag_name"] == TAG
         and release["draft"] is draft and release["prerelease"] is True,
         "Owned preview release state changed")
    verify_new_tag(api, commit)
    uploaded = api.list_all(REPO_API + "/releases/" + str(release_id) + "/assets")
    names = [entry["name"] for entry in uploaded]
    need(len(names) == len(set(names)) and set(names).issubset(assets), "Unexpected or duplicate preview assets")
    if complete:
        need(set(names) == set(assets), "Preview assets are incomplete")
    for entry in uploaded:
        expected = assets[entry["name"]]
        need(entry["state"] == "uploaded" and entry["size"] == expected["size"]
             and entry["digest"] == "sha256:" + expected["sha256"], "Uploaded preview asset differs from verified bytes")
    return {entry["name"]: entry for entry in uploaded}


def publish(root, staging):
    manifest = verify_local(root)
    need(os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("GITHUB_REPOSITORY") == REPOSITORY
         and os.environ.get("GITHUB_REF") == RELEASE_BRANCH, "Refusing publication outside the dedicated release workflow branch")
    need(os.environ.get("GITHUB_WORKFLOW_REF") == REPOSITORY + "/" + RELEASE_WORKFLOW + "@" + RELEASE_BRANCH,
         "Unexpected publication workflow context")
    commit = os.environ.get("GITHUB_SHA", "")
    need(re.fullmatch(r"[a-f0-9]{40}", commit), "Workflow commit is missing")
    actual_head = subprocess.run(["git", "rev-parse", "HEAD"], cwd=root, capture_output=True, text=True, check=True).stdout.strip()
    need(actual_head == commit, "Checkout is not the exact workflow commit")
    api = GitHub()
    verify_release_branch(api, commit)
    verify_source_checkout(api, manifest, root)
    assets = fetch_public_assets(root, staging, manifest)
    stable_before = stable_identity(api)
    # List includes authenticated drafts; a published-by-tag lookup alone is
    # insufficient. A tag without a release is separately refused.
    existing = api.list_all(REPO_API + "/releases")
    need(not any(release["tag_name"] == TAG for release in existing), "Target release/draft already exists; refusing overwrite")
    need(api.request("GET", REPO_API + "/git/ref/tags/" + TAG, missing_ok=True) is None,
         "Target Git tag already exists; refusing reuse or retargeting")
    need(stable_identity(api) == stable_before, "Stable latest changed before publication")
    verify_release_branch(api, commit)

    # Atomic create-if-absent: a concurrent creator causes an API failure.
    # No force update, replacement, deletion or cleanup of GitHub objects.
    api.request("POST", REPO_API + "/git/refs", body={"ref": "refs/tags/" + TAG, "sha": commit})
    verify_new_tag(api, commit)
    notes = read_bounded(root, manifest["release_notes"]["path"]).decode("utf-8")
    release = api.request("POST", REPO_API + "/releases", body={
        "tag_name": TAG, "target_commitish": commit, "name": "CATH Wallet 1.0.38 – Linux preview",
        "body": notes, "draft": True, "prerelease": True, "make_latest": "false"})
    release_id = release["id"]
    for name, metadata in assets.items():
        uploaded = verify_release(api, release_id, commit, assets, draft=True, complete=False)
        need(name not in uploaded, "Target asset already exists; refusing overwrite")
        payload = metadata["path"].read_bytes()
        need(len(payload) == metadata["size"] and sha256(payload) == metadata["sha256"],
             "Staged asset changed after verification; refusing upload")
        api.request("POST", REPO_API + "/releases/" + str(release_id) + "/assets?" + urllib.parse.urlencode({"name": name}),
                    raw=payload,
                    content_type=("application/vnd.debian.binary-package" if name.endswith(".deb") else
                                  "application/gzip" if name.endswith(".tar.gz") else
                                  "application/octet-stream" if name.endswith(".AppImage") else "text/plain"), upload=True)
    verify_release(api, release_id, commit, assets, draft=True, complete=True)
    need(stable_identity(api) == stable_before, "Stable latest changed while preparing the draft")
    verify_release_branch(api, commit)
    api.request("PATCH", REPO_API + "/releases/" + str(release_id),
                body={"draft": False, "prerelease": True, "make_latest": "false"})
    uploaded = verify_release(api, release_id, commit, assets, draft=False, complete=True)
    need(stable_identity(api) == stable_before, "Stable latest changed; investigate without automatic rollback")
    result = {"schema": "cath-linux-138-publication-v1", "published_preview": TAG,
              "release_id": release_id, "workflow_commit": commit, "source_commit": SOURCE_COMMIT,
              "source_tree": SOURCE_TREE, "prerelease": True, "make_latest": False,
              "stable_latest_unchanged": STABLE_TAG, "source_feed_modified": False,
              "assets": [{"id": row["id"], "name": row["name"], "bytes": row["size"],
                          "sha256": row["digest"].removeprefix("sha256:"),
                          "browser_download_url": row["browser_download_url"]}
                         for row in sorted(uploaded.values(), key=lambda row: row["name"])]}
    with (staging / "publication.json").open("x") as output:
        output.write(json.dumps(result, indent=2) + "\n")
    print(json.dumps(result, indent=2))

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    parser.add_argument("--staging", type=Path, required=True)
    parser.add_argument("--publish", action="store_true", help="Create the new Linux GitHub tag/release after all evidence gates")
    args = parser.parse_args()
    need(args.publish, "Publication requires the dedicated workflow's explicit --publish action")
    publish(args.repo_root.resolve(), args.staging.resolve())


if __name__ == "__main__":
    try:
        main()
    except Exception as error:
        print("BLOCKED:", str(error) if isinstance(error, GateError) else type(error).__name__, file=sys.stderr)
        print("No overwrite/retry is attempted. If creation already began, inspect the owned tag/draft before a new run.", file=sys.stderr)
        raise SystemExit(1)
