#pragma once

namespace punchy::flames {
// One transparent first-person pass. A replacement is possible only *after*
// a matching hand pass actually submitted at least one custom flame.
struct ScreenPass {
    void const* player;
    void const* screen;
    enum class Step { Before, Hand, Submitted, Ready, Closed };
    Step step{Step::Before};

    void enter(void const* p,void const* s) noexcept {
        step = step==Step::Before && p==player && s==screen ? Step::Hand : Step::Closed;
    }
    void submitted(void const* p,void const* s) noexcept {
        if(step==Step::Hand && p==player && s==screen)step=Step::Submitted;
    }
    void finish() noexcept {
        step = step==Step::Submitted ? Step::Ready : Step::Closed;
    }
    bool onFire(void const* p,bool original) noexcept {
        if(step!=Step::Ready || p!=player)return original;
        step=Step::Closed;
        return false;
    }
};
}
