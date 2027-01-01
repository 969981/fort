#include "overviewcontroller.h"

#include <form/opt/pages/optmainpage.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

#include "overviewmodel.h"

using namespace Fort;

namespace {

// The Options' tab solving the problem, -1 for another window
int optionsTabByType(ProblemItem::Type type)
{
    switch (type) {
    case ProblemItem::TypeFilter:
        return OptMainPage::TabOptions;
    case ProblemItem::TypeDns:
        return OptMainPage::TabDns;
    case ProblemItem::TypeCountries:
        return OptMainPage::TabSchedule;
    case ProblemItem::TypeQuota:
        return OptMainPage::TabStatistics;
    default:
        return -1;
    }
}

}

OverviewController::OverviewController(QObject *parent) :
    BaseController(parent), m_overviewModel(new OverviewModel(this))
{
}

void OverviewController::initialize()
{
    overviewModel()->initialize();
}

void OverviewController::activateItem(int row)
{
    auto windowManager = Fort::windowManager();

    // Copied: the model may be reset while the password is asked
    const ProblemItem item = overviewModel()->itemAt(row);

    const int optionsTab = optionsTabByType(item.type);
    if (optionsTab != -1) {
        windowManager->showOptionsWindowTab(optionsTab);
        return;
    }

    switch (item.type) {
    case ProblemItem::TypeDriver: {
        windowManager->showInstallationWindow();
    } break;
    case ProblemItem::TypeProxy: {
        windowManager->showProxiesWindow();
    } break;
    case ProblemItem::TypeZone: {
        windowManager->showZonesWindowZone(item.zoneId);
    } break;
    case ProblemItem::TypeAlerts: {
        windowManager->showProgramAlertWindow();
    } break;
    default:
        break;
    }
}
