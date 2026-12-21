// Test driver only. A real Theia mailbox owns the simulated IVX Radio.
#include "fixture.hh"

// The driver owns this fixture independently of the Core registry.
static system_ivxapi::Radio radio;
void startRadio() { radio.start(); }
void stopRadio() { radio.stop(); }

bool readRadio(const system_ivxapi_ReadRadio& request, system_ivxapi_RadioSnapshot& snapshot) {
    namespace rt = theia::runtime;
    rt::LocalRef ref(radio);
    const auto response = rt::call<system_ivxapi_RadioSnapshot>(
        ref, request, 1, 3000);
    if (response.tag != rt::CallTag::Reply) return false;
    snapshot = response.reply;
    return true;
}
