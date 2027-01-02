#pragma once

#include <QProcess>
#include <QSignalSpy>

#include <appinfo/appinfo.h>
#include <conf/filtersimconn.h>
#include <dns/dnsmanager.h>
#include <rpc/confmanagerrpc.h>
#include <util/stringutil.h>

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

    // The program's file is checked by its publisher
    void addPublisherApp(const QString &normPath);
};

// The commands of "fix" are run as they are printed
class ControlCommandFixTest : public ControlCommandConnTest
{
protected:
    static constexpr char testAddress[] = "203.0.113.7";
    static constexpr char otherAddress[] = "198.51.100.1";

    void SetUp() override;

    static QJsonObject simulate(
            const QString &appPath, const QString &address, const QVariantList &args = {});

    // The scopes' names of the fix
    static QStringList fixScopes(const QJsonObject &fields);
    static QStringList fixCommands(const QJsonObject &fields, const QString &scope);

    static void runCommands(const QStringList &commands);

    void saveApp(App &app);
    quint16 addRule(Rule rule);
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

void ControlCommandConnTest::addPublisherApp(const QString &normPath)
{
    Publisher publisher;
    publisher.signer = "CN=Test, O=Test Inc, C=US";
    publisher.name = "Test";
    publisher.roots = { "0123456789ABCDEF0123456789ABCDEF01234567" };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(publisher));

    App app;
    app.appOriginPath = app.appPath = normPath;
    app.setAction(App::ActionAsk);
    app.trustPublisher = true;
    app.publisherId = publisher.publisherId;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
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

    ASSERT_EQ(connIds({ "limit=10000" }).split(',').size(), 10000);

    ASSERT_EQ(connIds({ "after=11999" }), "12000");
    ASSERT_EQ(connIds({ "after=12000" }), "");
    ASSERT_EQ(connIds({ "after=9223372036854775807" }), "");
}

TEST_F(ControlCommandConnTest, listLimit)
{
    for (const char *arg : { "limit=0", "limit=-1", "limit=10001", "limit=1000000" }) {
        const ProcessCommandResult r =
                process({ Control::CommandConn, { "list", arg } }, Control::CmdLineFull);
        ASSERT_FALSE(r.ok) << arg;
        ASSERT_EQ(r.errorCode, Control::ErrorInvalidArgument) << arg;
        ASSERT_EQ(r.errorMessage, QString("Invalid value: ") + arg);
        ASSERT_TRUE(r.hint.contains("after="));
    }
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
    ASSERT_TRUE(fields["hint"].toString().contains("profile="));

    fields = explain({ "1", "profile=public" });
    ASSERT_EQ(fields["now"], "allowed");
    ASSERT_EQ(fields["profileDependent"], true);
    ASSERT_TRUE(fields["hint"].toString().startsWith("Nothing to fix"));

    fields = explain({ "1", "profile=private" });
    ASSERT_EQ(fields["now"], "blocked");
    ASSERT_EQ(fields["nowRuleName"], "Private");
    ASSERT_EQ(fields["profileDependent"], true);
}

// The names are known to the driver by the DNS Forwarder's answers
TEST_F(ControlCommandConnTest, explainHostDependent)
{
    class TestDnsManager : public DnsManager
    {
    public:
        TestDnsManager() { setStatus({ .status = DnsForwarderStatus::StatusStarted }); }
    };

    TestDnsManager dnsManager;
    m_ioc.set<DnsManager>(dnsManager);

    m_confManager.conf().setupDefaultAddressGroups();

    Rule rule;
    rule.ruleName = "Host";
    rule.blocked = true;
    rule.ruleText = "host(example.com)";
    ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));

    App app;
    app.appOriginPath = app.appPath = "C:\\test\\app1.exe";
    app.setAction(App::ActionAllow);
    app.ruleSet = { rule.ruleId };
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));

    const QJsonObject fields = jsonResult({ Control::CommandExplain, { "1" } }).object();
    ASSERT_EQ(fields["now"], "allowed");
    ASSERT_EQ(fields["profileDependent"], false);
    ASSERT_EQ(fields["hostDependent"], true);
    ASSERT_TRUE(fields["hint"].toString().contains("host="));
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

    // The missing file
    const QString filePath = FileUtil::normalizePath(m_dir.filePath("app.exe"));
    ASSERT_NO_FATAL_FAILURE(addPublisherApp(filePath));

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

// The path typed in another case of its letters is of the same file's record
TEST_F(ControlCommandConnTest, simulateFilePathCase)
{
    Q_INIT_RESOURCE(appinfo_migrations);
    m_appInfoManager.setUp();

    const QString filePath = m_dir.filePath("File.exe");
    ASSERT_TRUE(FileUtil::writeFile(filePath, "A"));

    const QString normPath = FileUtil::normalizePath(filePath);
    ASSERT_NO_FATAL_FAILURE(addPublisherApp(normPath));

    m_confManager.conf().setupDefaultAddressGroups();

    const auto isFileUnknown = [&](const QString &path) {
        const QJsonObject fields =
                jsonResult({ Control::CommandSimulate, { path, "1.1.1.1" } }).object();
        EXPECT_EQ(fields["fileChecked"], true);

        return fields["fileUnknown"].toBool();
    };

    QSignalSpy lookupSpy(&m_appInfoManager, &AppInfoManager::lookupInfoUrgentFinished);

    // Checked once for all the cases
    ASSERT_TRUE(isFileUnknown(filePath));
    ASSERT_TRUE(lookupSpy.wait());

    for (const QString &path : { filePath, filePath.toUpper(), normPath }) {
        ASSERT_FALSE(isFileUnknown(path)) << path.toStdString();
    }

    ASSERT_EQ(lookupSpy.size(), 1);
    ASSERT_EQ(lookupSpy.at(0).at(0).toString(), normPath);

    ASSERT_EQ(DbQuery(m_appInfoManager.sqliteDb())
                      .sql("SELECT group_concat(path) FROM app;")
                      .execute()
                      .toString(),
            normPath);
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

void ControlCommandFixTest::SetUp()
{
    ControlCommandConnTest::SetUp();

    m_confManager.conf().setupDefaultAddressGroups();
    m_confManager.conf().setFilterMode(FirewallConf::ModeBlockAll);
}

QJsonObject ControlCommandFixTest::simulate(
        const QString &appPath, const QString &address, const QVariantList &args)
{
    return jsonResult({ Control::CommandSimulate, QVariantList { appPath, address } + args })
            .object();
}

QStringList ControlCommandFixTest::fixScopes(const QJsonObject &fields)
{
    QStringList scopes;
    for (const QJsonValue &option : fields["fix"].toArray()) {
        scopes << option["scope"].toString();
    }

    return scopes;
}

QStringList ControlCommandFixTest::fixCommands(const QJsonObject &fields, const QString &scope)
{
    const QJsonValue option = fields["fix"].toArray().at(fixScopes(fields).indexOf(scope));

    return option["commands"].toVariant().toStringList();
}

void ControlCommandFixTest::runCommands(const QStringList &commands)
{
    ASSERT_FALSE(commands.isEmpty());

    for (const QString &commandLine : commands) {
        QStringList args = QProcess::splitCommand(commandLine);
        ASSERT_EQ(args.takeFirst(), "FortCtl");

        const Control::Command command = Control::commandByName(args.takeFirst());
        const ProcessCommandResult r =
                process({ command, QVariant(args).toList() }, Control::CmdLineFull);
        ASSERT_TRUE(r.ok) << commandLine.toStdString() << r.errorMessage.toStdString();
    }
}

void ControlCommandFixTest::saveApp(App &app)
{
    app.appPath = FileUtil::normalizePath(StringUtil::firstLine(app.appOriginPath));
    app.checkFileChanges = false;
    ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
}

quint16 ControlCommandFixTest::addRule(Rule rule)
{
    EXPECT_TRUE(m_confRuleManager.addOrUpdateRule(rule));

    return rule.ruleId;
}

TEST_F(ControlCommandFixTest, commands)
{
    const QJsonObject fields = simulate("C:\\Test\\App.exe", testAddress);

    ASSERT_EQ(fields["result"], "blocked");
    ASSERT_EQ(fields["hint"], "");
    ASSERT_EQ(fixScopes(fields), QStringList({ "address", "program" }));
    ASSERT_EQ(fixCommands(fields, "address"),
            QStringList({ R"(FortCtl rule add "App.exe: 203.0.113.7" )"
                          R"-("text=203.0.113.7:tcp(443)" terminate=1 terminateAction=block)-",
                    R"(FortCtl prog block "C:\Test\App.exe")",
                    R"(FortCtl prog add-rule "C:\Test\App.exe" "App.exe: 203.0.113.7")",
                    R"(FortCtl prog allow "C:\Test\App.exe")" }));
    ASSERT_EQ(fixCommands(fields, "program"),
            QStringList({ R"(FortCtl prog allow "C:\Test\App.exe")" }));

    // The commands are of the JSON only
    const ProcessCommandResult r =
            process({ Control::CommandSimulate, { "C:\\test\\app.exe", testAddress } },
                    Control::CmdLineFull);
    ASSERT_TRUE(r.errorMessage.contains("hint="));
    ASSERT_FALSE(r.errorMessage.contains("fix="));
}

TEST_F(ControlCommandFixTest, address)
{
    struct TestConn
    {
        QString text; // the rule's one after the address
        QString address;
        QString otherAddress;
        QVariantList args;
    };

    const TestConn conns[] = {
        { "tcp(443)", testAddress, otherAddress, {} },
        { "udp(53)", testAddress, otherAddress, { "proto=udp", "port=53" } },
        { "proto(tcp)", testAddress, otherAddress, { "port=0" } },
        { "proto(icmp)", testAddress, otherAddress, { "proto=icmp" } },
        { "proto(gre)", testAddress, otherAddress, { "proto=47" } },
        { "proto(200)", testAddress, otherAddress, { "proto=200" } },
        { "proto(tcp):local_port(3389):dir(in)", testAddress, otherAddress,
                { "dir=in", "localPort=3389", "port=50000" } },
        { "proto(udp):dir(in)", testAddress, otherAddress, { "dir=in", "proto=udp" } },
        { "tcp(443)", "2606:4700::1111", "2606:4700::1001", {} },
        { "proto(icmpv6)", "2606:4700::1111", "2606:4700::1001", { "proto=icmpv6" } },
        { "proto(tcp):local_port(3389):dir(in)", "2606:4700::1111", "2606:4700::1001",
                { "dir=in", "localPort=3389" } },
    };

    int index = 0;
    for (const TestConn &conn : conns) {
        // A listed program with its action only, then a new one
        for (const bool isListed : { true, false }) {
            SCOPED_TRACE(
                    QString("%1 %2 %3").arg(conn.address, conn.text).arg(isListed).toStdString());

            const QString appPath = QString("C:\\Test Apps\\app%1.exe").arg(++index);

            if (isListed) {
                App app;
                app.appOriginPath = appPath;
                app.setAction(App::ActionBlock);
                saveApp(app);
            }

            const QJsonObject fields = simulate(appPath, conn.address, conn.args);
            ASSERT_EQ(fields["result"], "blocked");

            const QStringList commands = fixCommands(fields, "address");
            ASSERT_EQ(commands.size(), isListed ? 3 : 4);
            ASSERT_TRUE(commands[0].contains(':' + conn.text + '"')) << commands[0].toStdString();

            runCommands(commands);

            const QJsonObject fixed = simulate(appPath, conn.address, conn.args);
            ASSERT_EQ(fixed["result"], "allowed");
            ASSERT_EQ(fixed["hint"], "");
            ASSERT_TRUE(fixed["fix"].toArray().isEmpty());

            // The rule is to be completed for the next address
            const QJsonObject other = simulate(appPath, conn.otherAddress, conn.args);
            ASSERT_EQ(other["result"], "blocked");
            ASSERT_TRUE(other["fix"].toArray().isEmpty());
            ASSERT_TRUE(other["hint"].toString().contains("Add this connection to the text"));
            ASSERT_TRUE(other["hint"].toString().contains(other["ruleName"].toString()));
        }
    }
}

TEST_F(ControlCommandFixTest, ruleNameUsed)
{
    int index = 0;
    for (const char *suffix : { "", " (2)", " (3)" }) {
        // The same file name of another folder
        const QString path = QString("C:\\test%1\\a.exe").arg(++index);
        const QStringList commands = fixCommands(simulate(path, testAddress), "address");

        ASSERT_TRUE(commands[0].contains(QString("\"a.exe: 203.0.113.7%1\"").arg(suffix)))
                << commands[0].toStdString();
        runCommands(commands);
        ASSERT_EQ(simulate(path, testAddress)["result"], "allowed");
        ASSERT_EQ(simulate(path, otherAddress)["result"], "blocked");
    }
}

TEST_F(ControlCommandFixTest, programFlags)
{
    App app;
    app.appOriginPath = "C:\\test\\a.exe";
    app.blockInbound = app.blockOutbound = app.blockInet = app.blockLan = true;

    for (const App::Action action : { App::ActionAllow, App::ActionBlock }) {
        app.setAction(action);
        saveApp(app);

        const QJsonObject fields = simulate(app.appOriginPath, testAddress);
        ASSERT_EQ(fixScopes(fields), QStringList({ "program" }));

        const QStringList commands = fixCommands(fields, "program");
        ASSERT_EQ(commands[0], R"(FortCtl prog set "C:\test\a.exe" blockOutbound=0 blockInet=0)");
        ASSERT_EQ(commands.size(), app.blocked ? 2 : 1);
        ASSERT_EQ(fields["hint"].toString().contains("blockOutbound"), app.blocked);

        runCommands(commands);
        ASSERT_EQ(simulate(app.appOriginPath, testAddress)["result"], "allowed");
    }

    // The local network
    m_confManager.conf().setFilterLocalNet(true);
    saveApp(app);

    const QStringList commands =
            fixCommands(simulate(app.appOriginPath, "192.168.1.1", { "dir=in" }), "program");
    ASSERT_EQ(commands[0], R"(FortCtl prog set "C:\test\a.exe" blockInbound=0 blockLan=0)");

    // The loopback isn't blocked by blockLan
    m_confManager.conf().setFilterLocals(true);

    const QJsonObject fields = simulate(app.appOriginPath, "127.0.0.1");
    ASSERT_EQ(fields["result"], "blocked");
    ASSERT_EQ(fixCommands(fields, "program")[0],
            R"(FortCtl prog set "C:\test\a.exe" blockOutbound=0)");
    runCommands(fixCommands(fields, "program"));
    ASSERT_EQ(simulate(app.appOriginPath, "127.0.0.1")["result"], "allowed");
}

TEST_F(ControlCommandFixTest, mask)
{
    Rule rule;
    rule.ruleName = "Mask's";
    rule.ruleText = "udp(53)";

    App app;
    app.isWildcard = true;
    app.ruleSet = { addRule(rule) };

    struct TestMask
    {
        QString paths;
        QString appPath;
    };

    const TestMask masks[] = {
        { "C:\\mask\\*.exe", "C:\\mask\\a.exe" },
        { "C:\\several\\a.exe\nC:\\several\\b.exe", "C:\\several\\b.exe" },
    };

    for (const TestMask &mask : masks) {
        app.appId = 0;
        app.appOriginPath = mask.paths;
        app.setAction(App::ActionBlock);
        saveApp(app);

        const QJsonObject fields = simulate(mask.appPath, testAddress);
        ASSERT_EQ(fields["result"], "blocked");
        ASSERT_EQ(fixScopes(fields), QStringList({ "address", "program" }));
        ASSERT_TRUE(fields["hint"].toString().contains("add its own path"));

        runCommands(fixCommands(fields, "address"));

        // The mask isn't changed
        ASSERT_EQ(simulate(mask.appPath, testAddress)["result"], "allowed");
        ASSERT_EQ(simulate(mask.appPath, otherAddress)["result"], "blocked");
        ASSERT_TRUE(m_confAppManager.appById(app.appId).blocked);
        ASSERT_EQ(m_confAppManager.appById(app.appId).ruleSet, app.ruleSet);
    }

    // The mask's flags
    app.appId = 0;
    app.appOriginPath = "C:\\flags\\*.exe";
    app.setAction(App::ActionAllow);
    app.blockInet = true;
    saveApp(app);

    const QJsonObject fields = simulate("C:\\flags\\a.exe", testAddress);
    ASSERT_EQ(fixScopes(fields), QStringList({ "program" }));
    runCommands(fixCommands(fields, "program"));
    ASSERT_EQ(simulate("C:\\flags\\a.exe", testAddress)["result"], "allowed");
    ASSERT_EQ(simulate("C:\\flags\\b.exe", testAddress)["result"], "blocked");
}

TEST_F(ControlCommandFixTest, inherited)
{
    const QVariantList args = { "inherit=C:\\test\\app1.exe" };

    // Not in the list: its path doesn't apply to the child processes
    QJsonObject fields = simulate("C:\\test\\child.exe", testAddress, args);
    ASSERT_TRUE(fields["fix"].toArray().isEmpty());
    ASSERT_TRUE(fields["hint"].toString().contains("\"C:\\test\\app1.exe\""));

    App app;
    app.appOriginPath = "C:\\test\\app1.exe";
    app.applyChild = true;
    app.setAction(App::ActionBlock);
    saveApp(app);

    fields = simulate("C:\\test\\child.exe", testAddress, args);
    ASSERT_EQ(fixScopes(fields), QStringList({ "address", "program" }));
    ASSERT_EQ(fixCommands(fields, "program"),
            QStringList({ R"(FortCtl prog allow "C:\test\app1.exe")" }));

    // Of the logged connection too
    const QJsonObject explained = jsonResult({ Control::CommandExplain, { "2" } }).object();
    ASSERT_EQ(fixCommands(explained, "program"), fixCommands(fields, "program"));

    runCommands(fixCommands(fields, "address"));
    ASSERT_EQ(simulate("C:\\test\\child.exe", testAddress, args)["result"], "allowed");
    ASSERT_EQ(simulate("C:\\test\\child.exe", otherAddress, args)["result"], "blocked");
}

TEST_F(ControlCommandFixTest, specialPath)
{
    const QString paths[] = {
        "C:\\$app\\a.exe",
        "C:\\a`b.exe",
        "C:\\%TEMP%\\a.exe",
        QString("C:\\") + QChar(0x201C) + "a.exe",
        QString("C:\\") + QChar(0x201D) + "a.exe",
        QString("C:\\") + QChar(0x201E) + "a.exe",
        "C:\\*.exe",
    };

    for (const QString &path : paths) {
        const QJsonObject fields = simulate(path, testAddress);
        ASSERT_EQ(fields["result"], "blocked");
        ASSERT_TRUE(fields["fix"].toArray().isEmpty()) << path.toStdString();
        ASSERT_TRUE(fields["hint"].toString().startsWith("No commands")) << path.toStdString();
    }

    // Kept by the double quotes
    const QString path = QString::fromUtf8("C:\\Test's (x86) & [1] {\xD0\x90}\\a, b; #1.exe");

    runCommands(fixCommands(simulate(path, testAddress), "address"));
    ASSERT_EQ(simulate(path, testAddress)["result"], "allowed");
    ASSERT_EQ(simulate(path, otherAddress)["result"], "blocked");
}

TEST_F(ControlCommandFixTest, hints)
{
    App app;
    app.appOriginPath = "C:\\test\\a.exe";

    const auto checkHint = [&](const QString &text) {
        saveApp(app);

        const QJsonObject fields = simulate(app.appOriginPath, testAddress);
        ASSERT_NE(fields["result"], "allowed") << text.toStdString();
        ASSERT_TRUE(fields["fix"].toArray().isEmpty());
        ASSERT_TRUE(fields["hint"].toString().contains(text))
                << text.toStdString() << ": " << fields["hint"].toString().toStdString();
    };

    app.setAction(App::ActionKillProcess);
    checkHint("action=kill");

    app.setAction(App::ActionAsk);
    checkHint("pending list");

    app.setAction(App::ActionAllow);
    app.filtersText = "203.0.113.7:act(block)";
    checkHint("prog set-filters");
    app.filtersText.clear();

    // The own Rule's name is kept as is
    Rule rule;
    rule.ruleName = "Own %1";
    rule.ruleText = "203.0.113.0/24";
    rule.blocked = true;
    app.ruleSet = { addRule(rule) };
    checkHint("The Rule \"Own %1\" blocks what its text describes");

    // The sub-rule blocks
    Rule topRule;
    topRule.ruleName = "Top";
    topRule.ruleSet = app.ruleSet;
    topRule.ruleSetEdited = true;
    app.ruleSet = { addRule(topRule) };
    checkHint("The Rule \"Own %1\" blocks what its text describes");

    // The own Rules are kept by "prog allow"
    app.setAction(App::ActionBlock);
    saveApp(app);
    const QJsonObject fields = simulate(app.appOriginPath, testAddress);
    ASSERT_EQ(fixScopes(fields), QStringList({ "program" }));
    ASSERT_TRUE(fields["hint"].toString().startsWith("No commands for this address only"));

    app.setAction(App::ActionAllow);
    app.ruleSet.clear();

    rule.ruleName = "After";
    rule.ruleType = Rule::GlobalAfterAppsRule;
    addRule(rule);
    checkHint("The global Rule \"After\" is of all programs");
    ASSERT_EQ(simulate(app.appOriginPath, testAddress)["ruleName"], "After");

    rule.ruleName = "Before";
    rule.ruleType = Rule::GlobalBeforeAppsRule;
    addRule(rule);
    checkHint("The global Rule \"Before\" is checked before");
    ASSERT_EQ(simulate(app.appOriginPath, testAddress)["ruleName"], "Before");

    Group group;
    group.groupName = "Games";
    group.enabled = false;
    ASSERT_TRUE(m_confGroupManager.addOrUpdateGroup(group));
    m_confManager.conf().setGroupBlocked(true);
    ASSERT_TRUE(m_confRuleManager.deleteRule(m_confRuleManager.getRulesByName("Before")[0].ruleId));
    app.groups = Group::groupBit(group.groupId);
    checkHint("The program's Groups are off: \"Games\"");

    m_confManager.conf().setBlockInetTraffic(true);
    checkHint("blockInetTraffic");

    m_confManager.conf().setBlockTraffic(true);
    checkHint("blockTraffic");
}

TEST_F(ControlCommandFixTest, explainAllowedNow)
{
    const auto explain = [] { return jsonResult({ Control::CommandExplain, { "1" } }).object(); };

    runCommands(fixCommands(explain(), "address"));

    const QJsonObject fields = explain();
    ASSERT_EQ(fields["now"], "allowed");
    ASSERT_TRUE(fields["fix"].toArray().isEmpty());
    ASSERT_TRUE(fields["hint"].toString().startsWith("Nothing to fix"));
}
