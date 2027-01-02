// The Files page: sending a file to another station and receiving one, for
// somebody who knows nothing of modems (docs/files.md). Home (the button, the
// contacts), then one step at a time: who, which size, the transfer itself,
// how it ended. What each says is app::files_view()'s; this draws it.
#pragma once

#include <QJsonObject>
#include <QStackedWidget>
#include <QStringList>

#include <functional>

#include "app/files.hpp"

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QVBoxLayout;

namespace qrqdelta::gui {

class FilesPage : public QStackedWidget {
    Q_OBJECT

public:
    explicit FilesPage(app::Files& files, QWidget* parent = nullptr);

    std::function<void()> test_radio;              // "Test my radio" was pressed
    std::function<void(const QString&)> announce;  // to screen readers: what the transfer does now

    void refresh(const QString& stopped_why);
    void offer(const QString& path, const QString& call = {});  // a file to send, as if chosen; no call: asks who
    void show_received();
    bool asking() const;  // waits for the operator's answer: worth showing the page for

protected:
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    enum Pane { HOME, WHO, CONFIRM, TRANSFER, RECEIVED };
    QWidget* build_home();
    QWidget* build_who();
    QWidget* build_confirm();
    QWidget* build_transfer();
    QWidget* build_received();
    void show_stations();
    void show_received_rows();
    void show_transfer();
    void choose_file(const QString& call);
    void edit_contact(const QString& call);
    void ask_who();
    void to(const QString& call);
    void confirm();
    void send();
    void open_file(const QString& path, bool runs);
    void open_folder(const QString& path = {});
    void home();

    app::Files& files_;
    QJsonObject view_;
    QString stopped_why_, page_;  // page_: the transfer's, as last shown

    // what is about to be sent
    QString call_, name_;
    QByteArray content_, small_;

    QLabel *title_, *hint_, *no_stations_;
    QPushButton *send_, *received_button_;
    QVBoxLayout *stations_, *who_list_, *received_rows_;
    QStringList station_calls_, received_ids_;
    QLabel *who_error_, *received_none_;
    QLineEdit* who_call_;
    QLabel *confirm_title_, *confirm_name_, *confirm_about_, *confirm_warning_, *confirm_refused_;
    QVBoxLayout* confirm_choices_;
    QButtonGroup* confirm_group_ = nullptr;
    QPushButton* confirm_send_;
    QLabel *t_mark_, *t_title_, *t_file_, *t_about_, *t_percent_, *t_left_, *t_notes_;
    QProgressBar* t_bar_;
    QWidget* t_checks_;
    QVBoxLayout* t_checks_rows_;
    QCheckBox* t_add_;
    QPushButton *t_stop_, *t_refuse_, *t_receive_, *t_another_, *t_done_, *t_open_, *t_folder_, *t_test_, *t_close_, *t_again_;
};

}  // namespace qrqdelta::gui
