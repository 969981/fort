#pragma once

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <control/command/controlcommandinterface.h>
#include <control/command/controlcommandpending.h>
#include <control/command/controlcommandpublisher.h>
#include <control/command/controlcommandspeedlimit.h>

#include "tst_confbindmanager.h"
#include "tst_controlcommandlist.h"

class ControlCommandListFilterTest : public ControlCommandListTest
{
protected:
    // The listed objects' ids, ascending
    static QString listIds(const ControlCommandBase &command, const QVariantList &listArgs);

    // The error message of the list's invalid argument
    static QString listError(const ControlCommandBase &command, const QString &listArg);
};

QString ControlCommandListFilterTest::listIds(
        const ControlCommandBase &command, const QVariantList &listArgs)
{
    QStringList ids;
    for (const QJsonValue &v : json(command, QVariantList { "list" } + listArgs).array()) {
        ids.append(QString::number(v["id"].toInt()));
    }
    ids.sort();

    return ids.join(',');
}

QString ControlCommandListFilterTest::listError(
        const ControlCommandBase &command, const QString &listArg)
{
    const ProcessCommandResult r = process(command, { "list", listArg });

    EXPECT_FALSE(r.ok) << listArg.toStdString();
    EXPECT_EQ(r.errorCode, Control::ErrorInvalidArgument) << listArg.toStdString();

    return r.errorMessage;
}

TEST_F(ControlCommandListFilterTest, prog)
{
    const auto addApp = [&](const QString &path, App::Action action, bool alerted) {
        App app;
        app.appOriginPath = path;
        app.appPath = FileUtil::normalizePath(path);
        app.appName = FileUtil::fileName(path).left(1) + " name";
        app.notes = "Note " + path.right(5).left(1);
        app.alerted = alerted;
        app.setAction(action);
        ASSERT_TRUE(m_confAppManager.addOrUpdateApp(app));
    };

    addApp("C:\\Test\\a1.exe", App::ActionAllow, false);
    addApp("C:\\Test\\b2.exe", App::ActionBlock, true);
    addApp("C:\\Other\\c3.exe", App::ActionAsk, true);
    addApp("C:\\Other\\d4.exe", App::ActionKillProcess, false);

    // A mask's other paths
    ASSERT_TRUE(process(ControlCommandProg(), { "allow", "C:\\M\\e5.exe\nC:\\M\\f6.exe" }).ok);

    ASSERT_EQ(listIds(ControlCommandProg(), {}), "1,2,3,4,5");

    ASSERT_EQ(listIds(ControlCommandProg(), { "alerted=1" }), "2,3");
    ASSERT_EQ(listIds(ControlCommandProg(), { "alerted=0" }), "1,4,5");
    ASSERT_EQ(m_confAppManager.alertedAppIds().size(), 2);

    ASSERT_EQ(listIds(ControlCommandProg(), { "action=allow" }), "1,5");
    ASSERT_EQ(listIds(ControlCommandProg(), { "action=block" }), "2");
    ASSERT_EQ(listIds(ControlCommandProg(), { "action=ask" }), "3");
    ASSERT_EQ(listIds(ControlCommandProg(), { "action=kill" }), "4");

    ASSERT_EQ(listIds(ControlCommandProg(), { "text=\\TEST\\" }), "1,2");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=other name" }), "3,4");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=b name" }), "2");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=note 4" }), "4");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=f6.exe" }), "5");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=/^[ad] name$" }), "1,4");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=missing" }), "");

    ASSERT_EQ(listIds(ControlCommandProg(), { "text=other", "alerted=1", "action=ask" }), "3");
    ASSERT_EQ(listIds(ControlCommandProg(), { "text=other", "alerted=1", "action=block" }), "");

    for (const char *badArg :
            { "alerted=x", "action=", "action=add", "text=", "text=/", "text=/(" }) {
        ASSERT_EQ(listError(ControlCommandProg(), badArg), QString("Invalid value: ") + badArg);
    }

    ASSERT_EQ(listError(ControlCommandProg(), "alert=1"), "Invalid field: alert=1");
}

TEST_F(ControlCommandListFilterTest, rule)
{
    for (const QString &name : { "Rule 0", "Rule 1" }) {
        Rule rule;
        rule.ruleName = name;
        rule.notes = "Note " + name.right(1);
        rule.ruleText = "tcp(443)";
        ASSERT_TRUE(m_confRuleManager.addOrUpdateRule(rule));
    }

    ASSERT_EQ(listIds(ControlCommandRule(), {}), "1,2");
    ASSERT_EQ(listIds(ControlCommandRule(), { "text=rule 0" }), "1");
    ASSERT_EQ(listIds(ControlCommandRule(), { "text=NOTE 1" }), "2");
    ASSERT_EQ(listIds(ControlCommandRule(), { "text=/^rule 0$" }), "1");

    // Not by the rule's text, as in the Rules window
    ASSERT_EQ(listIds(ControlCommandRule(), { "text=443" }), "");

    ASSERT_EQ(listError(ControlCommandRule(), "text=/("), "Invalid value: text=/(");
    ASSERT_EQ(listError(ControlCommandRule(), "txt=a"), "Invalid field: txt=a");
}

TEST_F(ControlCommandListFilterTest, period)
{
    const ControlCommandPeriod command;

    ASSERT_TRUE(list(command).isEmpty());

    ASSERT_TRUE(process(command, { "add", "Always", "1-7", "notes=N" }).ok);
    ASSERT_TRUE(process(command, { "add", "Work", "1-5/09:00-18:00,6,7/10:00-12:00" }).ok);
    ASSERT_TRUE(m_confTimePeriodManager.updateTimePeriodEnabled(2, false));

    // Never active: without week days
    TimePeriod period;
    period.name = "Never";
    period.intervals = { { .weekDays = 0, .timeFrom = "00:00", .timeTo = "00:00" } };
    ASSERT_TRUE(m_confTimePeriodManager.addOrUpdateTimePeriod(period));

    // The disabled one is always active
    ASSERT_EQ(list(command),
            QStringList({ "active=1 enabled=1 id=1 intervals=1-7/00:00-00:00 name=Always notes=N",
                    "active=1 enabled=0 id=2 intervals=1-5/09:00-18:00,6-7/10:00-12:00"
                    " name=Work notes=",
                    "active=0 enabled=1 id=3 intervals= name=Never notes=" }));
}

TEST_F(ControlCommandListFilterTest, speedLimit)
{
    const ControlCommandSpeedLimit command;

    ASSERT_TRUE(list(command).isEmpty());

    SpeedLimit slow;
    slow.periodEnabled = false;
    slow.packetLoss = 40;
    slow.latency = 200;
    slow.kbps = 1024;
    slow.name = "Slow";
    slow.notes = "N";
    ASSERT_TRUE(m_confSpeedLimitManager.addOrUpdateSpeedLimit(slow));

    ASSERT_TRUE(process(ControlCommandPeriod(), { "add", "Work", "1-5" }).ok);

    SpeedLimit upload;
    upload.enabled = false;
    upload.inbound = false;
    upload.periodId = 1;
    upload.kbps = 512;
    upload.bufferSize = 0;
    upload.name = "Upload";
    ASSERT_TRUE(m_confSpeedLimitManager.addOrUpdateSpeedLimit(upload));

    ASSERT_EQ(list(command),
            QStringList({ "bufferSize=150000 enabled=1 id=1 inbound=1 kbps=1024 latency=200"
                          " name=Slow notes=N packetLoss=0.4 period=0 periodEnabled=0",
                    "bufferSize=0 enabled=0 id=2 inbound=0 kbps=512 latency=0"
                    " name=Upload notes= packetLoss=0 period=1 periodEnabled=1" }));

    // A fraction isn't an empty value
    ProcessCommandResult r;
    r.isBrief = true;
    r.listFields = { "id", "packetLoss" };
    ASSERT_TRUE(command.processCommand({ .args = { "list" } }, r));
    ASSERT_EQ(r.errorMessage, "id=1 packetLoss=0.4\nid=2");
}

TEST_F(ControlCommandListFilterTest, interface)
{
    const ControlCommandInterface command;

    ASSERT_TRUE(list(command).isEmpty());

    TestConfBindManager bindManager;
    m_ioc.set<ConfBindManager>(bindManager);
    const auto restoreManager = qScopeGuard([&] { m_ioc.set<ConfBindManager>(m_confBindManager); });

    bindManager.setIp4({ 0x0A080002 });

    Bind vpn;
    vpn.name = "My VPN";
    vpn.adapterGuid = testAdapterGuid;
    ASSERT_TRUE(bindManager.addOrUpdateBind(vpn));

    Bind missing;
    missing.bindUdp = false;
    missing.name = "Missing";
    missing.adapterGuid = "{0}";
    ASSERT_TRUE(bindManager.addOrUpdateBind(missing));

    const QString vpnLine = QString("adapter=%1 adapterName=VPN bindUdp=1 id=1 ip4=%2 ip6="
                                    " name=\"My VPN\"")
                                    .arg(testAdapterGuid);
    const QString missingLine = "adapter={0} adapterName= bindUdp=0 id=2 ip4= ip6= name=Missing";

    ASSERT_EQ(list(command), QStringList({ vpnLine.arg("10.8.0.2"), missingLine }));

    // Disconnected
    bindManager.setIp4({});
    bindManager.onAddressesChanged();
    ASSERT_EQ(list(command), QStringList({ vpnLine.arg(""), missingLine }));
}

TEST_F(ControlCommandListFilterTest, publisher)
{
    const ControlCommandPublisher command;

    ASSERT_TRUE(list(command).isEmpty());

    Publisher test;
    test.signer = "CN=Test, O=Test Inc, C=US";
    test.name = "Test";
    test.roots = { "AA", "BB" };
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(test));

    Publisher disabled;
    disabled.signer = "CN=Other, O=Other Inc, C=US";
    disabled.name = "Other";
    disabled.roots = { "CC" };
    ASSERT_TRUE(m_confPublisherManager.addTrustedPublisher(disabled));
    ASSERT_TRUE(m_confPublisherManager.updateTrustedPublisherEnabled(disabled.publisherId, false));

    // Not trusted
    Publisher required;
    required.signer = "CN=Required, O=Required Inc, C=US";
    required.name = "Required";
    required.roots = { "DD" };
    ASSERT_TRUE(m_confPublisherManager.addPublisher(required));

    ASSERT_EQ(list(command),
            QStringList({ "enabled=1 id=1 name=Test roots=AA,BB"
                          " signer=\"CN=Test, O=Test Inc, C=US\"",
                    "enabled=0 id=2 name=Other roots=CC"
                    " signer=\"CN=Other, O=Other Inc, C=US\"" }));

    const QJsonArray array = json(command, { "list" }).array();
    ASSERT_EQ(array.size(), 2);
    ASSERT_EQ(array[0]["roots"].toArray(), QJsonArray({ "AA", "BB" }));
    ASSERT_EQ(array[1]["enabled"].toBool(true), false);
}

TEST_F(ControlCommandListFilterTest, unknownArg)
{
    const auto checkErrors = [](const ControlCommandBase &command) {
        ASSERT_EQ(listError(command, "limt=5"), "Invalid field: limt=5");
    };

    checkErrors(ControlCommandGroup());
    checkErrors(ControlCommandPeriod());
    checkErrors(ControlCommandSpeedLimit());
    checkErrors(ControlCommandProxy());
    checkErrors(ControlCommandInterface());
    checkErrors(ControlCommandPublisher());
    checkErrors(ControlCommandScenario());
    checkErrors(ControlCommandZone());
    checkErrors(ControlCommandPending());

    ASSERT_EQ(listError(ControlCommandGroup(), "Group"), "Invalid field: Group");

    const ProcessCommandResult r =
            process(ControlCommandPending(), { "list", "C:\\a.exe", "C:\\b.exe" });
    ASSERT_FALSE(r.ok);
    ASSERT_EQ(r.errorMessage, "Invalid field: C:\\b.exe");
}
