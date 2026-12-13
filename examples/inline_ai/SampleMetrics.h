#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class ServiceListModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Owned by SampleMetrics")

    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    enum Roles {
        ServiceNameRole = Qt::UserRole + 1,
        StatusRole,
        LatencyMsRole,
        CpuPctRole,
        RpsRole,
    };

    struct ServiceRow {
        QString name;
        QString status;
        int latencyMs = 0;
        int cpuPct = 0;
        int rps = 0;
    };

    explicit ServiceListModel(QObject* parent = nullptr);

    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return static_cast<int>(m_rows.size()); }
    const QList<ServiceRow>& rows() const { return m_rows; }

    void setRows(QList<ServiceRow> rows);
    void recomputeStatuses(int thresholdMs);

signals:
    void countChanged();

private:
    QList<ServiceRow> m_rows;
};

// Live reactive C++ telemetry state exposed to both Scrollback snapshot
// artifacts and full-screen AltScreen interactive artifacts.
class SampleMetrics : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(ServiceListModel* servicesModel READ servicesModel CONSTANT)
    Q_PROPERTY(int alertThresholdMs READ alertThresholdMs WRITE setAlertThresholdMs NOTIFY
                   alertThresholdMsChanged)
    Q_PROPERTY(int healthyCount READ healthyCount NOTIFY summaryChanged)
    Q_PROPERTY(int degradedCount READ degradedCount NOTIFY summaryChanged)
    Q_PROPERTY(int avgLatencyMs READ avgLatencyMs NOTIFY summaryChanged)
    Q_PROPERTY(QVariantList latencyHistory READ latencyHistory NOTIFY summaryChanged)
    Q_PROPERTY(QString lastAction READ lastAction NOTIFY lastActionChanged)

public:
    explicit SampleMetrics(QObject* parent = nullptr);

    ServiceListModel* servicesModel() const { return m_services; }
    int alertThresholdMs() const { return m_alertThresholdMs; }
    void setAlertThresholdMs(int ms);

    int healthyCount() const { return m_healthyCount; }
    int degradedCount() const { return m_degradedCount; }
    int avgLatencyMs() const { return m_avgLatencyMs; }
    QVariantList latencyHistory() const { return m_latencyHistory; }
    QString lastAction() const { return m_lastAction; }

    Q_INVOKABLE void simulateSpike();
    Q_INVOKABLE void ackAlerts();
    Q_INVOKABLE void resetMetrics();
    Q_INVOKABLE void recordAction(const QString& summary);

signals:
    void alertThresholdMsChanged();
    void summaryChanged();
    void lastActionChanged();

private:
    void recomputeSummary();

    ServiceListModel* m_services = nullptr;
    int m_alertThresholdMs = 80;
    int m_healthyCount = 0;
    int m_degradedCount = 0;
    int m_avgLatencyMs = 0;
    QVariantList m_latencyHistory{18, 22, 27, 25, 34, 42, 38, 49, 44, 52};
    QString m_lastAction = QStringLiteral("Ready");
};

class AppConfig : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString providerName READ providerName CONSTANT)
    Q_PROPERTY(QString modelName READ modelName CONSTANT)
    Q_PROPERTY(QString url READ url CONSTANT)
    Q_PROPERTY(QString acpCommand READ acpCommand CONSTANT)
    Q_PROPERTY(QStringList acpArgs READ acpArgs CONSTANT)
    Q_PROPERTY(QString cwd READ cwd CONSTANT)
    Q_PROPERTY(bool allowFs READ allowFs CONSTANT)
    Q_PROPERTY(bool allowTerminal READ allowTerminal CONSTANT)
    Q_PROPERTY(bool useAcp READ useAcp CONSTANT)

public:
    explicit AppConfig(QObject* parent = nullptr);

    static void setCliArgs(QString providerName, QString modelName, QString url,
                           QString acpCommand = {}, QStringList acpArgs = {}, QString cwd = {},
                           bool allowFs = false, bool allowTerminal = false);

    QString providerName() const { return s_providerName; }
    QString modelName() const { return s_modelName; }
    QString url() const { return s_url; }
    QString acpCommand() const { return s_acpCommand; }
    QStringList acpArgs() const { return s_acpArgs; }
    QString cwd() const { return s_cwd; }
    bool allowFs() const { return s_allowFs; }
    bool allowTerminal() const { return s_allowTerminal; }
    bool useAcp() const { return !s_acpCommand.isEmpty(); }

private:
    static QString s_providerName;
    static QString s_modelName;
    static QString s_url;
    static QString s_acpCommand;
    static QStringList s_acpArgs;
    static QString s_cwd;
    static bool s_allowFs;
    static bool s_allowTerminal;
};
