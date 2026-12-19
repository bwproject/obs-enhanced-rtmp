#include "restreamer-dock.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QMessageBox>
#include <QStringList>
#include <functional>
#include <QLabel>
#include <QLineEdit>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

namespace {
class RestreamerDock final : public QWidget {
public:
    explicit RestreamerDock(QWidget *parent = nullptr) : QWidget(parent), network_(new QNetworkAccessManager(this)) {
        auto *root = new QVBoxLayout(this);
        auto *connection = new QHBoxLayout;
        server_ = new QLineEdit("https://stream.projectbw.ru", this);
        server_->setPlaceholderText("https://restreamer.example.com");
        token_ = new QLineEdit(this);
        token_->setPlaceholderText("JWT access token");
        token_->setEchoMode(QLineEdit::Password);
        auto *connect = new QPushButton("Подключить", this);
        auto *open = new QPushButton("Открыть Restreamer", this);
        connection->addWidget(new QLabel("Сервер:", this));
        connection->addWidget(server_, 2);
        connection->addWidget(new QLabel("JWT:", this));
        connection->addWidget(token_, 2);
        connection->addWidget(connect);
        connection->addWidget(open);
        root->addLayout(connection);

        status_ = new QLabel("Не подключено. Укажите адрес Restreamer и JWT access token.", this);
        root->addWidget(status_);

        tabs_ = new QTabWidget(this);
        processes_ = makeTable({"ID", "Процесс / статус", "Управление"});
        channels_ = makeTable({"Входящий RTMP", "Состояние"});
        destinations_ = makeTable({"ID", "Платформа / назначение", "Статус", "Управление"});
        tabs_->addTab(processes_, "Процессы");
        tabs_->addTab(channels_, "Входящие потоки");
        tabs_->addTab(destinations_, "Платформы");
        logs_ = new QTextEdit(this);
        logs_->setReadOnly(true);
        tabs_->addTab(logs_, "Ответы API");
        root->addWidget(tabs_, 1);

        auto *actions = new QHBoxLayout;
        auto *refresh = new QPushButton("Обновить всё", this);
        auto *addDestination = new QPushButton("Добавить платформу", this);
        actions->addWidget(refresh);
        actions->addWidget(addDestination);
        actions->addStretch();
        root->addLayout(actions);

        connect->setObjectName("connectRestreamer");
        QObject::connect(connect, &QPushButton::clicked, this, [this] { refreshAll(); });
        QObject::connect(refresh, &QPushButton::clicked, this, [this] { refreshAll(); });
        QObject::connect(addDestination, &QPushButton::clicked, this, [this] { createDestination(); });
        QObject::connect(open, &QPushButton::clicked, this, [this] {
            QDesktopServices::openUrl(QUrl(normalizedBase()));
        });

        timer_ = new QTimer(this);
        timer_->setInterval(5000);
        QObject::connect(timer_, &QTimer::timeout, this, [this] { if (!token_->text().isEmpty()) refreshAll(false); });
    }

private:
    QTableWidget *makeTable(const QStringList &headers) {
        auto *table = new QTableWidget(0, headers.size(), this);
        table->setHorizontalHeaderLabels(headers);
        table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
        table->verticalHeader()->hide();
        table->setEditTriggers(QAbstractItemView::NoEditTriggers);
        table->setSelectionBehavior(QAbstractItemView::SelectRows);
        return table;
    }

    QString normalizedBase() const {
        QString base = server_->text().trimmed();
        while (base.endsWith('/')) base.chop(1);
        return base;
    }

    QNetworkRequest request(const QString &path) const {
        QNetworkRequest req(QUrl(normalizedBase() + path));
        req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
        req.setRawHeader("Accept", "application/json");
        req.setRawHeader("Authorization", QByteArray("Bearer ") + token_->text().toUtf8());
        return req;
    }

    void get(const QString &path, std::function<void(QJsonDocument, int, QString)> done) {
        auto *reply = network_->get(request(path));
        QObject::connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
            const auto doc = QJsonDocument::fromJson(reply->readAll());
            done(doc, code, error);
            reply->deleteLater();
        });
    }

    void post(const QString &path, const QJsonObject &body, std::function<void(int, QString)> done) {
        auto *reply = network_->post(request(path), QJsonDocument(body).toJson(QJsonDocument::Compact));
        QObject::connect(reply, &QNetworkReply::finished, this, [reply, done = std::move(done)] {
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            const QString error = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
            done(code, error);
            reply->deleteLater();
        });
    }

    void refreshAll(bool showStatus = true) {
        if (token_->text().trimmed().isEmpty() || normalizedBase().isEmpty()) {
            status_->setText("Укажите URL Restreamer и JWT access token.");
            return;
        }
        if (showStatus) status_->setText("Подключение к Restreamer…");
        refreshProcesses();
        refreshChannels();
        refreshDestinations();
        timer_->start();
    }

    void refreshProcesses() {
        get("/api/v3/process?filter=config,state", [this](QJsonDocument doc, int code, QString error) {
            if (code != 200 || !doc.isArray()) { showError("Процессы", code, error); return; }
            processes_->setRowCount(0);
            for (const auto value : doc.array()) {
                const auto obj = value.toObject();
                const auto config = obj.value("config").toObject();
                const auto state = obj.value("state").toObject();
                const QString id = obj.value("id").toString(config.value("id").toString());
                const QString name = config.value("name").toString(id);
                const QString stateText = state.value("exec").toObject().value("state").toString(
                    state.value("state").toString("неизвестно"));
                const int row = processes_->rowCount(); processes_->insertRow(row);
                processes_->setItem(row, 0, new QTableWidgetItem(id));
                processes_->setItem(row, 1, new QTableWidgetItem(name + " — " + stateText));
                auto *cell = new QWidget(processes_);
                auto *layout = new QHBoxLayout(cell); layout->setContentsMargins(2, 2, 2, 2);
                for (const QString &cmd : {"start", "stop", "restart"}) {
                    auto *button = new QPushButton(cmd, cell);
                    layout->addWidget(button);
                    QObject::connect(button, &QPushButton::clicked, this, [this, id, cmd] {
                        post("/api/v3/process/" + id + "/command", QJsonObject{{"command", cmd}},
                             [this, cmd](int status, QString err) { showAction("Команда " + cmd, status, err); refreshProcesses(); });
                    });
                }
                processes_->setCellWidget(row, 2, cell);
            }
            status_->setText("Подключено к " + normalizedBase());
        });
    }

    void refreshChannels() {
        get("/api/v3/rtmp", [this](QJsonDocument doc, int code, QString error) {
            if (code != 200 || !doc.isArray()) { showError("RTMP", code, error); return; }
            channels_->setRowCount(0);
            for (const auto value : doc.array()) {
                const auto obj = value.toObject();
                const int row = channels_->rowCount(); channels_->insertRow(row);
                channels_->setItem(row, 0, new QTableWidgetItem(obj.value("name").toString()));
                channels_->setItem(row, 1, new QTableWidgetItem("Публикуется"));
            }
        });
    }

    void refreshDestinations() {
        get("/api/v3/destinations", [this](QJsonDocument doc, int code, QString error) {
            if (code != 200 || !doc.isArray()) { showError("Платформы", code, error); return; }
            destinations_->setRowCount(0);
            get("/api/v3/destinations/status", [this, list = doc.array()](QJsonDocument statuses, int statusCode, QString statusError) {
                QJsonObject stateById;
                if (statusCode == 200 && statuses.isArray()) {
                    for (const auto item : statuses.array()) {
                        const auto obj = item.toObject();
                        stateById.insert(obj.value("id").toString(), obj.value("state").toString("unknown"));
                    }
                }
                for (const auto value : list) {
                    const auto obj = value.toObject();
                    const QString id = obj.value("id").toString();
                    const int row = destinations_->rowCount(); destinations_->insertRow(row);
                    destinations_->setItem(row, 0, new QTableWidgetItem(id));
                    destinations_->setItem(row, 1, new QTableWidgetItem(obj.value("name").toString() + " (" + obj.value("provider").toString() + ")"));
                    destinations_->setItem(row, 2, new QTableWidgetItem(stateById.value(id, "stopped").toString()));
                    auto *cell = new QWidget(destinations_);
                    auto *layout = new QHBoxLayout(cell); layout->setContentsMargins(2, 2, 2, 2);
                    auto *start = new QPushButton("Запустить", cell);
                    auto *stop = new QPushButton("Остановить", cell);
                    layout->addWidget(start);
                    layout->addWidget(stop);
                    QObject::connect(start, &QPushButton::clicked, this, [this, id] {
                        if (channels_->rowCount() == 0) {
                            QMessageBox::warning(this, "Нет входящего потока", "Сначала запустите публикацию в OBS на Restreamer.");
                            return;
                        }
                        const QString source = channels_->item(0, 0)->text();
                        post("/api/v3/destinations/" + id + "/start", QJsonObject{{"source_path", source}},
                             [this](int s, QString e) { showAction("Запуск выхода", s, e); refreshDestinations(); });
                    });
                    QObject::connect(stop, &QPushButton::clicked, this, [this, id] {
                        post("/api/v3/destinations/" + id + "/stop", {}, [this](int s, QString e) { showAction("Остановка выхода", s, e); refreshDestinations(); });
                    });
                    destinations_->setCellWidget(row, 3, cell);
                }
                if (statusCode != 200) showError("Статусы платформ", statusCode, statusError);
            });
        });
    }

    void createDestination() {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Новая платформа", "Название:", QLineEdit::Normal, {}, &ok);
        if (!ok || name.trimmed().isEmpty()) return;
        const QStringList providers = {"twitch", "youtube", "rtmp", "rtmps"};
        const QString provider = QInputDialog::getItem(this, "Новая платформа", "Провайдер:", providers, 0, false, &ok);
        if (!ok) return;
        const QString url = QInputDialog::getText(this, "Новая платформа", "RTMP URL (без ключа):", QLineEdit::Normal, {}, &ok);
        if (!ok || url.trimmed().isEmpty()) return;
        const QString key = QInputDialog::getText(this, "Новая платформа", "Stream key:", QLineEdit::Password, {}, &ok);
        if (!ok || key.isEmpty()) return;
        post("/api/v3/destinations", QJsonObject{{"name", name.trimmed()}, {"provider", provider}, {"url", url.trimmed()}, {"stream_key", key}, {"track_mode", "single"}},
             [this](int code, QString error) { showAction("Создание платформы", code, error); refreshDestinations(); });
    }

    void showError(const QString &what, int code, const QString &error) {
        const QString message = what + ": HTTP " + QString::number(code) + (error.isEmpty() ? "" : " — " + error);
        status_->setText(message); logs_->append(message);
    }
    void showAction(const QString &what, int code, const QString &error) {
        const QString message = what + ": HTTP " + QString::number(code) + (error.isEmpty() ? " — OK" : " — " + error);
        logs_->append(message);
    }

    QNetworkAccessManager *network_;
    QLineEdit *server_ = nullptr, *token_ = nullptr;
    QLabel *status_ = nullptr;
    QTabWidget *tabs_ = nullptr;
    QTableWidget *processes_ = nullptr, *channels_ = nullptr, *destinations_ = nullptr;
    QTextEdit *logs_ = nullptr;
    QTimer *timer_ = nullptr;
};

QWidget *dockWidget = nullptr;
obs_frontend_dock_t dockInfo = {};
}

void projectbw_register_dock() {
    if (dockWidget) return;
    auto *dock = new RestreamerDock();
    dockWidget = dock;
    dockInfo = {};
    dockInfo.id = "projectbw-restreamer-dock";
    dockInfo.title = "ProjectBW Restreamer";
    dockInfo.type = OBS_FRONTEND_DOCK;
    dockInfo.widget = dock;
    obs_frontend_add_dock(&dockInfo);
}

void projectbw_unregister_dock() {
    if (dockWidget) {
        obs_frontend_remove_dock("projectbw-restreamer-dock");
        dockWidget = nullptr;
    }
}
