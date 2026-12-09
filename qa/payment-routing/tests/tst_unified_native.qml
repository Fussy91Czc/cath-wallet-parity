import QtQuick 2.15
import QtTest 1.3
Item {
    // Qt exposes QVariantList as a sequence, not a JS Array. Copy only the expected fields.
    QtObject {
        id: adapter
        property string corruption: ""
        function setEnabled(value) { cppFixture.setEnabled(value) }
        function cancel() { cppFixture.cancel() }
        function stillCurrent(id,to,requested) { return cppFixture.stillCurrent(id,to,requested) }
        function matchesPreview(candidate,to,requested) { return cppFixture.matchesPreview(candidate,to,requested) }
        function acknowledge(id,to,requested) { return cppFixture.acknowledge(id,to,requested) }
        function preview(to,requested) {
            const r=cppFixture.preview(to,requested)
            if (!r.ok) return {ok:false, reason:r.reason}
            const entries=[]
            for (let i=0; i<r.legs.length; ++i) {
                const l=r.legs[i]
                entries.push({route:l.route,recipient:l.recipient,amount:l.amount,fee:l.fee})
            }
            const result = {ok:true, id:r.id, recipient:r.recipient,requested:r.requested,route:r.route,
                            amount:r.amount,fee:r.fee,legs:entries}
            if (corruption === "fee") result.fee = "0.00000001"
            if (corruption === "amount") result.amount = "999.00000000"
            if (corruption === "leg") result.legs[0].recipient = cppFixture.address("pq")
            return result
        }
    }
    UnifiedSendQA { id: screen; width: 320; height: 600; fixture: adapter }
    TestCase {
        name: "UnifiedSendCppFixture"
        when: windowShown
        function field(name) { return findChild(screen,name) }
        function init() {
            screen.previewEnabled = false
            screen.invalidate()
            adapter.corruption = ""
            field("unifiedRecipient").text = cppFixture.address("classic")
            field("unifiedAmount").text = "10"
        }
        function go(kind,n) {
            screen.previewEnabled=true
            field("unifiedRecipient").text = cppFixture.address(kind)
            field("unifiedAmount").text=n
            mouseClick(field("unifiedPreview"))
        }
        function test_default_off() {
            verify(!field("unifiedPreview").enabled)
            screen.prepare()
            compare(screen.quote,null)
        }
        function test_automatic_classic() {
            go("classic","1.00000001")
            compare(screen.quote.route,"classic")
            compare(screen.quote.amount,"1.00000001")
            compare(screen.quote.fee,"0.00000100")
            compare(screen.quote.legs[0].recipient,cppFixture.address("classic"))
        }
        function test_automatic_pq_and_fresh_acknowledgment() {
            go("pq","2,01")
            compare(screen.quote.route,"pq")
            compare(screen.quote.amount,"2.01000000")
            compare(screen.quote.fee,"0.00000200")
            mouseClick(field("unifiedReviewAcknowledge"))
            verify(screen.reviewed)
            field("unifiedRecipient").text=cppFixture.address("classic")
            verify(!screen.reviewed); compare(screen.quote,null)
        }
        function test_invalid_or_incompatible_no_fallback() {
            go("wrongPQ","1"); compare(screen.quote,null); verify(screen.problem.length > 10)
            go("testnet","1"); compare(screen.quote,null); verify(screen.problem.length > 10)
            go("classic","110"); compare(screen.quote,null); verify(screen.problem.length > 10)
            go("pq","205"); compare(screen.quote,null); verify(screen.problem.length > 10)
        }
        function test_controller_default_off_independent_of_ui() {
            cppFixture.setEnabled(false)
            verify(!cppFixture.preview(cppFixture.address("classic"),"1").ok)
        }
        function test_expired_review_rejected() {
            go("classic","1")
            verify(screen.quote !== null)
            cppFixture.advanceClock(30001)
            screen.verifyFreshness()
            compare(screen.quote,null); verify(!screen.reviewed)
        }
        function test_changed_inputs_rejected() {
            go("pq","1")
            verify(screen.quote !== null)
            cppFixture.replaceInputSnapshot()
            mouseClick(field("unifiedReviewAcknowledge"))
            compare(screen.quote,null); verify(!screen.reviewed)
        }
        function test_amount_edit_needs_new_acknowledgment() {
            go("classic","1")
            mouseClick(field("unifiedReviewAcknowledge"))
            verify(screen.reviewed)
            field("unifiedAmount").text="2"
            compare(screen.quote,null); verify(!screen.reviewed)
        }
        function test_tampered_preview_never_shown() {
            for (const kind of ["fee","amount","leg"]) {
                adapter.corruption=kind
                go("classic","1")
                compare(screen.quote,null); verify(!screen.reviewed)
                verify(screen.problem.length > 10)
            }
        }
        function test_review_acknowledgment_cannot_be_replayed() {
            go("classic","1")
            const id=screen.quote.id
            mouseClick(field("unifiedReviewAcknowledge"))
            verify(screen.reviewed)
            verify(!cppFixture.acknowledge(id,cppFixture.address("classic"),"1"))
        }
    }
}


