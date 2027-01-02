#pragma once

#include <appinfo/appinfo.h>
#include <conf/filtersimconn.h>
#include <rpc/confmanagerrpc.h>

#include "tst_controlcommandmode.h"

// Of the logged connections
class ControlCommandConnTest : public ControlCommandModeTest
{
protected:
    void SetUp() override;

    // Up to the id 12000: of many.exe, the last 100 are of the last minutes, and some of rare.exe
    void addManyConns();

    // The listed connections' ids, separated by commas
    static QString connIds(const QVariantList &listArgs);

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

void ControlCommandConnTest::addManyConns()
{
    ASSERT_TRUE(m_statConnManager.sqliteDb()->executeStr(QString(
            "INSERT INTO app(app_id, path, creat_time)"
            "  VALUES(3, 'C:\\test\\many.exe', 0), (4, 'C:\\test\\rare.exe', 0);"
            "WITH RECURSIVE n(i) AS (SELECT 3 UNION ALL SELECT i + 1 FROM n WHERE i < 12000)"
            "INSERT INTO conn(app_id, conn_time, process_id, reason, blocked, inherited,"
            "    inbound, ip_proto, local_port, remote_port, local_ip, remote_ip)"
            "  SELECT CASE WHEN i IN (2000, 2001, 5000, 5001, 7000, 7001) THEN 4 ELSE 3 END,"
            "    %1 - (CASE WHEN i > 11900 THEN 60 ELSE 7200 END), 1, 0, 0, 0, 0, 6, 1, 1, 1, 1"
            "    FROM n;")
                    .arg(DateUtil::getUnixTime())));
}

QString ControlCommandConnTest::connIds(const QVariantList &listArgs)
{
    const ProcessCommandResult r =
            process({ Control::CommandConn,
                            QVariantList { "list" } + listArgs + QVariantList { "fields=id" } },
                    Control::CmdLineReadOnly);
    EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();

    return QString(r.errorMessage).remove("id=").split('\n').join(',');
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

// The windows are of 5000 ids: from the last one down, or from the "after" one up
TEST_F(ControlCommandConnTest, listWindows)
{
    addManyConns();

    const QString rarePath = "C:\\test\\rare.exe";

    ASSERT_EQ(connIds({ rarePath }), "2000,2001,5000,5001,7000,7001");
    ASSERT_EQ(connIds({ rarePath, "limit=1" }), "7001");
    ASSERT_EQ(connIds({ rarePath, "limit=2" }), "7000,7001");
    ASSERT_EQ(connIds({ rarePath, "limit=5" }), "2001,5000,5001,7000,7001");

    ASSERT_EQ(connIds({ rarePath, "after=0" }), "2000,2001,5000,5001,7000,7001");
    ASSERT_EQ(connIds({ rarePath, "after=0", "limit=3" }), "2000,2001,5000");
    ASSERT_EQ(connIds({ rarePath, "after=0", "limit=4" }), "2000,2001,5000,5001");
    ASSERT_EQ(connIds({ rarePath, "after=5000" }), "5001,7000,7001");
    ASSERT_EQ(connIds({ rarePath, "after=7001" }), "");

    // With the child process's one
    ASSERT_EQ(connIds({ "C:\\test\\app1.exe" }), "1,2");
    ASSERT_EQ(connIds({ "C:\\test\\none.exe" }), "");

    // All of more than a window
    const QStringList lastIds = connIds({ "limit=5001" }).split(',');
    ASSERT_EQ(lastIds.size(), 5001);
    ASSERT_EQ(lastIds.first(), "7000");
    ASSERT_EQ(lastIds.last(), "12000");

    const QStringList firstIds = connIds({ "limit=5001", "after=0" }).split(',');
    ASSERT_EQ(firstIds.size(), 5001);
    ASSERT_EQ(firstIds.first(), "1");
    ASSERT_EQ(firstIds.last(), "5001");

    ASSERT_EQ(connIds({ "limit=20000" }).split(',').size(), 12000);

    ASSERT_EQ(connIds({ "after=11999" }), "12000");
    ASSERT_EQ(connIds({ "after=12000" }), "");
    ASSERT_EQ(connIds({ "after=9223372036854775807" }), "");
}

TEST_F(ControlCommandConnTest, listProgramSince)
{
    addManyConns();

    const QString manyPath = "C:\\test\\many.exe";
    const QString rarePath = "C:\\test\\rare.exe";

    ASSERT_EQ(connIds({ manyPath, "since=10m", "limit=1000" }).split(',').size(), 100);
    ASSERT_EQ(connIds({ manyPath, "since=10m", "limit=1" }), "12000");
    ASSERT_EQ(connIds({ manyPath, "since=10m", "limit=2", "after=0" }), "11901,11902");
    ASSERT_EQ(connIds({ manyPath, "since=10s" }), "");

    ASSERT_EQ(connIds({ rarePath, "since=10m" }), "");
    ASSERT_EQ(connIds({ rarePath, "since=3h" }), "2000,2001,5000,5001,7000,7001");
}

TEST_F(ControlCommandConnTest, listBusy)
{
    addManyConns();
    m_settings.setPassword("password");

    const auto spendBudget = [&](qint64 msecs) {
        QElapsedTimer timer;
        timer.start();
        m_statConnManager.listBudget().spend(msecs, timer.msecsSinceReference());
    };
    const auto listResult = [](const QVariantList &listArgs) {
        return process({ Control::CommandConn, QVariantList { "list" } + listArgs },
                Control::CmdLineReadOnly);
    };

    // The last msec is enough to skip the old connections, but not to search in them
    spendBudget(999);
    ASSERT_EQ(connIds({ "C:\\test\\rare.exe", "since=10s" }), "");

    const ProcessCommandResult r = listResult({ "host=a.com" });
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorCode, Control::ErrorBusy);
    ASSERT_TRUE(r.hint.contains("since="));

    spendBudget(5000);

    const QVariantList listsArgs[] = { {}, { "limit=1" }, { "C:\\test\\none.exe" } };

    for (const QVariantList &listArgs : listsArgs) {
        ASSERT_EQ(listResult(listArgs).errorCode, Control::ErrorBusy);
    }

    // The client with the password isn't limited
    QLocalSocket socket;
    ControlWorker w(&socket);
    w.setIsClientValidated(true);
    w.setPasswordHash(m_settings.passwordHash());

    for (const QVariantList &listArgs : listsArgs) {
        ASSERT_TRUE(process({ Control::CommandConn, QVariantList { "list" } + listArgs },
                Control::CmdLineReadOnly, w)
                        .ok);
    }

    // Nor without a password set
    m_settings.setPassword({});
    ASSERT_EQ(connIds({ "limit=1" }), "12000");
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

// Without the password the file isn't opened: its last check is taken
TEST_F(ControlCommandConnTest, simulateLimitedFile)
{
    Q_INIT_RESOURCE(appinfo_migrations);
    m_appInfoManager.setUp();

    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    publisher.name = "Test";
    publisher.roots = { "0123456789ABCDEF0123456789ABCDEF01234567" };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    // The missing file
    const QString filePath = FileUtil::normalizePath(m_dir.filePath("app.exe"));

    App app;
    app.appOriginPath = app.appPath = filePath;
    app.setAction(App::ActionAsk);
    app.trustPublisher = true;
    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    m_confManager.conf().setupDefaultAddressGroups();

    QString simulatedPath = filePath;

    const auto simulate = [&](Control::CmdLineMode cmdLineMode) {
        const ProcessCommandResult r = process(
                { Control::CommandSimulate, { simulatedPath, "1.1.1.1", "--json" } }, cmdLineMode);
        EXPECT_TRUE(r.ok) << r.errorMessage.toStdString();

        return QJsonDocument::fromJson(r.errorMessage.toUtf8()).object();
    };

    // Seen as a missing one
    QJsonObject fields = simulate(Control::CmdLineReadOnly);
    ASSERT_EQ(fields["fileChecked"], true);
    ASSERT_EQ(fields["fileUnknown"], false);
    ASSERT_EQ(fields["fileUnverified"], true);

    m_settings.setPassword("password");

    ASSERT_EQ(simulate(Control::CmdLineReadOnly)["fileUnknown"], true);
    ASSERT_EQ(simulate(Control::CmdLineConfirmed)["fileUnknown"], true);

    // Looked up without its signature, then with it
    const auto setSignStatus = [&](AppInfo::SignStatus signStatus) {
        return m_appInfoManager.sqliteDb()->executeStr(QString(
                "INSERT OR REPLACE INTO app(path, sign_status, file_id) VALUES('%1', %2, 1);")
                        .arg(filePath)
                        .arg(int(signStatus))
                        .toUtf8());
    };

    ASSERT_TRUE(setSignStatus(AppInfo::SignNone));
    ASSERT_EQ(simulate(Control::CmdLineReadOnly)["fileUnknown"], true);

    ASSERT_TRUE(setSignStatus(AppInfo::SignUnsigned));
    fields = simulate(Control::CmdLineReadOnly);
    ASSERT_EQ(fields["fileUnknown"], false);
    ASSERT_EQ(fields["fileUnverified"], false);

    // The case of the path's letters doesn't matter
    simulatedPath = filePath.toUpper();
    ASSERT_EQ(simulate(Control::CmdLineReadOnly)["fileUnknown"], false);

    // The unlocked Fort checks the file itself
    m_settings.setPasswordChecked(true);
    ASSERT_EQ(simulate(Control::CmdLineReadOnly)["fileUnverified"], true);
}

TEST_F(ControlCommandConnTest, simulateBusy)
{
    m_confManager.conf().setupDefaultAddressGroups();
    m_settings.setPassword("password");

    QLocalSocket socket;
    ControlWorker w(&socket);

    // The service's answer to a client, which hides that it has no password
    const auto simulateRpc = [&] {
        FilterSimConn simConn;
        simConn.appPath = "C:\\test\\app1.exe";

        const QVariantList args = ConfManagerRpc::simConnToVarList(simConn);
        ProcessCommandResult r;

        ConfManagerRpc::processServerCommand(
                {
                        .worker = &w,
                        .command = Control::Rpc_ConfManager_simulateConn,
                        .args = args,
                },
                r);
        EXPECT_TRUE(r.ok);

        return ConfManagerRpc::varListToSimConn(r.args);
    };

    FilterSimConn simConn = simulateRpc();
    ASSERT_TRUE(simConn.limited);
    ASSERT_FALSE(simConn.busy);

    for (int i = 0; i < 2000 && !simConn.busy; ++i) {
        simConn = simulateRpc();
    }
    ASSERT_TRUE(simConn.busy);

    const Command commands[] = {
        { Control::CommandSimulate, { "a.exe", "1.1.1.1" } },
        { Control::CommandExplain, { "1" } },
    };

    for (const Command &command : commands) {
        // The time may be restored meanwhile for one
        ProcessCommandResult r = process(command, Control::CmdLineReadOnly);
        if (r.ok) {
            r = process(command, Control::CmdLineReadOnly);
        }
        ASSERT_EQ(r.errorCode, Control::ErrorBusy) << command.toString();
    }

    // The client with the password isn't limited
    w.setIsClientValidated(true);
    simConn = simulateRpc();
    ASSERT_FALSE(simConn.limited);
    ASSERT_FALSE(simConn.busy);

    w.setPasswordHash(m_settings.passwordHash());
    for (const Command &command : commands) {
        ASSERT_TRUE(process(command, Control::CmdLineReadOnly, w).ok) << command.toString();
    }
}
