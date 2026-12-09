# Required contract before production payment integration

The QA model is not a signer or a substitute for native transaction validation.
Passing its tests does not enable combined spending. Production integration
requires the following independently implemented and tested behavior.

| Area | Required behavior |
| --- | --- |
| Recipient identity | Authenticate both classic and PQ destinations, the intended payee, network genesis, request nonce and expiry. A Boolean supplied by UI or a server is not proof that two addresses belong to the same recipient. |
| Actual inputs | Select concrete unspent wallet inputs from verified, sufficiently fresh chain state; bind their identities, amounts and spend status to an immutable quote. A displayed balance or arbitrary revision string is insufficient. |
| Money | Use checked native integers for requested amount, each leg, fees and change. Revalidate conservation against the selected inputs and protocol rules immediately before signing. Never use JavaScript floating-point totals as authorization. |
| Route and privacy | Bind the selected route, network, public/private policy and recipient to the quote. Unsupported privacy or insufficient funds must fail closed; never fall back to another route, expose an amount or migrate funds silently. |
| Authorization | Bind user approval to the controller-owned quote and all shown amounts, fees, recipients, inputs, wallet identity and policy. A preview hash is not an authentication credential. Native signing must revalidate the whole plan. |
| Lifecycle | Invalidate quotes on wallet/book changes, lock/background transitions, changed chain/input/fee/policy state, expiry and cancellation. Reopening a screen must not resurrect old consent. |
| Two-leg behavior | Explain that separate transactions are not atomic. Require a fresh acknowledgment for any remaining leg after the first leg's result is known. A partial failure must never be shown as all-or-nothing success. |
| Retry and recovery | Persist a transactional journal of exact signed bytes and submission/confirmation state. Resolve uncertain outcomes before retrying. Reuse an existing signed transaction where appropriate rather than creating duplicate payments. |
| Testing | Exercise the real selected-input, signing, relay, restart and partial-failure paths in an isolated test network with synthetic funds. Test stale state, wrong network, altered recipients, replay, insufficient balances and every persistence boundary. |
| Release | Keep this fixture outside production targets. Review the actual integration diff, finish CS/EN/DE UI text, run platform-specific regression and old-wallet update tests, and publish under a new immutable artifact identity. |

The model's `Snapshot.inputsRevision` and `policyRevision` must eventually be
produced by the trusted wallet/controller from real state. They currently model
invalidation only. Likewise, `VerifiedPair.authenticated` exists solely to test
the arithmetic and non-atomic presentation of a hypothetical authenticated pair;
no pairing verification protocol is provided here.

`ReviewSession.acknowledge()` consumes a synthetic display acknowledgment. Its
return value is never permission to call a production signer. No runtime switch
in a released CATH wallet can activate this directory.
