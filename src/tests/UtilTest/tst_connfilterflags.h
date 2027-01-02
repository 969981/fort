#pragma once

#include "tst_connfilter.h"

class ConnFilterFlagsTest : public ConnFilterTest
{
};

TEST_F(ConnFilterFlagsTest, flagsReason)
{
    const auto flagsReason = [&](const char *ip, bool isLoopback = false) {
        FORT_CONF_META_CONN conn = connFilterConn(ip);
        conn.is_loopback = isLoopback;

        const QString appPath("C:\\App\\allowed.exe");
        const DriverCommon::ConnPaths paths(conn, appPath, appPath);

        DriverCommon::ConnFlagsReason reason = DriverCommon::ConnFlagsNone;
        DriverCommon::confConnFilter(connFilterConf(), &conn, confAppFind(appPath), &reason);

        EXPECT_EQ(reason == DriverCommon::ConnFlagsNone, conn.reason != FORT_CONN_REASON_UNKNOWN);

        return reason;
    };

    // Decided by the App
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsNone);

    ASSERT_EQ(flagsReason("127.0.0.1", /*isLoopback=*/true), DriverCommon::ConnFlagsLoopback);
    ASSERT_EQ(flagsReason("255.255.255.255"), DriverCommon::ConnFlagsBroadcast);
    ASSERT_EQ(flagsReason("192.168.1.1"), DriverCommon::ConnFlagsLocalNet);

    // The filtered loopback is of the Local Network
    confFlags()->filter_locals = true;
    ASSERT_EQ(flagsReason("127.0.0.1", /*isLoopback=*/true), DriverCommon::ConnFlagsLocalNet);
    confFlags()->filter_locals = false;

    confFlags()->block_inet_traffic = true;
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsBlockInet);
    ASSERT_EQ(flagsReason("192.168.1.1"), DriverCommon::ConnFlagsLocalNet);

    confFlags()->block_lan_traffic = true;
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsBlockInet);
    ASSERT_EQ(flagsReason("192.168.1.1"), DriverCommon::ConnFlagsBlockLan);
    ASSERT_EQ(flagsReason("255.255.255.255"), DriverCommon::ConnFlagsBlockLan);

    confFlags()->block_traffic = true;
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsBlockTraffic);
    ASSERT_EQ(flagsReason("192.168.1.1"), DriverCommon::ConnFlagsBlockTraffic);
    ASSERT_EQ(flagsReason("127.0.0.1", /*isLoopback=*/true), DriverCommon::ConnFlagsBlockTraffic);

    // The disabled filter blocks nothing, with the traffic collected too
    confFlags()->filter_enabled = false;
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsFilterDisabled);
    confFlags()->log_stat_no_filter = true;
    ASSERT_EQ(flagsReason("8.8.8.8"), DriverCommon::ConnFlagsFilterDisabled);
}

TEST_F(ConnFilterFlagsTest, simConnReasonText)
{
    FilterSimConn simConn;
    simConn.conn.reason = FORT_CONN_REASON_PROGRAM;
    ASSERT_EQ(simConn.reasonText(), "Program");

    simConn.conn.reason = FORT_CONN_REASON_UNKNOWN;
    simConn.flagsReason = DriverCommon::ConnFlagsLoopback;
    ASSERT_EQ(simConn.reasonText(), "Loopback isn't filtered");

    simConn.flagsReason = DriverCommon::ConnFlagsBlockInet;
    ASSERT_EQ(simConn.reasonText(), "Block Internet Traffic");

    simConn.flagsReason = DriverCommon::ConnFlagsNone;
    simConn.hostNameResult = FilterSimConn::HostNameBlocked;
    ASSERT_EQ(simConn.reasonText(), "Block Zone of the DNS Forwarder");
}
