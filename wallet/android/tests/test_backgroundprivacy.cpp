#include "../backgroundprivacy.h"
#include <cassert>
int main() {
    using cath_android::BackgroundPrivacy;
    BackgroundPrivacy p;
    assert(!p.returnToApp(10));
    p.leave(100);
    assert(!p.returnToApp(101));
    p.leave(1000);
    p.leave(17000);
    assert(p.remaining(120999)==1);
    assert(!p.returnToApp(120999));
    p.leave(200000);
    assert(p.expired(320000));
    assert(p.returnToApp(320000));
    p.leave(400000);
    assert(p.returnToApp(520001));
    p.leave(700000);
    assert(p.returnToApp(980000)); // timeout event skipped during suspension
    assert(!p.returnToApp(980001)); // active transition does not reuse timer
}
