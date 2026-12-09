# Debian 13: held package and bounded offline observation

Status on 2026-12-09: a concrete **unpublished** Debian 13 package now exists,
and the freshly rebuilt RPC completed one bounded offline synthetic-wallet
scenario. **The Microsoft Defender finding remains unresolved. This work does
not grant antivirus clearance or release qualification.** No update feed,
published package, security setting or real wallet was changed by these steps.

The new native RPC is the exact reproducible build reviewed separately in the
security evidence, not the previously flagged archived binary. The original
archived RPC was never executed or written out as an executable by this recipe.

## Concrete package

| Item | Bytes | SHA-256 |
| --- | ---: | --- |
| Held `CATH-Wallet-1.0.34-Debian13-amd64.deb` | 10,119,904 | `524b78a39daf24594a60ec1cc35bb0dbccf72fb4bd024676c492ea24f290f45b` |
| Private `.31` GUI fixture with rebuilt RPC | 8,575,860 | `3409c9dd997c1cd4caad73762b98d38e4737c3fc5cf5054c959021f77f2420e0` |
| New native RPC | 18,569,864 | `ee2e0b7fc985c92b16c2a940da1da6be7e8744145039a6c8e7ac7eadf75e58ba` |
| Reused portable GUI 1.0.34 | 13,922,200 | `d8f1cd73288823f8c20f2f2a8cb5d2f127859d65c8391592054a50e89d422ec7` |

The source package is the actual public Debian 13 version 1.0.31, SHA-256
`d1101ff63e52013a235faa6134f7f30bbd8aedf4e1fbc487aba29cd47796d91b`.
The serialized new DEB was compared with all 129 original payload members.
Only `opt/cath-wallet/bin/cath-wallet` and `cath-wallet-rpc` changed. Every
other payload, directory, link and member metadata field was preserved;
existing license material was retained. The control archive contains only its
directory and `control`: no maintainer scripts. Only `Version` changed to
`1.0.34-1`. The baseline has no `Installed-Size` field.

The private `.31` fixture substitutes the rebuilt RPC before any possible
baseline execution. It retains the actual public `.31` GUI and all other
payload data. It is not the unchanged public package and is not an update
qualification result. Neither DEB was installed or run in the completed
offline observation.

GUI provenance remains commit
`0216ee347155699b2cfe88f0766c66857ae84d78`, GUI tree
`c9659352cb61de7afa35e0ee51c6b4cd139de0ba`. Native provenance is commit
`8a1c278a2c1eea36c8dbfd45bbbcaec1c37ecc03`. These steps change no protocol,
network, post-quantum activation height or staking height.

Evidence: [package receipt](packaging/receipt.json),
[baseline inventory](packaging/baseline-inventory.json),
[candidate inventory](packaging/CATH-Wallet-1.0.34-Debian13-amd64.deb.inventory.json),
[exact executed packaging recipe](packaging/package_debian13_134.py).

## GUI compatibility and updater scope

The exact portable GUI returned `CATH Wallet 1.0.34` with exit 0 on the Debian
13.5 host with Qt 6.8.2, in a disposable user/network namespace using private
XDG directories. This is a version/loader probe; the version option exits
before wallet/backend construction. No RPC ran in that probe. Its ELF requires
the public Qt 6 / Qt 6.7 symbol versions and loaded against Qt 6.8.2.

The existing updater selects the Debian13 channel when its canonical executable
path is `/opt/cath-wallet/bin/cath-wallet`, product type is Debian and the major
product version is 13. The shared portable build already implements that
selection. No source change or additional GUI build was needed.

The actual GUI unlock, graphical appearance, full `.31` to `.34` package
installation/update flow, synchronization, transfers, post-quantum batches and
real funds **were not qualified** by this Debian 13 follow-up.

Evidence: [version probe](gui-version-probe/version-probe.json),
[GUI dynamic dependencies](packaging/gui-dynamic.txt),
[updater source](../../../wallet/android/walletupdates.cpp).

## Isolated observation

The root contains 352 authenticated Debian trixie packages, including the
runtime libraries, Python and strace. A fresh detached Release signature was
verified with the host's supported OpenPGP verifier (`sqv`); the Packages index
and each selected DEB were checked against its authenticated SHA-256 and size.
Only package data was unpacked. No package maintainer scripts or host package
installation ran. This is **an unpacked analysis root**, not a configured clean
Debian installation. Numeric owners are intentionally represented by the
unprivileged preparing user.

Before starting the pinned RPC, the controller verified different user, mount,
PID, network, IPC and UTS namespace IDs from the host. It used `pivot_root` and
detached the old root, mounted its root read-only, dropped all capability sets
and set `no_new_privs`. No host home directories, mounted drives, credentials or
host IPC sockets were made available. Only loopback existed, with no IPv4 route;
the recorded IPv6 routes also use loopback. The only inherited descriptors were
stdin `/dev/null` and explicit stdout/stderr evidence logs.

Writable paths were disposable work/output directories, tmpfs and a small
private `/dev` with the selected null/zero/random/urandom devices. The process
had two-CPU affinity, a 2 GiB address-space limit, 120 CPU-second limit, 64 MiB
per-file limit, 128 descriptors, a 256 process/UID limit, disabled core dumps,
and an outer 120-second wall limit.

The successful execution (`job_88940b0c8bca`) completed in 29.84 seconds:

- The native server generated an owner-readable `0400` private login file.
  An anonymous request received HTTP 401; the correct generated credential was
  accepted through Digest authentication. Authentication was never disabled.
- A new empty synthetic wallet was created, closed and reopened with its
  original random password. The address and encrypted-key file hash matched;
  the balance was zero. No real wallet data, key, address or password was used.
- Two nominal 10-second idle windows produced ten samples each, one second
  apart. RPC had two threads throughout. The sampled CPU deltas were 0 user /
  1 system tick before wallet creation, and 0 / 0 after reopening (100 Hz).
- The traces contain one executable start, `/opt/cath-wallet-rpc`, and one
  `clone3` thread creation. No additional executable, `fork` or `vfork` appeared.
- RPC bound `127.0.0.1:18083`. Its three outbound connection attempts targeted
  only `127.0.0.1:18081`, where no daemon was listening. RPC responses were to
  the local test client. No non-loopback connection target was observed.
- Writable file opens and recorded writes/renames concern the synthetic wallet,
  login, log and shared-ring database under `/work`, plus captured stdout under
  `/qa-out`. No mining request text was found in the captured trace.

After the scenario completed and the wallet was explicitly closed, tracer
cleanup waited five seconds following termination, then used SIGKILL. The
recorded `tracer_exit_code` is **-9**, and the traces have no normal final exit
marker. This does **not** verify graceful RPC or GUI shutdown. The namespace
controller then exited. This teardown result is retained; no further run was
made to replace it.

Evidence: [execution](runtime/completed/execution.json),
[observation](runtime/completed/out/observation.json),
[trace summary](runtime/completed/out/trace-summary.json),
[CPU/process samples](runtime/completed/out/process-samples.json),
[mounts](runtime/completed/out/mountinfo.txt),
[exact executed recipe](runtime/completed/analysis.py).
Execution SHA-256 is
`598b422a83a9d473eb094a9eb04460485ced23ff08ecf45dfea9f73a30d8349c`;
observation SHA-256 is
`6b1dd19667110ad4a9f60e89206b17b0a920d161d38110f78ae0b97649e4131f`.

## Retained failed preparation attempts

The initial debootstrap attempt verified/downloaded packages but could not
assign PAM's group 42 in a single-ID user namespace. No host subordinate-ID or
security configuration was changed. Its [receipt](root-preparation/failed-debootstrap/receipt.json)
and original logs are retained. The unpack-only adapter initially requested
`gpgv`, which this host does not install; the retained
[attempted script](root-preparation/failed-gpgv/unpack_debian13_134.py) documents
that attempt (`job_03630c836b08`, `FileNotFoundError: gpgv`). The successful
adapter used the already installed `sqv` with the same trusted Debian keyring;
signature verification was not bypassed. See its
[receipt](root-preparation/unpacked/receipt.json) and
[package inventory](root-preparation/unpacked/packages.json).

Two preliminary RPC attempts also remain recorded:

1. [URL-form rejection](runtime/failed-url-form/out/observation.json): the test
   supplied `http://127.0.0.1:18081`; the CATH entrypoint requires the exact
   `127.0.0.1:port` form used by the GUI. It rejected startup before producing a
   login. Only the test argument was corrected; the product guard was unchanged.
2. [Digest-client failure](runtime/failed-urllib-auth/out/observation.json): the
   generated `0400` login and anonymous 401 were observed, but Python urllib's
   reconnecting Digest client failed authentication. The final client keeps
   challenge and response on one HTTP connection, matching the native server's
   per-connection authentication state. No wallet existed in this failed case.

## Interpretation limits

This is one short offline case with no listening daemon, not a demonstration
that all code paths or delayed behavior are harmless. It does not exercise a
connected daemon, mining opt-in, hardware devices, real transfers or the normal
GUI update flow. CryptoNight is also used in wallet password derivation; a CPU
burst during create/open alone cannot identify mining.

The limits above are per process or UID, not aggregate cgroup quotas. A separate
user namespace was created, not a dedicated host account or VM. The payload and
controller still share the mapped host UID. Writable output is therefore not
tamper-proof evidence against a deliberately hostile payload.

Raw syscall traces and process logs may contain synthetic credentials and key
material. They remain private on the analysis host; only their exact sizes and
SHA-256 values, redacted summaries, and nonsensitive process/mount observations
are committed here. Neither the empty-wallet success nor the limited observed
behavior resolves the Defender alert or changes the release hold.
