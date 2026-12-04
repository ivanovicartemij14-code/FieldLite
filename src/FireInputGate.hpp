#pragma once

namespace fieldlite {

class FireInputGate {
public:
    void BeginPlay() { waitingForRelease_ = true; }

    bool Sample(bool down) {
        if (!down) waitingForRelease_ = false;
        return down && !waitingForRelease_;
    }

private:
    bool waitingForRelease_ = true;
};

} // namespace fieldlite
