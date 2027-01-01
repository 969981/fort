#pragma once

#include "tst_connfilter.h"

class ConnFilterProfileTest : public ConnFilterTest
{
protected:
    // By the program's Rule
    FilterSimConn connSimulated(
            const QString &ruleText, quint8 profileId, const HostMatch &allHostMatch = {});
};

FilterSimConn ConnFilterProfileTest::connSimulated(
        const QString &ruleText, quint8 profileId, const HostMatch &allHostMatch)
{
    const QString appPath("C:\\App\\rules.exe");

    App rulesApp = wildcardApp(appPath);
    rulesApp.ruleSet = { 1 };

    m_apps = { rulesApp };
    writeConf();

    writeRules(TestRuleList({
            { .blocked = true, .ruleId = 1, .ruleText = ruleText },
    }));

    FilterSimConn simConn;
    simConn.appPath = appPath;
    simConn.conn = connFilterConn("9.9.9.9");
    simConn.conn.profile_id = profileId;

    FilterSimulator::simulateConn(connFilterConf(), simConn, confAppFind(appPath), allHostMatch);

    return simConn;
}

TEST_F(ConnFilterProfileTest, profileDependent)
{
    // Of any given profile
    for (const quint8 profileId : { 1, 2, 3 }) {
        const FilterSimConn simConn = connSimulated("profile(private)", profileId);
        ASSERT_TRUE(simConn.profileDependent) << int(profileId);
        ASSERT_EQ(simConn.conn.profile_id, profileId);

        ASSERT_EQ(simConn.result,
                (profileId == 2) ? DriverCommon::ConnFilterBlocked
                                 : DriverCommon::ConnFilterAllowed);

        ASSERT_FALSE(connSimulated("tcp(80)", profileId).profileDependent);
        ASSERT_FALSE(connSimulated("profile(private)\ntcp(80)", profileId).profileDependent);
        ASSERT_FALSE(connSimulated("profile(private):tcp(443)", profileId).profileDependent);
    }
}

// The result is the same without the names
TEST_F(ConnFilterProfileTest, profileHostDependent)
{
    const QString ruleText("host(example.com):profile(private)");
    const HostMatch namesMatch = { .nameIds = { HostRange::nameId(u"example.com") } };

    for (const quint8 profileId : { 1, 2, 3 }) {
        const FilterSimConn simConn = connSimulated(ruleText, profileId, namesMatch);
        ASSERT_TRUE(simConn.profileDependent) << int(profileId);
        ASSERT_EQ(simConn.hostDependent, profileId == 2);
        ASSERT_EQ(simConn.result, DriverCommon::ConnFilterAllowed);

        ASSERT_FALSE(connSimulated(ruleText, profileId).profileDependent);
        ASSERT_FALSE(connSimulated("host(example.com)", profileId, namesMatch).profileDependent);
    }
}
