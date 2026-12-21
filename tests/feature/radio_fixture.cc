// Test driver only. A real Theia mailbox owns the simulated IVX Radio.
#include "fixture.hh"

bool readRadio(const system_ivxapi_ReadRadio& request, system_ivxapi_RadioSnapshot& snapshot) {
    namespace rt = theia::runtime;
    system_ivxapi::Radio radio;
    radio.start();
    rt::LocalRef ref(radio);
    const auto response = rt::call<system_ivxapi_RadioSnapshot>(
        ref, request, 1, 3000);
    radio.stop();
    if (response.tag != rt::CallTag::Reply) return false;
    snapshot = response.reply;
    return true;
}
