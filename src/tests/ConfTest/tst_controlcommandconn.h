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
