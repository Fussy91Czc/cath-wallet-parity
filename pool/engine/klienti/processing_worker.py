"""CATH processing worker: bounded concurrent node reads, no mining or wallet access."""
from concurrent.futures import ThreadPoolExecutor
from contextvars import ContextVar
import time

_METRICS=ContextVar('cath_read_metrics',default=None)

def start_read_metrics():
    metrics={'read_threads':2,'signers':1,'read_pairs':0,'read_pair_failures':0,'parallel_read_ms':0.0,'sum_read_ms':0.0}
    return metrics,_METRICS.set(metrics)

def finish_read_metrics(token):
    _METRICS.reset(token)

def pair_reads(left,right):
    """Run exactly two independent read operations; results retain replica order.
    Callers must never pass signing, relay, ledger writes or other mutations.
    """
    metrics=_METRICS.get()
    started=time.monotonic()
    durations=[0.0,0.0]
    def measured(index,fn):
        t=time.monotonic()
        try:return fn()
        finally:durations[index]=(time.monotonic()-t)*1000.0
    failed=True
    try:
        with ThreadPoolExecutor(max_workers=2,thread_name_prefix="cath-processing-read") as executor:
            a=executor.submit(measured,0,left)
            b=executor.submit(measured,1,right)
            result=a.result(),b.result()
        failed=False
        return result
    finally:
        if metrics is not None:
            metrics['read_pairs']+=1
            metrics['read_pair_failures']+=int(failed)
            metrics['parallel_read_ms']=round(metrics['parallel_read_ms']+(time.monotonic()-started)*1000.0,3)
            metrics['sum_read_ms']=round(metrics['sum_read_ms']+sum(durations),3)


def round_replica_reads(rpc,nodes,anchor,height,lanes):
    """Collect canonical block evidence in parallel; the caller checks all invariants."""
    first=height-len(lanes)+1
    def read_side(port,primary):
        export=None
        if len(lanes)==2:
            export=rpc(port,"get_cath_round",{"start_height":first,"previous_block":anchor},timeout=10)
        method="get_block" if primary else "get_block_header_by_height"
        return export,[rpc(port,method,{"height":h},timeout=10) for h in range(first,height+1)]
    return pair_reads(lambda:read_side(nodes[0],True),lambda:read_side(nodes[1],False))
