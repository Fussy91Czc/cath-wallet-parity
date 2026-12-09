# Exact private Windows candidate: normal GUI QA handoff

## Current status: fresh build complete; normal GUI qualification blocked

The new unpublished Windows .33 ZIP was built from the published immutable GUI source and the exact public Windows .31 runtime. An earlier private candidate is not the tested artifact of this build or the subsequent runner test. The complete package identity and sanitized build receipt are in `PUBLIC-BUILD.json`.

Configuration and compilation passed, five selected policy/release/journal suites passed, and the packaged GUI's `--version` check passed. Every original package entry was compared: only `CATH-Wallet/cath-wallet.exe` changed. These checks do not establish normal GUI unlock or an old-wallet updater flow. The first encrypted delivery succeeded in run `48274235005`, attempt `1`; exact AES-GCM authentication and ZIP size/SHA verification passed. That run stopped with `TimeoutExpired` while setting up the disposable HTTPS fixture, before either normal GUI was launched. Its unchanged receipts and precise evidence boundary are retained in `results/48274235005-1/README.md`. Normal GUI unlock and updater qualification remain open.

Before generating a receiving run, complete the final pin/provenance consistency review. Before generating a receiving key, the workflow checks the real desktop and Defender baseline, then completes a small disposable HTTPS setup, a request with default trust and hostname verification, and teardown. An installed OS Notepad control must pass the same normal shell path before the exact public .31 package is tested. The latter requires a visible, controllable wallet window followed by clean closure. This early probe enters no password and creates no wallet keys; it cleans its own temporary profile and settings before RSA generation. If the public wallet's shell call remains pending, one desktop diagnostic PNG may be captured before private handoff and retained separately. The preflight is not a GUI-upgrade PASS.

Run `48284744084` supplied the decisive original desktop image: Microsoft Defender SmartScreen showed an unrecognized-app reputation warning during the unsigned public .31 startup probe. The Windows QA agent and coordinating agent/root independently inspected that same raw PNG. The fixed-name window detector missed this UI; its false flags do not establish absence. The original JSON/PNG and remaining distribution prerequisites are in [the final startup-hold record](results/48284744084-1/README.md). No malware verdict or successful old/new GUI upgrade is claimed. Further runtime attempts stopped, and the .33 candidate remains unpublished with qualification pending. Resume this handoff only after the documented prerequisite is resolved without a security override.

The final set contains one Windows x64 hosted job with **`contents: read` only**. It generates an ephemeral recipient, receives the encrypted exact candidate ZIP, and runs the normal GUI upgrade in the same disposable VM. There is no release creation/upload, explicit GitHub API token, publishing switch, or GUI job with write permission. The plaintext candidate is restricted to its authorized build host, authorized private publication staging on the project's VPS outside the web root, and the disposable QA VM. The private staging copy has the same verified candidate size and SHA; it is not a public download.

## Files and identity

- `.github/workflows/cath-windows-normal-133.yml`
- `qa/windows/private_candidate.py`
- `qa/windows/normal_upgrade.py`
- `qa/windows/PRIVATE-TRANSFER.md`
- `qa/windows/PUBLIC-BUILD.json`
- `qa/windows/STATIC-REVIEW.md`

The workflow can start on the reviewed `qa/cath-windows-normal-133` branch when its workflow file, `qa/windows/normal_upgrade.py`, or `qa/windows/private_candidate.py` changes, or by manual dispatch once that workflow is available for dispatch. Documentation-only changes do not trigger it. Confirm the exact run commit before transferring the candidate.

The new build uses the public immutable source commit `73125de579112b732b949075f512d4de8e80f4fe`. Its source manifest SHA-256 is `1c062b807bc502a95e6828a2625e763399ec376e433c226727616b717ad1fe47`, covering 615 files and 9,364,655 bytes. The workflow source reference records that commit; record the actual workflow commit separately. Exact source provenance does not by itself establish deterministic reproducibility of the compiler output.

| Package / status | Bytes | SHA-256 |
|---|---:|---|
| New rebuilt `CATH-Wallet-1.0.33-Windows-x64.zip` | 119607585 | `89bdcdcf3007f2abe8e25f21eec205c4d274429f6e5834ebf02c114f7739be40` |
| Public `CATH-Wallet-1.0.31-Windows-x64.zip` | 123369653 | `bea6af574d124b32a1a2f2fc05716170587554d154c588bd8a262eb23ada166c` |

## Authorized build and staging

The new build uses only the published GUI source and the exact public .31 ZIP. It changes `CATH-Wallet/cath-wallet.exe` only. Native RPC, runtime libraries and license files must remain byte-identical to the public baseline. Build configuration fixes public PQ activation at 4657 and staking at 10000, disables experimental snapshots and lab profiles, and keeps version 1.0.33.

Use the reviewed candidate in its authorized build directory and a new encrypted output in an authorized staging directory. Check live source/destination policy before transfer. Do not start the 40-minute receiving run until the new ZIP is complete, both helpers' size/SHA pins match it and source/build provenance has been reviewed.

## Verify the receiving run

Use authenticated GitHub tooling to verify the selected repository, `head_sha`, run ID and attempt. Download this public artifact:

`cath-windows-133-recipient-<run_id>-<attempt>`

It contains only `public.pem` and `recipient.json`. The private RSA key remains in the temporary Windows VM. Verify the metadata's repository, workflow commit, run, attempt, immutable source reference, package size/SHA and public-key fingerprint against the independently inspected run. Do not select a key from an unverified message or URL.

Arrange the downloaded files as `<receiver-directory>/public/public.pem` and `<receiver-directory>/public/recipient.json`. Once the new candidate pins and provenance are verified, run the reviewed helper with that authorized exact rebuilt ZIP and a new output file:

```text
python private_candidate.py seal --directory <receiver-directory> --package <authorized-exact-rebuilt-ZIP> --output <authorized-staging-directory>/windows-133-<run_id>-<attempt>.envelope --verified-fingerprint <verified-public-key-SHA256>
```

The helper accepts only the reviewed rebuilt ZIP size/SHA above. It uses standard pyca AES-256-GCM with a fresh key, a 96-bit random nonce and full authentication tag, plus RSA-3072 OAEP/SHA-256 key wrapping. Canonical authenticated metadata binds the repository, workflow commit, run, attempt, source reference, exact package and recipient key. The key fingerprint must also match the independently supplied CLI value. No plaintext package, symmetric key or private key is written into public metadata. The encrypted file does disclose the already known package/run identity, original size and digest.

## Transfer ciphertext only

Use permitted source and destination paths. If a tool rejects either, stop; do not move files around a path restriction. Upload the newly created encrypted envelope to permitted VPS staging, verify its envelope SHA/size, then atomically expose the completed file at this run-specific public URL:

`https://lajkto.eu/cath/downloads/qa/windows-133-<run_id>-<attempt>.envelope`

No mainnet page change or public release link is needed. The receiver waits up to 40 minutes. A different run or restarted attempt requires a new key and new encryption. An earlier envelope must not be reused.

Before writing the decrypted ZIP, the VM verifies recipient/run metadata, GCM authentication, original ZIP size and SHA. It deletes its private RSA key after successful decryption. Successful delivery creates `results/private-delivery.json`; this receipt alone is not a GUI upgrade PASS.

## What the actual GUI test proves

The helper requires the GitHub-hosted Windows image, a working interactive WinSta0 desktop, no existing CATH process, no existing normal CATH profile, and no existing normal CATH registry settings. It launches the exact packaged GUI with no layout-test/offscreen flags and uses actual visible UI controls, normal unlock and visible receive addresses.

It creates an empty synthetic wallet with the exact public .31 RPC, keeps its password only in memory, adds a synthetic contact, and authenticates RPC using the product's generated session login. Before password entry it explicitly disables pywinauto action logging. In normal .31 GUI it enters the password, unlocks that wallet, verifies its visible receive address, and checks the contact and zero balance through authenticated RPC. The RPC listening port must belong to a `cath-wallet-rpc.exe` descendant of the current GUI PID, whose environment is also checked; after closing the GUI, the same recorded RPC process identity must have exited. A leftover old-version RPC therefore cannot establish a new-version session PASS.

The test opens Settings and asks the actual old updater to find .33. A higher wrong-platform version tests platform selection. It clicks the real download control and requires the actual default browser to complete the exact ZIP download. After cleanly closing .31 it replaces portable program files at the same path and unlocks the same wallet in normal .33 GUI, checking the same visible address, contact through that GUI's RPC, zero balance, key digest and file identity, and installed version.

The private release uses a **TLS fixture inside this disposable VM**: temporary QA CA in the disposable machine's `LocalMachine/Root` store, loopback HTTPS, and a scoped hosts entry for `lajkto.eu`, all cleaned afterwards. The existing runner token must already have administrator rights; the helper does not request elevation. It imports the public DER certificate with `Import-Certificate`, verifies its exact thumbprint, and removes only that newly added certificate. Each trust-store subprocess explicitly loads the standard Windows Certificate provider and requires a valid `Cert:` drive, including absence checks and cleanup. The child Windows PowerShell process rebuilds its default module path instead of inheriting PowerShell 7's path through Python; the parent environment is unchanged. This validates the updater and browser path before publication; it does not claim that the production feed or public production certificate already offers .33. No real wallet data, payments, joins or chat are sent. The portable program-file replacement is performed by the QA operator helper after the browser download; the app's updater currently opens a download rather than installing files itself.

The browser ZIP must retain its Windows Internet-origin `Zone.Identifier` stream. The helper propagates and verifies that marker on every extracted file and starts both wallet versions with the normal `ShellExecuteExW` open verb, without security/zone bypass flags. The older public ZIP is explicitly marked Internet-origin after its authenticated HTTPS/hash download as well. A small launcher receives a filtered environment, and the actual wallet PID's environment names are checked again without logging any values. The test stops if a normal shell launch or browser security check blocks completion; it does not click security override controls.

The test records Defender's original and final state and requires it to remain unchanged. It never turns protection off or changes exclusions. The default hosted image may already have protection disabled, so the report explicitly makes **no antivirus-clearance claim**. Any actual AV/SmartScreen block or unavailable GUI/browser control fails the relevant stage; no warning is dismissed.

Three window-only PNGs are recorded after successful actual UI assertions: old receive page, old .33 update offer, and new receive page. They show only the synthetic wallet and public synthetic address, never its password, seed or private keys. The receipt includes their SHA-256 and dimensions. The normal-upgrade artifact contains no desktop-wide capture or diagnostic dump of wallet contents. A separate public-startup diagnostic can contain one disposable-desktop PNG only before RSA/private delivery, wallet keys or password entry; it is never evidence of a successful upgrade.

## Results and cleanup

Main result artifact:

`cath-windows-133-normal-results-<run_id>-<attempt>`

On success it contains exactly `private-delivery.json`, `normal-gui-upgrade.json`, `01-old-receive.png`, `02-old-update-offer.png` and `03-new-receive.png`; a failed run may contain only the completed subset. The separate `cath-windows-133-preflight-<run_id>-<attempt>` artifact contains one sanitized preflight JSON and is uploaded even when setup fails before encrypted delivery. If a public-startup desktop diagnostic is captured, `cath-windows-133-startup-desktop-<run_id>-<attempt>` contains that single PNG; its hash, dimensions and pre-secret capture conditions are recorded in the preflight JSON. A PASS requires all normal GUI stages; a blocked environment or partial run remains blocked/failed. Check the receipts and visually inspect the PNGs independently before declaring the Windows gate satisfied. This is functional upgrade QA, not security clearance or publication authorization.

After success, failure, cancellation or timeout, remove only this run's public VPS ciphertext and its staging/output ciphertext with the normal permitted cleanup operation. Preserve their digest and receipts. The workflow's `always()` cleanup deletes its exact temporary QA directory, including decrypted ZIP and keys; GitHub then decommissions the VM. The helper also restores its own hosts change, removes its QA CA and synthetic profile/settings, and stops only owned processes. Public recipient artifacts expire after one day; sanitized results after seven days.

## References

- [pyca AESGCM authenticated encryption](https://cryptography.io/en/stable/hazmat/primitives/aead/)
- [pyca RSA OAEP encryption](https://cryptography.io/en/stable/hazmat/primitives/asymmetric/rsa/)
- [GitHub artifact action](https://github.com/actions/upload-artifact)
- [Microsoft Import-Certificate](https://learn.microsoft.com/en-us/powershell/module/pki/import-certificate)
- [Microsoft certificate-store scope and permissions](https://learn.microsoft.com/en-us/windows-server/identity/ad-cs/inspect-certificates-manage-certificate-stores)
- [Microsoft documents the CurrentUser Root warning](https://learn.microsoft.com/en-us/troubleshoot/developer/visualstudio/installation/warnings-untrusted-certificate)
- [Microsoft documents PowerShell module-path inheritance through an intermediate process](https://learn.microsoft.com/en-us/powershell/module/microsoft.powershell.core/about/about_psmodulepath?view=powershell-5.1)
- [Microsoft Certificate provider initialization](https://devblogs.microsoft.com/scripting/getting-started-with-powershell-the-certificate-provider/)
