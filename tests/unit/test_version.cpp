#include <gtest/gtest.h>

#include "doip_uds/version.hpp"

#ifndef DOIP_UDS_VERSION
#error "DOIP_UDS_VERSION must be defined by CMake"
#endif

TEST(Version, IsNotEmpty) {
    EXPECT_FALSE(doip_uds::version().empty());
}

TEST(Version, MatchesProjectVersion) {
    EXPECT_EQ(doip_uds::version(), DOIP_UDS_VERSION);
}
