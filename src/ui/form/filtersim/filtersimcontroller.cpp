#include "filtersimcontroller.h"

#include <conf/confmanager.h>
#include <conf/filtersimconn.h>
#include <fortglobal.h>
#include <manager/windowmanager.h>

using namespace Fort;

namespace {

QString simulateErrorText(const FilterSimConn &simConn)
{
    return simConn.busy
            ? FilterSimController::tr("The Service doesn't know the password, e.g. after its"
                                      " restart, and limits the simulations. Try again in some"
                                      " seconds.")
            : FilterSimController::tr("Cannot simulate the connection");
}

}

FilterSimController::FilterSimController(QObject *parent) : BaseController(parent) { }

bool FilterSimController::simulateConn(FilterSimConn &simConn)
{
    if (!confManager()->simulateConn(simConn)) {
        windowManager()->showErrorBox(simulateErrorText(simConn), tr("Filter Simulator"));
        return false;
    }
    return true;
}
