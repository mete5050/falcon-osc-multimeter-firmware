// Falcon fork: settings kept beside Preferences (preferences.hpp, namespace falcon). On the MCU they live in
// PcMode's padding (ITCM, zeroed at reset): DTCM is the application stack's, ITCM has no byte to spare.
#include "openosc/settings/preferences.hpp"
#include "openosc/application/falcon_pc_mode.hpp"

namespace openosc::falcon {
#if defined(__arm__)
uint8_t &pcScreen() { return pcMode().screen; }
uint8_t &pcRefresh() { return pcMode().refresh; }
uint8_t &profile() { return pcMode().profile; }
uint8_t &dvm() { return pcMode().dvm; }
#endif
} // namespace openosc::falcon