#!/usr/bin/env python3
"""Offline failure-path tests for the one-time Linux publication boundary."""
import copy
import importlib.util
import io
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import urllib.parse
import zlib

import cath_linux_134_gate as gate

SPEC = importlib.util.spec_from_file_location("linux_release", Path(__file__).with_name("cath-linux-134-release.py"))
release = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(release)
COMMIT = "a" * 40


def png(width=400, height=300):
    def chunk(name, data):
        return struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress((b"\0" + b"\0\0\0" * width) * height)) + chunk(b"IEND", b""))


class EvidenceTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        (self.root / gate.DIRECTORY).mkdir(parents=True)

    def test_hash_binding_rejects_modified_json(self):
        relative = gate.DIRECTORY + "/review.json"
        data = b'{"status":"passed"}\n'
        (self.root / relative).write_bytes(data)
        ref = {"path": relative, "sha256": gate.sha256(data)}
        self.assertEqual(gate.bound_json(self.root, ref), {"status": "passed"})
        (self.root / relative).write_bytes(b'{"status":"pending"}\n')
        with self.assertRaises(gate.GateError):
            gate.bound_json(self.root, ref)

    def test_evidence_cannot_escape_repository(self):
        with self.assertRaises(gate.GateError):
            gate.read_bounded(self.root, "../other.json")
        with tempfile.TemporaryDirectory() as external:
            outside = Path(external) / "outside.json"
            outside.write_text("{}")
            (self.root / "escape.json").symlink_to(outside)
            with self.assertRaises(gate.GateError):
                gate.read_bounded(self.root, "escape.json")

    def test_stage_receipt_requires_actual_original_log(self):
        logdir = gate.DIRECTORY + "/logs"
        (self.root / logdir).mkdir()
        data = b"6/6 test suites passed\n"
        path = self.root / logdir / "tests.log"
        path.write_bytes(data)
        receipt = {"stages": [{"name": "tests", "exit_code": 0, "log_sha256": gate.sha256(data)}]}
        gate.successful_stages(self.root, receipt, {"tests"}, logdir)
        path.write_bytes(b"tests did not run\n")
        with self.assertRaises(gate.GateError):
            gate.successful_stages(self.root, receipt, {"tests"}, logdir)
        path.write_bytes(data)
        receipt["stages"][0]["exit_code"] = 1
        with self.assertRaises(gate.GateError):
            gate.successful_stages(self.root, receipt, {"tests"}, logdir)

    def test_visual_review_requires_reviewed_exact_original_images(self):
        data = png()
        images = []
        originals = []
        for name in sorted(gate.REQUIRED_IMAGES):
            relative = gate.DIRECTORY + "/" + name
            (self.root / relative).write_bytes(data)
            images.append({"name": name, "path": relative, "sha256": gate.sha256(data), "bytes": len(data),
                           "width": 400, "height": 300, "reviewed": True})
            originals.append({"path": name, "bytes": len(data), "sha256": gate.sha256(data)})
        runtime = {"screenshots": originals, "visual_review": "pending"}
        artifact = {"sha256": "1" * 64}
        review = {"schema": "cath-linux-134-visual-review-v1", "status": "passed", "channel": "ubuntu22",
                  "reviewer": "reviewer", "runtime_receipt_sha256": "2" * 64,
                  "candidate_sha256": artifact["sha256"], "images": images,
                  "conclusions": {"old_update_offer_is_134": True, "new_wallet_unlocked": True,
                                  "unverified_values_not_mislabeled": True}}
        gate.verify_visual(self.root, "ubuntu22", artifact, runtime, "2" * 64, review, "reviewer")
        pending = copy.deepcopy(review)
        pending["status"] = "pending"
        with self.assertRaises(gate.GateError):
            gate.verify_visual(self.root, "ubuntu22", artifact, runtime, "2" * 64, pending, "reviewer")
        (self.root / images[0]["path"]).write_bytes(png(401, 300))
        with self.assertRaises(gate.GateError):
            gate.verify_visual(self.root, "ubuntu22", artifact, runtime, "2" * 64, review, "reviewer")


class FakeGitHub:
    """Deterministic API double; no network or credentials are used."""
    def __init__(self, *, tag_exists=False, draft_exists=False, bad_digest=False, stable_changes=False):
        self.tag = COMMIT if tag_exists else None
        self.prior_draft = draft_exists
        self.bad_digest = bad_digest
        self.stable_changes = stable_changes
        self.created = None
        self.uploaded = []
        self.mutations = []

    def request(self, method, path, body=None, raw=None, **options):
        if method != "GET":
            self.mutations.append((method, path, copy.deepcopy(body)))
        if method == "GET" and path.endswith("/releases/latest"):
            return {"id": 28 if self.stable_changes and len(self.uploaded) == 5 else 27,
                    "tag_name": gate.STABLE_TAG, "prerelease": False, "draft": False}
        if method == "GET" and path.endswith("/git/ref/heads/linux-1.0.34-release"):
            return {"ref": release.RELEASE_BRANCH, "object": {"type": "commit", "sha": COMMIT}}
        if method == "GET" and path.endswith("/git/ref/tags/" + gate.TAG):
            if self.tag is None:
                return None
            return {"ref": "refs/tags/" + gate.TAG, "object": {"type": "commit", "sha": self.tag}}
        if method == "POST" and path.endswith("/git/refs"):
            if self.tag is not None:
                raise gate.GateError("atomic ref creation refused")
            self.tag = body["sha"]
            return {}
        if method == "POST" and path.endswith("/releases"):
            self.created = {"id": 134, **body}
            return copy.deepcopy(self.created)
        if method == "GET" and path.endswith("/releases/134"):
            return copy.deepcopy(self.created)
        if method == "POST" and "/releases/134/assets?" in path:
            name = urllib.parse.parse_qs(urllib.parse.urlsplit(path).query)["name"][0]
            asset = {"id": 1000 + len(self.uploaded), "name": name, "size": len(raw), "state": "uploaded",
                     "digest": "sha256:" + ("0" * 64 if self.bad_digest else gate.sha256(raw)),
                     "browser_download_url": "https://github.com/" + gate.REPOSITORY + "/releases/download/" + gate.TAG + "/" + name}
            self.uploaded.append(asset)
            return copy.deepcopy(asset)
        if method == "PATCH" and path.endswith("/releases/134"):
            self.created.update(body)
            return copy.deepcopy(self.created)
        raise AssertionError("Unexpected fake API request: " + method + " " + path)

    def list_all(self, path):
        if path.endswith("/releases"):
            return [{"tag_name": gate.TAG, "draft": True}] if self.prior_draft else []
        if path.endswith("/releases/134/assets"):
            return copy.deepcopy(self.uploaded)
        raise AssertionError("Unexpected fake API list: " + path)


class PublicationTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.staging = self.root / "staging"
        (self.root / "notes.md").write_text("Offline test notes\n")
        self.manifest = {"source": {"commit": gate.SOURCE_COMMIT}, "release_notes": {"path": "notes.md"}}
        self.environment = {"GITHUB_ACTIONS": "true", "GITHUB_REPOSITORY": gate.REPOSITORY,
                            "GITHUB_REF": release.RELEASE_BRANCH, "GITHUB_SHA": COMMIT,
                            "GITHUB_WORKFLOW_REF": gate.REPOSITORY + "/" + release.RELEASE_WORKFLOW + "@" + release.RELEASE_BRANCH}

    def assets(self, root, staging, manifest):
        staging.mkdir()
        assets = {}
        names = [row["name"] for row in gate.CHANNELS.values()] + [gate.SUMS_NAME, gate.LICENSE_NAME]
        for name in names:
            data = ("OFFLINE FIXTURE " + name).encode()
            path = staging / name
            path.write_bytes(data)
            assets[name] = {"path": path, "size": len(data), "sha256": gate.sha256(data)}
        return assets

    def run_publisher(self, api):
        with (patch.dict(release.os.environ, self.environment, clear=True),
              patch.object(release, "verify_local", return_value=self.manifest),
              patch.object(release, "GitHub", return_value=api),
              patch.object(release, "verify_source_checkout"),
              patch.object(release, "fetch_public_assets", side_effect=self.assets),
              patch.object(release.subprocess, "run", return_value=subprocess.CompletedProcess([], 0, COMMIT + "\n")),
              patch.object(release.OPENER, "open", side_effect=AssertionError("Network is prohibited in tests")),
              patch("sys.stdout", new_callable=io.StringIO)):
            release.publish(self.root, self.staging)

    def test_new_release_uses_only_exact_tag_five_assets_and_nonlatest_preview(self):
        api = FakeGitHub()
        self.run_publisher(api)
        self.assertEqual(len(api.uploaded), 5)
        self.assertEqual(api.created["draft"], False)
        self.assertIs(api.created["prerelease"], True)
        self.assertEqual(api.created["make_latest"], "false")
        patches = [(path, body) for method, path, body in api.mutations if method == "PATCH"]
        self.assertEqual(patches, [(release.REPO_API + "/releases/134", {"draft": False, "prerelease": True, "make_latest": "false"})])
        self.assertFalse(any(method == "DELETE" for method, _, _ in api.mutations))
        receipt = json.loads((self.staging / "publication.json").read_text())
        self.assertEqual(receipt["source_tree"], gate.SOURCE_TREE)
        self.assertEqual(receipt["stable_latest_unchanged"], gate.STABLE_TAG)
        self.assertEqual({row["sha256"] for row in receipt["assets"]},
                         {row["digest"].removeprefix("sha256:") for row in api.uploaded})

    def test_existing_tag_blocks_every_mutation(self):
        api = FakeGitHub(tag_exists=True)
        with self.assertRaises(gate.GateError):
            self.run_publisher(api)
        self.assertEqual(api.mutations, [])

    def test_existing_draft_blocks_every_mutation(self):
        api = FakeGitHub(draft_exists=True)
        with self.assertRaises(gate.GateError):
            self.run_publisher(api)
        self.assertEqual(api.mutations, [])

    def test_wrong_uploaded_digest_leaves_owned_draft_unpublished(self):
        api = FakeGitHub(bad_digest=True)
        with self.assertRaises(gate.GateError):
            self.run_publisher(api)
        self.assertIs(api.created["draft"], True)
        self.assertFalse(any(method == "PATCH" for method, _, _ in api.mutations))

    def test_stable_latest_change_prevents_publishing_draft(self):
        api = FakeGitHub(stable_changes=True)
        with self.assertRaises(gate.GateError):
            self.run_publisher(api)
        self.assertEqual(len(api.uploaded), 5)
        self.assertIs(api.created["draft"], True)
        self.assertFalse(any(method == "PATCH" for method, _, _ in api.mutations))

    def test_other_workflow_context_blocks_before_api(self):
        api = FakeGitHub()
        self.environment["GITHUB_WORKFLOW_REF"] = gate.REPOSITORY + "/.github/workflows/other.yml@" + release.RELEASE_BRANCH
        with self.assertRaises(gate.GateError):
            self.run_publisher(api)
        self.assertEqual(api.mutations, [])
        self.assertFalse(self.staging.exists())


if __name__ == "__main__":
    unittest.main()
