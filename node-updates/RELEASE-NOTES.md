# CATH Node 1.1.0 — verified GitHub mirror

These are the unchanged official CATH mainnet node 1.1.0 archives. The original Ed25519-signed manifest is included. The release workflow verifies the signature, chain identity, archive sizes and hashes, and daemon hashes before publication. No new signing key is created or used.

The wallet uses the stable update channel at `node-updates/cath-node-updates-v1.json`, then downloads the versioned archive from this repository's releases. Existing verified installations remain runnable after a feed expires; installing or updating requires a current valid signed feed.

Renewing the signed stable feed for the same daemon version preserves the original release's manifest and checksums. The release workflow compares the immutable archives and daemons; it never replaces old release metadata with a later feed renewal.

Windows x64 uses system DLLs. The existing Linux x86_64 daemon requires glibc 2.38 or newer and its runtime libraries; the full archive includes additional libraries. The raw Linux daemon alone is not a portable package.

CATH validates complete HTP rounds. This daemon's ordinary block-by-block P2P transport is not a substitute for a CATH HTP peer synchronizer. The wallet integration supplies that synchronizer and allows community peers. New blocks still require active miners; a local replica alone does not produce blocks.

The raw daemon assets are also supplied for integrations that provide a matching runtime. `SHA256SUMS.txt` covers the archives, raw daemons, and original signed manifest. The manifest's signatures and pinned public key are the authenticity check; checksums alone do not replace them.
