#ifndef OVERVIEWMODEL_H
#define OVERVIEWMODEL_H

#include <util/model/tableitemmodel.h>
#include <util/triggertimer.h>

// A problem needing the user's attention
struct ProblemItem
{
    enum Type : qint8 {
        TypeDriver = 0,
        TypeFilter,
        TypeDns,
        TypeProxy,
        TypeZone,
        TypeCountries,
        TypeQuota,
        TypeAlerts,
    };

    enum Severity : qint8 {
        SeverityWarning = 0,
        SeverityError,
    };

    bool operator==(const ProblemItem &o) const = default;

    Type type = TypeDriver;
    Severity severity = SeverityWarning;
    quint8 zoneId = 0;
    QString text;
};

// The firewall's current problems, collected from the managers on their signals
class OverviewModel : public TableItemModel
{
    Q_OBJECT

public:
    explicit OverviewModel(QObject *parent = nullptr);

    void initialize();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;

    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    const QVector<ProblemItem> &items() const { return m_items; }
    const ProblemItem &itemAt(int row) const { return m_items[row]; }

public slots:
    void reset() override;

protected:
    bool updateTableRow(const QVariantHash &vars, int row) const override;
    TableRow &tableRow() const override { return m_row; }

private:
    void setupDriverManager();
    void setupConfManager();
    void setupDnsManager();
    void setupProxyManager();
    void setupZoneManager();
    void setupTaskManager();
    void setupQuotaManager();
    void setupStatManager();
    void setupAppManager();

private:
    QVector<ProblemItem> m_items;

    TriggerTimer m_quotaTimer; // to check the quotas by the traffic written to the DB

    mutable TableRow m_row;
};

#endif // OVERVIEWMODEL_H
