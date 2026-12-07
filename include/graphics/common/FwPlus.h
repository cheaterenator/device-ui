#pragma once

// Extensions of the fw+ firmware (cheaterenator/firmware) that this fork of device-ui understands.
// They are compiled in only when the firmware's generated protobufs carry them, so the library still
// builds against stock Meshtastic protobufs.

#if __has_include("meshtastic/ondemand.pb.h")
#include "meshtastic/mesh.pb.h"
#include "meshtastic/ondemand.pb.h"

#define HAS_FWPLUS_ONDEMAND 1

// private port of fw+'s OnDemandModule (meshtastic_PortNum_FWPLUS_APP in the firmware)
constexpr meshtastic_PortNum c_fwplus_ondemand_port = static_cast<meshtastic_PortNum>(354);
#endif
