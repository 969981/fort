#include "proxieswindow.h"

#include <QHeaderView>

#include <conf/confmanager.h>
#include <form/controls/tableview.h>
#include <fortglobal.h>
#include <model/proxylistmodel.h>
#include <user/iniuser.h>
#include <util/conf/confutil.h>

#include "proxiescontroller.h"
#include "proxyeditdialog.h"

using namespace Fort;

namespace {

inline constexpr int PROXIES_HEADER_VERSION = 1;

}

ProxiesWindow::ProxiesWindow(QWidget *parent) :
    ListWindow(new ProxiesController(), proxyListModel(), parent)
{
    setupTableProxiesHeader();

    initialize();

    setupFormWindow(iniUser());
}

QString ProxiesWindow::iniGroup() const
{
    return IniUser::proxyWindowGroup();
}

ProxiesController *ProxiesWindow::ctrl() const
{
    return static_cast<ProxiesController *>(ListWindow::ctrl());
}

void ProxiesWindow::saveWindowState(bool /*wasVisible*/)
{
    auto &iniUser = Fort::iniUser();

    saveIniWindowGeometry();

    auto header = listView()->horizontalHeader();
    iniUser.setProxiesHeader(header->saveState());
    iniUser.setProxiesHeaderVersion(PROXIES_HEADER_VERSION);

    confManager()->saveIniUser();
}

void ProxiesWindow::restoreWindowState()
{
    const auto &iniUser = Fort::iniUser();

    restoreIniWindowGeometry(QSize(700, 600));

    if (iniUser.proxiesHeaderVersion() == PROXIES_HEADER_VERSION) {
        auto header = listView()->horizontalHeader();
        header->restoreState(iniUser.proxiesHeader());
    }
}

int ProxiesWindow::listMaxCount() const
{
    return ConfUtil::proxyMaxCount();
}

QString ProxiesWindow::removeConfirmText() const
{
    return tr("Are you sure to remove selected proxy?");
}

void ProxiesWindow::addNewItem()
{
    openProxyEditForm({});
}

void ProxiesWindow::editItem(int row)
{
    const auto &proxyRow = proxyListModel()->proxyRowAt(row);

    openProxyEditForm(proxyRow);
}

void ProxiesWindow::deleteItem(int row)
{
    const auto &proxyRow = proxyListModel()->proxyRowAt(row);
    if (proxyRow.isNull())
        return;

    ctrl()->deleteProxy(proxyRow.proxyId);
}

void ProxiesWindow::retranslateWindowTitle()
{
    this->setWindowTitle(tr("Proxies"));
}

void ProxiesWindow::setupTableProxiesHeader()
{
    auto header = listView()->horizontalHeader();

    header->setSectionResizeMode(int(ProxyListColumn::Name), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Type), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::Address), QHeaderView::Interactive);
    header->setSectionResizeMode(int(ProxyListColumn::ModTime), QHeaderView::Interactive);
    header->setStretchLastSection(true);

    header->resizeSection(int(ProxyListColumn::Name), 250);
    header->resizeSection(int(ProxyListColumn::Type), 70);
    header->resizeSection(int(ProxyListColumn::Address), 200);
    header->resizeSection(int(ProxyListColumn::ModTime), 130);
}

void ProxiesWindow::openProxyEditForm(const ProxyRow &proxyRow)
{
    if (!m_formProxyEdit) {
        m_formProxyEdit = new ProxyEditDialog(ctrl(), this);
    }

    m_formProxyEdit->initialize(proxyRow);

    WidgetWindow::showWidget(m_formProxyEdit);
}
