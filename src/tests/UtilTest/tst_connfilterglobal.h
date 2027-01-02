#pragma once

#include "tst_connfilter.h"

class ConnFilterGlobalTest : public ConnFilterTest
{
};

TEST_F(ConnFilterGlobalTest, globalRules)
{
    App blockedApp = wildcardApp("C:\\App\\blocked.exe");
    blockedApp.blocked = true;

    m_apps << blockedApp;
    writeConf();

    writeRules(TestRuleList(
            {
                    { .ruleId = 1, .ruleText = "1.1.1.1" },
                    { .blocked = true, .ruleId = 2, .ruleText = "2.2.2.2" },
            },
            /*preRuleId=*/1, /*postRuleId=*/2));

    // Pre Apps: allow the blocked App
    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_TRUE(connAllowed("C:\\App\\blocked.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_PRE);
    ASSERT_EQ(conn.rule_id, 1);

    // Post Apps: block the allowed App
    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);
    ASSERT_EQ(conn.rule_id, 2);

    // Post Apps: not checked for the unknown App, blocked by the Filter Mode
    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_FILTER_MODE);
    ASSERT_EQ(conn.rule_id, 0);

    // Post Apps: checked for the unknown App, allowed by the Filter Mode
    setFilterMode(FirewallConf::ModeAllowAll);

    conn = connFilterConn("2.2.2.2");
    ASSERT_FALSE(connAllowed("C:\\App\\unknown.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_POST);
}

TEST_F(ConnFilterGlobalTest, subRuleIds)
{
    writeConf();

    // The deepest chain of Rules allowed by ConfRuleManager::checkRuleSetValid()
    constexpr quint16 rulesCount = FORT_CONF_RULE_SET_DEPTH_MAX + 1;

    QList<Rule> rules;
    for (quint16 ruleId = 1; ruleId < rulesCount; ++ruleId) {
        rules.append({ .ruleId = ruleId });
    }
    rules.append({ .blocked = true, .ruleId = rulesCount, .ruleText = "1.1.1.1" });

    TestRuleList testRules(rules, /*preRuleId=*/1);
    for (quint16 ruleId = 1; ruleId < rulesCount; ++ruleId) {
        testRules.addRuleSet(ruleId, { quint16(ruleId + 1) });
    }

    writeRules(testRules);

    FORT_CONF_META_CONN conn = connFilterConn("1.1.1.1");
    ASSERT_FALSE(connAllowed("C:\\App\\allowed.exe", conn));
    ASSERT_EQ(conn.reason, FORT_CONN_REASON_RULE_GLOB_PRE);

    // The Global Rule, not the synthetic one
    ASSERT_EQ(conn.rule_id, 1);

    // All the sub-rules are kept
    ASSERT_EQ(conn.sub_rule_ids_count, rulesCount - 1);
    ASSERT_EQ(conn.sub_rule_ids[0], 2);
    ASSERT_EQ(conn.sub_rule_ids[rulesCount - 2], rulesCount);
}
