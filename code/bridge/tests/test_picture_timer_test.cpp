#include "../../shared/test_picture.h"
#include <cassert>

int main() {
    gx_picture::Timer timer;
    assert(timer.status(100)==gx_picture::Idle);
    assert(timer.status(100,true)==10);
    assert(!timer.claim(10099));
    assert(timer.status(10099,true)==1);
    assert(timer.status(10100)==gx_picture::WaitingForWorld);
    assert(timer.claim(10116));
    assert(!timer.claim(10117));
    assert(timer.status(10117,true)==gx_picture::Writing);
    timer.finish(true);
    assert(!timer.pending());
    assert(timer.status(11000)==gx_picture::Saved);
    assert(timer.status(11000,true)==10);
    assert(timer.claim(21000));
    timer.finish(false);
    assert(timer.status(22000)==gx_picture::Failed);
    assert(timer.status(22000,true)==10);
}
