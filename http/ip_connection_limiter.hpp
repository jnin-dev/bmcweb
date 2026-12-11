// SPDX-License-Identifier: Apache-2.0
// SPDX-FileCopyrightText: Copyright OpenBMC Authors
#pragma once

#include <boost/asio/ip/address.hpp>
#include <boost/asio/ip/address_v4.hpp>
#include <boost/asio/ip/address_v6.hpp>

#include <cstddef>
#include <map>
#include <optional>
#include <utility>

namespace crow
{

// Maximum number of concurrent connections allowed from a single IP address
constexpr size_t maxConnectionsPerIp = 20;

class IpConnectionLimiter;

// RAII handle for one connection slot belonging to a single client IP. The slot
// is returned to the limiter when the handle is destroyed.  It is movable so
// ownership can follow the socket when a connection is upgraded (e.g. HTTP/2).
class IpConnectionSlot
{
  public:
    IpConnectionSlot(IpConnectionLimiter& limiterIn,
                     boost::asio::ip::address ipIn) :
        limiter(&limiterIn), ip(std::move(ipIn))
    {}

    IpConnectionSlot(const IpConnectionSlot&) = delete;
    IpConnectionSlot& operator=(const IpConnectionSlot&) = delete;

    IpConnectionSlot(IpConnectionSlot&& other) noexcept :
        limiter(std::exchange(other.limiter, nullptr)), ip(std::move(other.ip))
    {}

    IpConnectionSlot& operator=(IpConnectionSlot&& other) noexcept
    {
        if (this != &other)
        {
            release();
            limiter = std::exchange(other.limiter, nullptr);
            ip = std::move(other.ip);
        }
        return *this;
    }

    ~IpConnectionSlot()
    {
        release();
    }

  private:
    void release();

    IpConnectionLimiter* limiter;
    boost::asio::ip::address ip;
};

// Tracks the number of live connections per client IP address.
// bmcweb runs on a single reactor thread, so no locking is required.
class IpConnectionLimiter
{
  public:
    explicit IpConnectionLimiter(size_t maxConnectionsIn = maxConnectionsPerIp) :
        maxConnections(maxConnectionsIn)
    {}

    // Returns a slot if the IP is below the limit, std::nullopt otherwise.
    std::optional<IpConnectionSlot> tryAcquire(
        const boost::asio::ip::address& ip)
    {
        boost::asio::ip::address key = normalize(ip);
        size_t& count = counts[key];
        if (count >= maxConnections)
        {
            return std::nullopt;
        }
        count++;
        return IpConnectionSlot(*this, key);
    }

    void release(const boost::asio::ip::address& ip)
    {
        auto it = counts.find(normalize(ip));
        if (it == counts.end())
        {
            return;
        }
        it->second--;
        if (it->second == 0)
        {
            counts.erase(it);
        }
    }

    size_t connectionCount(const boost::asio::ip::address& ip) const
    {
        auto it = counts.find(normalize(ip));
        if (it == counts.end())
        {
            return 0;
        }
        return it->second;
    }

  private:
    // Treat IPv4-mapped IPv6 addresses (::ffff:a.b.c.d) as the plain IPv4
    // address so one client cannot use both forms to double its allowance.
    static boost::asio::ip::address normalize(
        const boost::asio::ip::address& ip)
    {
        if (ip.is_v6() && ip.to_v6().is_v4_mapped())
        {
            return boost::asio::ip::make_address_v4(
                boost::asio::ip::v4_mapped, ip.to_v6());
        }
        return ip;
    }

    const size_t maxConnections;
    std::map<boost::asio::ip::address, size_t> counts;
};

inline void IpConnectionSlot::release()
{
    if (limiter != nullptr)
    {
        limiter->release(ip);
        limiter = nullptr;
    }
}

inline IpConnectionLimiter& getIpConnectionLimiter()
{
    static IpConnectionLimiter instance;
    return instance;
}

} // namespace crow
