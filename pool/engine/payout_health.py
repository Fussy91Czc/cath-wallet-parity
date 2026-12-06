"""Bounded, non-secret recovery telemetry; the worker always retries its durable journal."""

RETRY_SECONDS = 20
FAILURE_GRACE_SECONDS = 300
STALL_SECONDS = 1800


def recovery_status(previous, current, now):
    previous=previous if isinstance(previous,dict) else {}
    old=previous.get('recovery',{})
    old=old if isinstance(old,dict) else {}
    def timestamp(name):
        value=old.get(name,now)
        return value if type(value) is int and 0<=value<=now else now
    last_progress=timestamp('last_progress_at')
    before=previous.get('paid_rounds')
    after=current.get('paid_rounds')
    if type(before) is not int or (type(after) is int and after>before):
        last_progress=now
    problem=current.get('state') in ('unavailable','waiting','blocked')
    old_failures=old.get('consecutive_failures',0)
    old_failures=old_failures if type(old_failures) is int and 0<=old_failures<1_000_000 else 0
    failures=old_failures+1 if problem else 0
    first_failure=timestamp('first_failure_at') if old_failures else now
    backlog=current.get('rounds_mature',0)
    stalled=current.get('state')!='scheduled' and type(backlog) is int and backlog>0 and now-last_progress>=STALL_SECONDS
    attention=stalled or (problem and failures>=5 and now-first_failure>=FAILURE_GRACE_SECONDS)
    return dict(consecutive_failures=failures,first_failure_at=first_failure,
                last_progress_at=last_progress,stalled=stalled,needs_attention=attention,
                action='retry_original_journal' if problem or backlog else 'none',
                next_check_seconds=RETRY_SECONDS)
