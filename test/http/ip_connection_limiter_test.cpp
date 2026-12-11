// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#include "http/ip_connection_limiter.hpp"

#include <boost/asio/ip/address.hpp>

#include <cstddef>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

namespace crow
{
namespace
{

TEST(IpConnectionLimiter, DefaultLimitIsTwenty)
{
    EXPECT_EQ(maxConnectionsPerIp, 20U);
}

TEST(IpConnectionLimiter, RejectsOverLimit)
{
    IpConnectionLimiter limiter(2);
    boost::asio::ip::address ip = boost::asio::ip::make_address("192.0.2.1");

    std::optional<IpConnectionSlot> first = limiter.tryAcquire(ip);
    std::optional<IpConnectionSlot> second = limiter.tryAcquire(ip);
    std::optional<IpConnectionSlot> third = limiter.tryAcquire(ip);

    EXPECT_TRUE(first.has_value());
    EXPECT_TRUE(second.has_value());
    EXPECT_FALSE(third.has_value());
    EXPECT_EQ(limiter.connectionCount(ip), 2U);
}

TEST(IpConnectionLimiter, ReleaseFreesSlot)
{
    IpConnectionLimiter limiter(1);
    boost::asio::ip::address ip = boost::asio::ip::make_address("192.0.2.1");

    std::optional<IpConnectionSlot> slot = limiter.tryAcquire(ip);
    ASSERT_TRUE(slot.has_value());
    EXPECT_FALSE(limiter.tryAcquire(ip).has_value());

    slot.reset();
    EXPECT_EQ(limiter.connectionCount(ip), 0U);
    EXPECT_TRUE(limiter.tryAcquire(ip).has_value());
}

TEST(IpConnectionLimiter, LimitIsPerIp)
{
    IpConnectionLimiter limiter(1);
    boost::asio::ip::address ipA = boost::asio::ip::make_address("192.0.2.1");
    boost::asio::ip::address ipB = boost::asio::ip::make_address("192.0.2.2");

    std::optional<IpConnectionSlot> slotA = limiter.tryAcquire(ipA);
    std::optional<IpConnectionSlot> slotB = limiter.tryAcquire(ipB);

    EXPECT_TRUE(slotA.has_value());
    EXPECT_TRUE(slotB.has_value());
}

TEST(IpConnectionLimiter, MovedSlotKeepsCount)
{
    IpConnectionLimiter limiter(1);
    boost::asio::ip::address ip = boost::asio::ip::make_address("192.0.2.1");

    std::optional<IpConnectionSlot> slot = limiter.tryAcquire(ip);
    ASSERT_TRUE(slot.has_value());
    {
        std::optional<IpConnectionSlot> moved(std::move(slot));
        EXPECT_EQ(limiter.connectionCount(ip), 1U);
    }
    EXPECT_EQ(limiter.connectionCount(ip), 0U);
}

TEST(IpConnectionLimiter, Ipv4MappedIpv6SharesLimit)
{
    IpConnectionLimiter limiter(1);
    boost::asio::ip::address v4 = boost::asio::ip::make_address("192.0.2.1");
    boost::asio::ip::address mapped =
        boost::asio::ip::make_address("::ffff:192.0.2.1");

    std::optional<IpConnectionSlot> slot = limiter.tryAcquire(v4);
    EXPECT_TRUE(slot.has_value());
    EXPECT_FALSE(limiter.tryAcquire(mapped).has_value());
}

TEST(IpConnectionLimiter, DefaultLimiterAllowsTwentyConnections)
{
    IpConnectionLimiter limiter;
    boost::asio::ip::address ip = boost::asio::ip::make_address("2001:db8::1");

    std::vector<std::optional<IpConnectionSlot>> slots;
    for (size_t i = 0; i < maxConnectionsPerIp; i++)
    {
        slots.emplace_back(limiter.tryAcquire(ip));
        EXPECT_TRUE(slots.back().has_value());
    }
    EXPECT_FALSE(limiter.tryAcquire(ip).has_value());
}

} // namespace
} // namespace crow
