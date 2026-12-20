#pragma once
namespace mission {
struct TriggerCounter {
    unsigned m_nCurrentActivation=0,m_nNumTimesActivated=0;
    int m_nNumActivations=0;
    bool activate(unsigned m_nActivationCount){
        constexpr bool LTFALSE=false;
#include "activation.inc"
        return true;
    }
};
}
