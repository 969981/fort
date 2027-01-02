#pragma once

#include <googletest.h>

#include <conf/filtersimconn.h>
#include <control/controlworker.h>
#include <rpc/confmanagerrpc.h>

TEST(ControlWorkerTest, simulateConnArgs)
{
    const QVariantList args = ConfManagerRpc::simConnToVarList(FilterSimConn());

    ASSERT_FALSE(ControlWorker::buildCommandData(Control::Rpc_ConfManager_simulateConn, 1, args)
                    .isEmpty());
}

// Each value is distinct, where its type allows it: a shifted index changes the list
TEST(ControlWorkerTest, simulateConnArgsRestored)
{
    FilterSimConn simConn;
    simConn.result = DriverCommon::ConnFilterAsk;
    simConn.flagsReason = DriverCommon::ConnFlagsBlockInet;
    simConn.hostNameResult = FilterSimConn::HostNameNoForwarder;
    simConn.limited = true;
    simConn.profileDependent = true;
    simConn.fileChecked = true;
    simConn.fileChanged = true;
    simConn.publisherId = 11;
    simConn.file.unverified = true;
    simConn.file.publisher_id = 12;
    simConn.rejectedAppId = 13;
    simConn.setSubRuleIds({ 14, 15 });
    simConn.appPath = "C:\\a.exe";
    simConn.inheritAppPath = "C:\\b.exe";
    simConn.hostName = "example.com";

    FORT_CONF_META_CONN &conn = simConn.conn;
    conn.isIPv6 = true;
    conn.profile_id = 2;
    conn.is_loopback = true;
    conn.is_local_net = true;
    conn.file_unknown = true;
    conn.proxy_id = 16;
    conn.ip_proto = 17;
    conn.local_port = 18;
    conn.remote_port = 19;
    conn.local_ip.v6.lo64 = 20;
    conn.remote_ip.v6.lo64 = 21;
    conn.reason = 22;
    conn.rule_id = 23;
    conn.act.terminated = true;
    conn.act.zone_id = 24;
    conn.app.data.app_id = 25;
    conn.app.data.flags.found = true;

    const QVariantList args = ConfManagerRpc::simConnToVarList(simConn);
    const FilterSimConn restored = ConfManagerRpc::varListToSimConn(args);

    ASSERT_EQ(ConfManagerRpc::simConnToVarList(restored), args);
    ASSERT_EQ(restored.flagsReason, simConn.flagsReason);
    ASSERT_EQ(restored.hostNameResult, simConn.hostNameResult);
    ASSERT_TRUE(restored.limited);
    ASSERT_FALSE(restored.busy);
    ASSERT_FALSE(restored.hostDependent);
    ASSERT_TRUE(restored.profileDependent);
    ASSERT_TRUE(restored.conn.is_local_net);
    ASSERT_EQ(restored.conn.reason, conn.reason);
    ASSERT_EQ(restored.hostName, simConn.hostName);
}
