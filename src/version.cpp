#include "doip_uds/version.hpp"

#ifndef DOIP_UDS_VERSION
#error "DOIP_UDS_VERSION must be defined by CMake"
#endif

namespace doip_uds {

std::string_view version() noexcept { return DOIP_UDS_VERSION; }

}  // namespace doip_uds
