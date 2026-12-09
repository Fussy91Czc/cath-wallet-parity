#!/usr/bin/env python3
"""Mirror the exact rebuilt Windows preview only after verified normal GUI QA.

This program is for the separate release workflow, never the wallet/GUI runner.
It does not execute downloaded native code. --publish is an explicit GitHub
mutation: it creates a fresh tag and a draft, uploads three verified assets,
then publishes a prerelease with make_latest=false. No object is overwritten.
"""
from __future__ import annotations

import argparse
import io
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request
import zipfile

from cath_windows_release_gate import (
    GateError, LICENSE_NAME, LICENSE_SHA, PACKAGE, PACKAGE_SHA, PACKAGE_SIZE,
    QA_DIRECTORY, QA_WORKFLOW, REPOSITORY, SCREENSHOTS, STABLE_TAG, SUMS_NAME,
    TAG, need, read_bounded, sha256, verify_local,
)

API = "https://api.github.com"
UPLOADS = "https://uploads.github.com"
REPO_API = "/repos/" + REPOSITORY
RELEASE_BRANCH = "refs/heads/windows-1.0.33-release"
RELEASE_WORKFLOW = ".github/workflows/windows-1.0.33-release.yml"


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
                   "X-GitHub-Api-Version": "2026-03-10", "User-Agent": "CATH-Windows-preview-mirror"}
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

    def result_archive(self, artifact_id):
        path = REPO_API + "/actions/artifacts/" + str(artifact_id) + "/zip"
        request = urllib.request.Request(API + path, headers={
            "Authorization": "Bearer " + self.token, "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2026-03-10", "User-Agent": "CATH-Windows-preview-mirror"})
        try:
            with OPENER.open(request, timeout=60) as response:
                need(response.status == 200, "Unexpected artifact archive status")
                return bounded_response(response, 50 * 1024 * 1024)
        except urllib.error.HTTPError as error:
            need(error.code == 302, "Result artifact download failed")
            location = error.headers.get("Location", "")
        parsed = urllib.parse.urlsplit(location)
        # A GitHub-authenticated redirect supplies a short-lived URL. Never
        # forward the repository token to cloud storage or print that URL.
        host = parsed.hostname or ""
        need(parsed.scheme == "https" and parsed.username is None and parsed.password is None
             and parsed.port in (None, 443)
             and (host.endswith(".blob.core.windows.net") or host.endswith(".actions.githubusercontent.com")),
             "Unexpected result-artifact storage origin")
        with OPENER.open(urllib.request.Request(location), timeout=60) as response:
            need(response.status == 200, "Result artifact storage did not return 200")
            return bounded_response(response, 50 * 1024 * 1024)


def bounded_response(response, maximum):
    payload = response.read(maximum + 1)
    need(len(payload) <= maximum, "Download exceeds its allowed size")
    return payload


def validate_actions_evidence(api, manifest, root):
    expected = manifest["runtime_qa"]["actions"]
    run_id, attempt = str(expected["run_id"]), str(expected["attempt"])
    run = api.request("GET", REPO_API + "/actions/runs/" + run_id + "/attempts/" + attempt)
    need(str(run["id"]) == run_id and str(run["run_attempt"]) == attempt
         and run["head_sha"] == expected["head_sha"]
         and run["repository"]["full_name"] == REPOSITORY
         and run["head_repository"]["full_name"] == REPOSITORY,
         "Actions run, attempt, repository or commit differs from reviewed evidence")
    need(run["path"].split("@", 1)[0] == QA_WORKFLOW and run["status"] == "completed"
         and run["conclusion"] == "success", "Actual normal GUI workflow did not finish successfully")
    jobs = api.list_all(REPO_API + "/actions/runs/" + run_id + "/attempts/" + attempt + "/jobs", "jobs")
    normal = [job for job in jobs if job["name"] == "normal-upgrade"]
    need(len(normal) == 1 and normal[0]["conclusion"] == "success", "Normal GUI job is missing or unsuccessful")
    for name in ("Check the desktop and complete HTTPS fixture before private bytes",
                 "Receive and authenticate the exact encrypted candidate",
                 "Run actual normal GUI upgrade with filtered child environments"):
        selected = [step for step in normal[0]["steps"] if step["name"] == name]
        need(len(selected) == 1 and selected[0]["status"] == "completed"
             and selected[0]["conclusion"] == "success", "A required actual GUI workflow step was skipped or failed")
    artifact = api.request("GET", REPO_API + "/actions/artifacts/" + str(expected["results_artifact_id"]))
    need(artifact["name"] == "cath-windows-133-normal-results-" + run_id + "-" + attempt
         and artifact["expired"] is False and artifact["digest"] == "sha256:" + expected["results_artifact_sha256"]
         and str(artifact["workflow_run"]["id"]) == run_id
         and artifact["workflow_run"]["head_sha"] == expected["head_sha"],
         "Actions result artifact does not match the reviewed run")
    archive = api.result_archive(expected["results_artifact_id"])
    need(sha256(archive) == expected["results_artifact_sha256"], "Downloaded Actions artifact digest changed")
    required = {"normal-gui-upgrade.json", "private-delivery.json", *SCREENSHOTS}
    with zipfile.ZipFile(io.BytesIO(archive)) as bundle:
        infos = bundle.infolist()
        need(len(infos) == len(required) and {entry.filename for entry in infos} == required,
             "Unexpected files in actual Actions result artifact")
        need(sum(entry.file_size for entry in infos) <= 50 * 1024 * 1024, "Result artifact expands beyond its bound")
        for entry in infos:
            actual = bundle.read(entry)
            reviewed = read_bounded(root, QA_DIRECTORY + "/" + entry.filename, 16 * 1024 * 1024)
            need(actual == reviewed, "Reviewed evidence differs from the actual successful Actions artifact")


def fetch_public_assets(root, staging):
    need(not staging.exists(), "Release staging already exists; refusing to replace it")
    staging.mkdir(parents=False)
    target = staging / PACKAGE
    url = "https://lajkto.eu/cath/downloads/" + PACKAGE
    with OPENER.open(url, timeout=180) as response, target.open("xb") as output:
        need(response.status == 200 and response.geturl() == url, "Unexpected public ZIP response")
        count = 0
        while chunk := response.read(1024 * 1024):
            count += len(chunk)
            need(count <= PACKAGE_SIZE, "Public ZIP exceeds pinned size")
            output.write(chunk)
    need(target.stat().st_size == PACKAGE_SIZE and sha256(target.read_bytes()) == PACKAGE_SHA,
         "Public ZIP does not match the qualified rebuilt candidate")
    expected_sums = (PACKAGE_SHA + "  " + PACKAGE + "\n").encode("ascii")
    sums_url = "https://lajkto.eu/cath/downloads/" + SUMS_NAME
    with OPENER.open(sums_url, timeout=30) as response:
        need(response.status == 200 and response.geturl() == sums_url, "Unexpected public checksum response")
        need(bounded_response(response, 1024) == expected_sums, "Separate official Windows checksums differ")
    with (staging / SUMS_NAME).open("xb") as handle:
        handle.write(expected_sums)
    license_data = read_bounded(root, "LICENSE")
    need(sha256(license_data) == LICENSE_SHA, "License changed before asset preparation")
    with (staging / LICENSE_NAME).open("xb") as handle:
        handle.write(license_data)
    # Expected ZIP identity remains the independent reviewed constant, never a
    # freshly calculated digest of a file that might have changed after fetch.
    return {
        PACKAGE: {"path": staging / PACKAGE, "size": PACKAGE_SIZE, "sha256": PACKAGE_SHA},
        SUMS_NAME: {"path": staging / SUMS_NAME, "size": len(expected_sums), "sha256": sha256(expected_sums)},
        LICENSE_NAME: {"path": staging / LICENSE_NAME, "size": len(license_data), "sha256": LICENSE_SHA},
    }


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
    return set(names)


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
    validate_actions_evidence(api, manifest, root)
    assets = fetch_public_assets(root, staging)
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
        "tag_name": TAG, "target_commitish": commit, "name": "CATH Wallet 1.0.33 – Windows x64 preview",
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
                    content_type="application/zip" if name == PACKAGE else "text/plain", upload=True)
    verify_release(api, release_id, commit, assets, draft=True, complete=True)
    need(stable_identity(api) == stable_before, "Stable latest changed while preparing the draft")
    verify_release_branch(api, commit)
    api.request("PATCH", REPO_API + "/releases/" + str(release_id),
                body={"draft": False, "prerelease": True, "make_latest": "false"})
    verify_release(api, release_id, commit, assets, draft=False, complete=True)
    need(stable_identity(api) == stable_before, "Stable latest changed; investigate without automatic rollback")
    print(json.dumps({"published_preview": TAG, "release_id": release_id, "prerelease": True,
                      "make_latest": False, "stable_latest_unchanged": STABLE_TAG,
                      "artifact_sha256": PACKAGE_SHA, "source_feed_modified": False}, indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--repo-root", type=Path, default=Path.cwd())
    parser.add_argument("--staging", type=Path, required=True)
    parser.add_argument("--publish", action="store_true", help="Create the new GitHub tag/release after all evidence gates")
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
