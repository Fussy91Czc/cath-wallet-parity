# CATH payment routing and review QA

This directory is an **isolated synthetic test fixture**, not a wallet feature.
It is not linked into any released wallet, has no signer, opens no wallet RPC,
and cannot construct or relay a payment. Both the C++ controller and the QML
screen start disabled. A successful acknowledgment means only that the test
screen's current preview was reviewed.

## What is preserved and improved

The original routing experiment used the actual CATH mainnet classic-address
parser and retained Qt PQ-address/amount helpers. It could classify a recipient,
reject an incompatible network/checksum and calculate a synthetic quote. The
previous screen tracked acknowledgment on its own; its quote was not bound to a
controller-owned request, input snapshot or expiry.

`ReviewSession` now retains its own quote and binds it to the exact recipient,
amount text, PQ owner, network genesis, wallet identity, input/policy revisions,
balances, fees and policy flags. A monotonically increasing session serial makes
two otherwise identical previews distinct. Reviews expire after 30 seconds in
this fixture, reject a clock value before creation, and cannot be acknowledged
twice. Editing, cancellation, disabling the fixture, changing inputs, changing
policy or replacing the preview invalidates the old acknowledgment.

The controller independently checks integer conservation. The sum of both legs
must equal the requested atomic amount; each leg and fee must fit its own input
capacity. PQ change must remain positive under the pinned baseline's rule.
Changed fees, overflowing totals, relabelled routes and a two-leg quote falsely
labelled atomic are rejected. A valid mainnet PQ owner is required for a PQ leg.

The QML screen accepts only a preview that still matches the controller's
retained display data. Changes to a displayed amount, fee or leg recipient are
rejected before display. The controller checks freshness again when the user
acknowledges; QML state alone is insufficient.

### Scope of routing

- A valid classic address uses the classic route when it has enough funds.
- A valid PQ address uses the PQ route when its policy and synthetic input permit it.
- An invalid PQ-looking address never falls back to the classic parser.
- Insufficient funds on one route do not silently consume the other balance.
- A synthetic, explicitly paired recipient can produce a **non-atomic two-leg
  proposal** in C++ tests. `VerifiedPair.authenticated` is a test assumption,
  not an implemented authentication system. The native-backed QML adapter does
  not supply such pairs and therefore exposes only single-route previews.

See [INTEGRATION-CONTRACT.md](INTEGRATION-CONTRACT.md) for what still has to exist
before any production payment capability can be enabled.

## Files

| File | Purpose |
| --- | --- |
| `router.h` | Pinned Qt address/amount excerpts and synthetic route/quote calculations |
| `review_session.h` | QA-only immutable preview, conservation and acknowledgment state |
| `native-fixture.cpp` | Synthetic public-address construction and actual mainnet parser adapter |
| `test_router.cpp` | Native-parser and controller positive/negative checks |
| `glue.cpp` | Qt Quick test adapter; no production wallet object |
| `tests/UnifiedSendQA.qml` | Disabled-by-default review specimen |
| `tests/tst_unified_native.qml` | Native-backed UI behavior and tampering checks |
| `reproduce.py` | Explicit-input build and isolated test runner |
| `source-provenance.json` | SHA-256 identities of retained source and supporting library inputs |
| `evidence/` | Sanitized results from the reviewed run |

## Reproduce the recorded run

Use Linux with a C++20 compiler, Qt 6 development tools/QuickTest, `pkg-config`,
the native build's supporting system libraries and permitted user/network
namespaces. The recorded run used GCC 14.2.0 and Qt 6.8.2 on Debian 13.

Provide the retained CATH native source, matching native build and wallet source
explicitly. They are read-only inputs. The fixture contains no absolute
workstation paths. The output directory must **not already exist** and its parent
must exist; choose a scratch filesystem with sufficient free space.

```bash
python3 qa/payment-routing/reproduce.py \
  --native-source "$CATH_QA_NATIVE_SOURCE" \
  --native-build "$CATH_QA_NATIVE_BUILD" \
  --wallet-source "$CATH_QA_WALLET_SOURCE" \
  --work-dir "$CATH_QA_NEW_BUILD_DIRECTORY" \
  --moc "$CATH_QA_QT_MOC"
```

The runner validates the listed source and library hashes, verifies that the Qt
helper excerpts remain verbatim, compiles the native parser anew with the
retained mainnet context, and builds the C++ and Qt Quick fixtures. Each test
process runs through `unshare -Urn` in a fresh network namespace. A namespace
failure fails the run; there is no fallback to unrestricted networking. Compiler
temporary files, runtime/cache/config paths and generated test artifacts remain
inside the chosen output directory.

The four supporting native static libraries are **reused, not rebuilt** by this
runner. Their exact hashes are checked and recorded. A new build of those
libraries may have different bytes; it needs its own reviewed provenance
manifest and must not be reported as the retained reference run. Qt and system
libraries are external dependencies. This is a repeatable fixture with explicit
retained inputs, not a hermetic public build or an attestation that a published
wallet binary was built from these inputs.

## Results and limitations

The recorded final run contains **56/56 C++ checks** and **12 passing Qt Quick
cases including initialization and cleanup**. There were no failed or skipped
cases. Evidence includes source/dependency hashes and the exact test summaries.

The classic parser is compiled from native CATH source. Synthetic addresses use
fixed public-point bytes; no user wallet, seed, private key or funded account is
used. The Qt PQ helpers are preserved from the pinned retained wallet source.
These provenance statements do not prove a source-to-binary mapping for a
released wallet or classify any unrelated executable as safe.

Input balances, revision identifiers, fees, policy flags and paired-recipient
authentication are synthetic. There is no live input selection, authenticated
payment-request protocol, secure authorization, persistence, transaction
construction, partial-payment recovery or production integration. This run also
does not validate translations, a mobile installation or desktop installation.
New screen strings retain `qsTr()` for later translation work.

Project fixture code follows the repository's root license. Native dependency
source and compiled libraries are not copied into this directory; retain their
own upstream notices when obtaining or building them.
