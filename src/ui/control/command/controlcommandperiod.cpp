#include "controlcommandperiod.h"

#include <conf/conftimeperiodmanager.h>
#include <conf/timeperiod.h>
#include <fortglobal.h>
#include <util/dateutil.h>

#include "controlcommandutil.h"
#include "controlobjectutil.h"

using namespace Fort;

namespace {

enum PeriodAction : qint8 {
    PeriodActionInvalid = -1,
    PeriodActionAdd = 0,
    PeriodActionDel,
    PeriodActionList,
};

QStringList periodActionNames()
{
    // Sync with enum PeriodAction
    return { "add", "del", "list" };
}

PeriodAction periodActionByText(const QString &commandText)
{
    return PeriodAction(periodActionNames().indexOf(commandText));
}

int periodActionArgsCount(PeriodAction periodAction)
{
    switch (periodAction) {
    case PeriodActionAdd:
        return 3; // with the <intervals> argument
    case PeriodActionList:
        return 1;
    default:
        return 2;
    }
}

bool addTimePeriod(ProcessCommandResult &r, const QVariantList &args)
{
    TimePeriod period;
    period.name = args.value(1).toString();

    if (period.name.isEmpty()) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "<period-name> is empty");
    }

    if (!TimePeriod::parseIntervals(args.value(2).toString(), period.intervals)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorInvalidArgument, "Invalid intervals: " + args.value(2).toString());
    }

    QVariantMap fields = { { "enabled", period.enabled }, { "notes", period.notes } };

    if (!ControlCommandUtil::parseFieldArgs(args, 3, fields, r))
        return false;

    period.enabled = fields["enabled"].toBool();
    period.notes = fields["notes"].toString();

    if (!confTimePeriodManager()->addOrUpdateTimePeriod(period)) {
        return ControlCommandUtil::setErrorResult(
                r, Control::ErrorFailed, "Cannot save the Time Period");
    }

    return ControlCommandUtil::setIdResult(r, period.periodId);
}

bool deleteTimePeriod(ProcessCommandResult &r, const QVariantList &args)
{
    const quint8 periodId =
            ControlObjectUtil::findId(ControlObjectUtil::ObjectPeriod, args.value(1).toString(), r);

    if (periodId == 0)
        return false;

    return ControlCommandUtil::checkActionResult(r,
            confTimePeriodManager()->deleteTimePeriod(periodId), "Cannot delete the Time Period");
}

QVariantMap periodObject(const TimePeriod &period)
{
    return {
        { "enabled", period.enabled },
        { "active", period.isActive(DateUtil::now()) },
        { "id", QVariant::fromValue(period.periodId) },
        { "name", period.name },
        { "notes", period.notes },
        { "intervals", period.intervalsCode() },
    };
}

bool listTimePeriods(ProcessCommandResult &r, const QVariantList &args)
{
    return ControlCommandUtil::listObjects(
            r, args,
            [](const auto &func) { return confTimePeriodManager()->walkTimePeriods(func); },
            periodObject);
}

}

ControlCommandHelp ControlCommandPeriod::help() const
{
    return {
        .summary = "Manage the Time Periods",
        .usages = { "period list", "period add <period-name> <intervals> [<key>=<value>...]",
                "period del <period>" },
        .notes = { "<period>: its id or unique name",
                "<intervals>: <days>/<hh:mm>-<hh:mm>,... e.g. 1-5/09:00-18:00,6,7/10:00-12:00",
                "<key>: enabled, notes",
                "list: active=1 when the objects of the period are applied now;"
                " a disabled period doesn't limit them, so it's always active",
                ControlCommandHelp::listNote },
    };
}

bool ControlCommandPeriod::checkArgs(const QVariantList &args, ProcessCommandResult &r) const
{
    const PeriodAction periodAction = periodActionByText(args.value(0).toString());

    if (periodAction == PeriodActionInvalid || args.size() < periodActionArgsCount(periodAction)) {
        return setUsageResult(r);
    }

    return true;
}

bool ControlCommandPeriod::isReadOnly(const QVariantList &args) const
{
    return periodActionByText(args.value(0).toString()) == PeriodActionList;
}

bool ControlCommandPeriod::processCommand(
        const ProcessCommandArgs &p, ProcessCommandResult &r) const
{
    const PeriodAction periodAction = periodActionByText(p.args.value(0).toString());

    switch (periodAction) {
    case PeriodActionAdd:
        return addTimePeriod(r, p.args);
    case PeriodActionList:
        return listTimePeriods(r, p.args);
    default: // Del
        return deleteTimePeriod(r, p.args);
    }
}
