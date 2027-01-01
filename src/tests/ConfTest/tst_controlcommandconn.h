#pragma once

#include "tst_controlcommandmode.h"

// Of the logged connections
class ControlCommandConnTest : public ControlCommandModeTest
{
protected:
    void SetUp() override;

    static QJsonDocument jsonResult(const Command &command);
};

void ControlCommandConnTest::SetUp()
{
    ControlCommandModeTest::SetUp();

    // The connections to 1.1.1.1:443: of the program, of its child process
    ASSERT_TRUE(m_statConnManager.sqliteDb()->executeStr(
            "INSERT INTO app(app_id, path, creat_time)"
            "  VALUES(1, 'C:\\test\\app1.exe', 0), (2, 'C:\\test\\child.exe', 0);"
            "INSERT INTO conn(app_id, conn_time, process_id, reason, blocked, inherited,"
            "    inbound, ip_proto, local_port, remote_port, local_ip, remote_ip, inherit_app_id)"
            "  VALUES(1, 1, 1, 0, 1, 0, 0, 6, 1, 443, 1, 16843009, NULL),"
            "    (2, 1, 1, 0, 1, 1, 0, 6, 1, 443, 1, 16843009, 1);"));
}

QJsonDocument ControlCommandConnTest::jsonResult(const Command &command)
{
    const ProcessCommandResult r = process(
            { command.command, command.args + QVariantList { "--json" } }, Control::CmdLineFull);
    EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();

    return QJsonDocument::fromJson(r.errorMessage.toUtf8());
}

TEST_F(ControlCommandConnTest, listInheritPath)
{
    const QJsonArray conns = jsonResult({ Control::CommandConn, { "list" } }).array();
    ASSERT_EQ(conns.size(), 2);

    ASSERT_EQ(conns[0]["inherited"], false);
    ASSERT_EQ(conns[0]["inheritPath"], "");

    ASSERT_EQ(conns[1]["path"], "C:\\test\\child.exe");
    ASSERT_EQ(conns[1]["inherited"], true);
    ASSERT_EQ(conns[1]["inheritPath"], "C:\\test\\app1.exe");
}

TEST_F(ControlCommandConnTest, explain)
{
    const auto explain = [&](const QVariantList &args) {
        return jsonResult({ Control::CommandExplain, args }).object();
    };
    const auto addApp = [&](bool blocked, quint16 ruleId = 0) {
        App app;
        app.appOriginPath = app.appPath = "C:\\test\\app1.exe";
        app.setAction(blocked ? App::ActionBlock : App::ActionAllow);
        app.applyChild = true;
        if (ruleId != 0) {
            app.ruleSet = { ruleId };
        }
        ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
    };

    m_confManager.conf().setupDefaultAddressGroups();
    m_confManager.conf().setFilterMode(FirewallConf::ModeBlockAll);

    // All the fields of the list
    const QJsonObject conn = jsonResult({ Control::CommandConn, { "list" } })[0].toObject();
    QJsonObject fields = explain({ "1" });
    for (const QString &key : conn.keys()) {
        ASSERT_EQ(fields[key], conn[key]) << key.toStdString();
    }

    ASSERT_EQ(fields["now"], "blocked");
    ASSERT_EQ(fields["nowReasonText"], "Filter Mode");
    ASSERT_EQ(fields["nowRuleName"], "");
    ASSERT_EQ(fields["nowZoneName"], "");
    ASSERT_EQ(fields["hostDependent"], false);
    ASSERT_EQ(fields["profileDependent"], false);
    ASSERT_EQ(fields["fileUnknown"], false);

    // Allowed after the connection, its child process too
    addApp(/*blocked=*/false);

    fields = explain({ "1" });
    ASSERT_EQ(fields["blocked"], true);
    ASSERT_EQ(fields["now"], "allowed");
    ASSERT_EQ(fields["nowReasonText"], "Program");
    ASSERT_EQ(explain({ "2" })["now"], "allowed");

    // By the network profile
    Rule rule;
    rule.ruleName = "Private";
    rule.blocked = true;
    rule.ruleText = "profile(private)";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));
    addApp(/*blocked=*/false, rule.ruleId);

    fields = explain({ "1" });
    ASSERT_EQ(fields["now"], "allowed");
    ASSERT_EQ(fields["profileDependent"], true);

    fields = explain({ "1", "profile=private" });
    ASSERT_EQ(fields["now"], "blocked");
    ASSERT_EQ(fields["nowRuleName"], "Private");
    ASSERT_EQ(fields["profileDependent"], true);
}

TEST_F(ControlCommandConnTest, explainErrors)
{
    const auto explain = [](const QVariantList &args) {
        return process({ Control::CommandExplain, args }, Control::CmdLineFull);
    };

    for (const char *connId : { "3", "0", "-1", "a" }) {
        const ProcessCommandResult r = explain({ connId });
        ASSERT_EQ(r.errorCode, Control::ErrorNotFound) << connId;
        ASSERT_EQ(r.errorMessage, QString("Connection not found: ") + connId);
    }

    ASSERT_EQ(explain({ "1", "profile=home" }).errorMessage, "Invalid value: profile=home");
    ASSERT_EQ(explain({ "1", "port=1" }).errorMessage, "Invalid field: port=1");
    ASSERT_TRUE(explain({}).errorMessage.startsWith("Usage: explain <conn-id>"));
}
