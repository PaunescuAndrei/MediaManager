#include "stdafx.h"
#include "shokoButton.h"
#include <QEvent>
#include <Qt>
#include "utils.h"
#include <QProcess>
#include "MainApp.h"
#include "MainWindow.h"
#include <QFileInfo>
#include <QToolTip>
#include <QMessageBox>
#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QUrl>
#include "shokoAPI.h"
#include <importPlaylistDialog.h>

namespace {
    // Playlists only change when the user edits them in the WebUI, so one list is fetched and reused
    // for every name lookup. A failed call keeps the last good list instead of emptying the cache.
    QJsonArray cached_playlists(bool refresh = false) {
        static QJsonArray cache;
        static bool loaded = false;
        if (refresh || !loaded) {
            QJsonArray fetched = qMainApp->shoko_API->get_playlists();
            if (!fetched.isEmpty()) {
                cache = fetched;
                loaded = true;
            }
        }
        return cache;
    }

    QString playlist_id_of(QJsonObject const& playlist) {
        return playlist.value("id").toVariant().toString();
    }

    QString find_playlist_id_by_name(QString const& name) {
        for (const QJsonValue& item : cached_playlists()) {
            QJsonObject playlist = item.toObject();
            if (playlist.value("name").toString().compare(name, Qt::CaseInsensitive) == 0)
                return playlist_id_of(playlist);
        }
        return QString();
    }

    QString playlist_label(QString playlist_id) {
        for (const QJsonValue& item : cached_playlists()) {
            QJsonObject playlist = item.toObject();
            if (playlist_id_of(playlist) == playlist_id)
                return playlist.value("name").toString();
        }
        if (playlist_id == qMainApp->config->get("shoko_playlist_id")) {
            QString playlist_name = qMainApp->config->get("shoko_playlist_name");
            if (!playlist_name.isEmpty())
                return playlist_name;
        }
        return playlist_id;
    }

    // Destination of the move-after-insert step. An explicit id wins; shoko_move_to_playlist_id ships
    // empty, and then the destination is resolved by name from the cached playlist list, because the
    // plugin creates that playlist under exactly this name.
    QString resolve_move_target_id() {
        QString configured_id = qMainApp->config->get("shoko_move_to_playlist_id");
        if (!configured_id.isEmpty())
            return configured_id;

        const QString wanted_name = QStringLiteral("1. Watching");
        QString resolved_id = find_playlist_id_by_name(wanted_name);
        if (!resolved_id.isEmpty())
            return resolved_id;

        // No destination: say so once, then let the import stand instead of failing it.
        static bool warned = false;
        if (!warned) {
            warned = true;
            qMainApp->logger->log(QStringLiteral("Shoko update_new_watching error:\n Move after insert found no \"%1\" playlist; imported items stay where they are.").arg(wanted_name), "ShokoButton");
        }
        return QString();
    }

    // Resolves the configured playlist id. shoko_import_playlist only ever held a playlist *name*,
    // so it is read once, mapped to the id the playlist API uses, and not written again.
    QString configured_playlist_id() {
        QString playlist_id = qMainApp->config->get("shoko_playlist_id");
        if (!playlist_id.isEmpty())
            return playlist_id;
        QString legacy_name = qMainApp->config->get("shoko_import_playlist");
        if (legacy_name.isEmpty())
            return QString();

        QString resolved = QString();
        QJsonArray playlists_json = cached_playlists(true);
        for (const QJsonValue& item : playlists_json) {
            QJsonObject playlist = item.toObject();
            if (playlist.value("name").toString() == legacy_name) {
                resolved = playlist_id_of(playlist);
                break;
            }
        }
        if (resolved.isEmpty()) {
            qMainApp->logger->log(QStringLiteral("Shoko playlist migration error:\n Legacy playlist \"%1\" not found in the playlist API.").arg(legacy_name), "ShokoButton");
            return QString();
        }
        qMainApp->config->set("shoko_playlist_id", resolved);
        qMainApp->config->set("shoko_playlist_name", legacy_name);
        qMainApp->config->save_config();
        qMainApp->logger->log(QStringLiteral("Shoko playlist migration:\n Legacy playlist \"%1\" mapped to id %2.").arg(legacy_name, resolved), "ShokoButton");
        return resolved;
    }

    // The picker is the old one-click switch again: OK saves the choice and imports a whole entry of
    // the chosen playlist right away, exactly like the dialog did before the playlist rework.
    void pick_playlist(shokoButton* button) {
        MainWindow* mw = button->MW;
        importPlaylistDialog* qDialog = new importPlaylistDialog(mw);
        qDialog->setAttribute(Qt::WA_DeleteOnClose);

        // The dialog's .ui has no widgets for the move-after-insert pair and is not part of this
        // change, so they go into its existing mainLayout.
        QCheckBox* checkBox_move = new QCheckBox("Move item after insert", qDialog);
        checkBox_move->setToolTip("Move the played item to the destination playlist once it was inserted");
        QComboBox* comboBox_move_to = new QComboBox(qDialog);
        comboBox_move_to->setToolTip("Destination playlist of the moved item");
        qDialog->ui.mainLayout->addWidget(checkBox_move);
        qDialog->ui.mainLayout->addWidget(comboBox_move_to);
        qDialog->setMinimumWidth(360);

        QJsonArray playlists_json = cached_playlists(true);
        if (playlists_json.isEmpty()) {
            qMainApp->logger->log(QStringLiteral("Shoko API playlist picker error:\n No playlists returned."), "ShokoButton");
        }
        for (const QJsonValue& item : playlists_json) {
            QJsonObject playlist = item.toObject();
            QString playlist_name = playlist.value("name").toString();
            QString playlist_id = playlist_id_of(playlist);
            qDialog->ui.comboBox_playlist->addItem(playlist_name, playlist_id);
            comboBox_move_to->addItem(playlist_name, playlist_id);
        }
        // An empty destination id means "resolve at click time", so offer it as an explicit entry
        // instead of letting the first playlist win by default.
        comboBox_move_to->insertItem(0, QStringLiteral("(resolve at click: \"1. Watching\")"), QString());

        int playlist_index = qDialog->ui.comboBox_playlist->findData(qMainApp->config->get("shoko_playlist_id"));
        if (playlist_index >= 0)
            qDialog->ui.comboBox_playlist->setCurrentIndex(playlist_index);
        int move_index = comboBox_move_to->findData(qMainApp->config->get("shoko_move_to_playlist_id"));
        comboBox_move_to->setCurrentIndex(move_index >= 0 ? move_index : 0);

        // The "random item" checkbox is back: it drives the strategy override of this one call.
        qDialog->ui.checkBox_random->setChecked(qMainApp->config->get_bool("shoko_import_random_item"));
        checkBox_move->setChecked(qMainApp->config->get_bool("shoko_move_after_insert"));
        comboBox_move_to->setEnabled(checkBox_move->isChecked());
        QObject::connect(checkBox_move, &QCheckBox::toggled, comboBox_move_to, &QWidget::setEnabled);

        QObject::connect(qDialog, &QDialog::accepted, button, [button, qDialog, checkBox_move, comboBox_move_to]() {
            const QString chosen_id = qDialog->ui.comboBox_playlist->currentData().toString();
            const QString chosen_name = qDialog->ui.comboBox_playlist->currentText();
            const bool random_item = qDialog->ui.checkBox_random->isChecked();
            qMainApp->config->set("shoko_playlist_id", chosen_id);
            qMainApp->config->set("shoko_playlist_name", chosen_name);
            // Kept in step for older builds and for the name->id migration above.
            qMainApp->config->set("shoko_import_playlist", chosen_name);
            qMainApp->config->set("shoko_import_random_item", utils::bool_to_text_qt(random_item));
            qMainApp->config->set("shoko_move_after_insert", utils::bool_to_text_qt(checkBox_move->isChecked()));
            qMainApp->config->set("shoko_move_to_playlist_id", comboBox_move_to->currentData().toString());
            qMainApp->config->save_config();
            // Saving is not enough: the dialog used to start the import too, and a right click that
            // only changed settings felt broken.
            button->update_new_watching(chosen_id, random_item);
        });
        QObject::connect(qDialog, &QDialog::finished, qDialog, &QDialog::deleteLater);
        qDialog->open();
    }
}

shokoButton::shokoButton(QWidget* parent) : customQToolButton(parent) {
    connect(this, &QToolButton::clicked, this, &shokoButton::button_clicked);
    connect(this, &customQToolButton::rightClicked, this, [this] {
        pick_playlist(this);
    });
    connect(this, &customQToolButton::middleClicked, this, [this] {
        QDesktopServices::openUrl(QUrl(qMainApp->shoko_API->host_ip + "/webui/playlists"));
    });
}

void shokoButton::setMainWindow(MainWindow* window) {
    this->MW = window;
}

// Plays one whole entry of the configured playlist. scope=item makes Shoko resolve the entry, all
// files of all its episodes and their absolute paths with the watch state ignored, which is exactly
// what the old client-side get_files() call produced. The strategy override is the old "random item"
// checkbox: random for this call, otherwise the playlist's own order.
void shokoButton::update_new_watching(QString playlist_id, bool random) {
    if (playlist_id.isEmpty()) {
        // The picker can be confirmed with an empty choice when the playlist list did not load.
        qMainApp->logger->log(QStringLiteral("Shoko update_new_watching error:\n No playlist selected; nothing imported."), "ShokoButton");
        return;
    }
    const QString strategy = random ? QStringLiteral("random") : QStringLiteral("playlist");
    shokoAPI::NextItem next_item = qMainApp->shoko_API->get_next(playlist_id, QStringLiteral("item"), strategy);
    if (next_item.exhausted) {
        const QString playlist_name = playlist_label(playlist_id);
        QMessageBox msg = QMessageBox(this->MW);
        msg.setWindowTitle("ShokoAPI");
        // In scope=item only two reasons are real: the playlist has no entries ("empty") or none of
        // them has a file ("no-files"). "all-watched" stays for older servers and other scopes, and
        // "not-found" covers a playlist id that no longer exists.
        if (next_item.reason == QLatin1String("not-found")) {
            msg.setText(QString::fromUtf16(u"Playlist not found \u2014 pick another one from the Shoko menu."));
        }
        else if (next_item.reason == QLatin1String("all-watched")) {
            msg.setText(QStringLiteral("Everything in \"%1\" has already been watched.").arg(playlist_name));
            if (next_item.itemCount > 0)
                msg.setInformativeText(QStringLiteral("%1 item(s), no unwatched episodes left.").arg(next_item.itemCount));
        }
        else if (next_item.reason == QLatin1String("no-files")) {
            msg.setText(QStringLiteral("\"%1\" has no playable files right now.").arg(playlist_name));
        }
        else {
            // "empty", and any older server that does not send a reason at all.
            msg.setText(QStringLiteral("\"%1\" is empty.").arg(playlist_name));
        }
        msg.exec();
        return;
    }
    if (next_item.files.isEmpty()) {
        qMainApp->logger->log(QStringLiteral("Shoko update_new_watching error:\n No playable file for playlist \"%1\".").arg(playlist_id), "ShokoButton");
        QMessageBox msg = QMessageBox(this->MW);
        msg.setWindowTitle("ShokoAPI");
        msg.setText(QStringLiteral("Could not get the next item of \"%1\".").arg(playlist_label(playlist_id)));
        msg.exec();
        return;
    }
    bool inserted = this->MW ? this->MW->InsertVideoFiles(next_item.files, true, "PLUS", "HT") : false;
    if (!inserted)
        return;
    qMainApp->logger->log(QStringLiteral("Shoko update_new_watching:\n Imported item %1 (\"%2\", %3) with %4 file(s) from \"%5\" [strategy %6].")
        .arg(next_item.itemId, next_item.title, next_item.episodeLabel)
        .arg(static_cast<int>(next_item.files.size()))
        .arg(playlist_label(playlist_id), strategy), "ShokoButton");
    if (!qMainApp->config->get_bool("shoko_move_after_insert"))
        return;
    // An empty destination is resolved by name at click time; without a "1. Watching" playlist the
    // move is skipped, never the import.
    const QString move_to_playlist_id = resolve_move_target_id();
    if (move_to_playlist_id.isEmpty())
        return;
    if (!qMainApp->shoko_API->move_item(playlist_id, next_item.itemId, move_to_playlist_id))
        return;
    qMainApp->logger->log(QStringLiteral("Shoko update_new_watching:\n Moved item %1 of \"%2\" to \"%3\".")
        .arg(next_item.itemId, playlist_label(playlist_id), playlist_label(move_to_playlist_id)), "ShokoButton");
}

void shokoButton::enterEvent(QEnterEvent* event)
{
    if (!this->isDown()) {
        this->setIcon(QIcon(":/shoko/resources/shoko_icon_hover.png"));
    }
    customQToolButton::enterEvent(event);
}

void shokoButton::leaveEvent(QEvent* event)
{
    this->setIcon(QIcon(":/shoko/resources/shoko_icon.png"));
    customQToolButton::leaveEvent(event);
}

void shokoButton::mousePressEvent(QMouseEvent* e)
{
    this->setIcon(QIcon(":/shoko/resources/shoko_icon_pressed.png"));
    customQToolButton::mousePressEvent(e);
}

void shokoButton::mouseMoveEvent(QMouseEvent* e)
{
    customQToolButton::mouseMoveEvent(e);
    const bool inside = this->rect().contains(e->position().toPoint());
    this->setIcon(inside && this->isDown()
        ? QIcon(":/shoko/resources/shoko_icon_pressed.png")
        : QIcon(":/shoko/resources/shoko_icon.png"));
}

void shokoButton::mouseReleaseEvent(QMouseEvent* e)
{
    const bool wasDown = this->isDown();
    customQToolButton::mouseReleaseEvent(e);
    if (wasDown && this->rect().contains(e->position().toPoint())) {
        this->setIcon(QIcon(":/shoko/resources/shoko_icon_hover.png"));
    }
    else {
        this->setIcon(QIcon(":/shoko/resources/shoko_icon.png"));
    }
}

void shokoButton::button_clicked() {
    // Shoko not answering: keep the old behaviour of starting it, or bringing it to the front.
    if (!qMainApp->shoko_API->is_auth() && !qMainApp->shoko_API->auth()) {
        DWORD id = utils::checkProcRunning(QFileInfo(this->MW->App->config->get("shoko_path")).fileName().toStdString());
        if (id > 0) {
            utils::bring_pid_to_foreground(id);
        }
        else {
            QProcess p = QProcess();
            p.setProgram(this->MW->App->config->get("shoko_path"));
            p.startDetached();
        }
        return;
    }
    QString playlist_id = configured_playlist_id();
    if (playlist_id.isEmpty()) {
        pick_playlist(this);
        return;
    }
    // Left click follows the saved mode: the "random item" setting becomes the strategy override.
    this->update_new_watching(playlist_id, qMainApp->config->get_bool("shoko_import_random_item"));
}

shokoButton::~shokoButton() {

}
