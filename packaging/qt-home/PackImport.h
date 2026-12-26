#pragma once

#include <QFutureWatcher>
#include <QMap>
#include <QUrl>

// A review carries fingerprints, never open file handles or decoded audio.
struct PackReview {
    QString source, folder, name, error;
    QMap<QString, QByteArray> files;
};

class PackImport : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool ready READ ready NOTIFY changed)
    Q_PROPERTY(bool added READ added NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
public:
    explicit PackImport(const QString &cli);
    bool busy() const { return action != Idle; }
    bool ready() const { return !busy() && !installed && !review.files.isEmpty(); }
    bool added() const { return installed; }
    QString message() const { return notice; }
    QString name() const { return review.name; }
    Q_INVOKABLE void reset();
    Q_INVOKABLE void check(const QUrl &source);
    Q_INVOKABLE void add();
    Q_INVOKABLE void openFolder();

signals:
    void changed();

private:
    enum Action { Idle, Check, Add, Open };
    void start(Action next, const QString &source = {});
    static PackReview run(const QString &cli, Action action, const QString &source,
                          const PackReview &previous);
    QString cli, notice;
    Action action = Idle;
    PackReview review;
    bool installed = false;
    QFutureWatcher<PackReview> watcher;
};
