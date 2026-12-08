#include "stdafx.h"
#include "MainWindow.h"
#include "TooltipEventFilter.h"
#include "MainApp.h"
#include "version.h"
#include <iostream>
#include <algorithm>
#include <cmath>
#include <QDebug>
#include <QSet>
#include "ini.h"
#include "definitions.h"
#include "streakDecision.h"
#include "utils.h"
#include "stylesQt.h"
#include "WatchHistory.h"
#include <QHeaderView>
#include "addWatchedDialog.h"
#include <QProcess>
#include <chrono>
#include <QMenu>
#include <QAction>
#include <QModelIndex>
#include <QItemSelectionModel>
#include <QPushButton>
#include "VideosTreeView.h"
#include "VideosModel.h"
#include "VideosProxyModel.h"
#include "VideosSortProxyModel.h"
#include "DeleteDialog.h"
#include <QScrollBar>
#include <QMimeDatabase>
#include <QMimeType>
#include "InsertDialog.h"
#include "setCounterDialog.h"
#include "IconChanger.h"
#include <QTimer>
#include <QEventLoop>
#include <QElapsedTimer>
#include <QScopedValueRollback>
#include "SettingsDialog.h"
#include <QWindow>
#include <QGuiApplication>
#include <QScreen>
#include <QRect>
#include "ResetDBDialog.h"
#include <QFileInfo>
#include <QMessageBox>
#include <QDesktopServices>
#include "generateThumbnailRunnable.h"
#include "AutoToolTipDelegate.h"
#include "StatsDialog.h"
#include <QDir>
#include <QCloseEvent>
#include <QSystemTrayIcon>
#include <QShortcut>
#include <QRegularExpression>
#include <QInputDialog>
#include <QMutexLocker>
#include <QProgressDialog>
#include "InsertSettingsDialog.h"
#include "generalEventFilter.h"
#include "customQPushButton.h"
#include "scrollAreaEventFilter.h"
#include "ProgressBarQLabel.h"
#include <QColorDialog>
#include "FilterDialog.h"
#include "noRightClickEventFilter.h"
#include "DateItemDelegate.h"
#include "colorPaletteExtractor.h"
#include "loadBackupDialog.h"
#include "TagsDialog.h"
#include "UpdatePathsDialog.h"
#include "NextChoiceDialog.h"
#include "TreeWidgetItem.h"
#include "PreviewVideoWindow.h"
#include "MissingFilesDialog.h"
#include <QCursor>
#include <QFuture>
#include <QtConcurrent>
#include <numeric>
#include "beat_this_api.h"

#pragma warning(push ,3)
#include "rapidfuzz_all.hpp"
#pragma warning(pop)

#include "stardelegate.h"

MainWindow::MainWindow(QWidget *parent,MainApp *App)
    : QMainWindow(parent)
{
    this->App = App;
    this->thumbnailManager = new generateThumbnailManager(this->App->config->get("threads").toInt());
    connect(this->thumbnailManager, &generateThumbnailManager::openFile, this, [](QString path) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
    this->initRatingIcons();
    ui.setupUi(this);

    // scale main window
    // Define variables for aspect ratio and screen size fraction
    float aspectRatioWidth = 16.0f;
    float aspectRatioHeight = 9.0f;
    float screenSizeFraction = 3.0f / 4.0f;

    // Get screen geometry (size)
    QScreen* screen = this->App->primaryScreen();
    int screenWidth = screen->geometry().width();
    int screenHeight = screen->geometry().height();

    // Calculate desired width and height based on aspect ratio and screen size fraction
    int newWidth = screenWidth * screenSizeFraction;  // Fraction of screen width
    int newHeight = newWidth * aspectRatioHeight / aspectRatioWidth;  // Maintain aspect ratio

    // Ensure the height doesn't exceed the screen's height (in case of small screens)
    if (newHeight > screenHeight * screenSizeFraction) {
        newHeight = screenHeight * screenSizeFraction;
        newWidth = newHeight * aspectRatioWidth / aspectRatioHeight;  // Adjust width to maintain aspect ratio
    }

    // Set the window geometry (position and size)
    this->setGeometry(
        (screenWidth / 2) - (newWidth / 2), // Center the window horizontally
        (screenHeight / 2) - (newHeight / 2), // Center the window vertically
        newWidth, // Set the new width
        newHeight  // Set the new height
    );

    // The controller is the only writer of what a panel displays; the cache and prefetcher are
    // MainApp's, process-lifetime, so nothing here can outlive them. The third host is the central
    // widget because the background layer spans the window rather than a column, and the controller
    // positions it from that rectangle.
    this->mascotController = new MascotController(this->App, this->App->mascotImageCache,
        this->App->mascotPrefetcher, this->ui.mascotLeftHost, this->ui.mascotRightHost,
        this->ui.centralwidget, this);
    connect(this->mascotController, &MascotController::clicked, this,
        [this](MascotSide side, int bandIndex, Qt::MouseButton button, Qt::KeyboardModifiers modifiers) {
            this->handleMascotClickEvents(side, bandIndex, button, modifiers);
        });
    connect(this->mascotController, &MascotController::themeColorChanged, this, [this](const color_area& color) {
        if (this->App->MascotsExtractColor and color.color.isValid())
            this->setThemeHighlightColor(color.color);
    });

    this->ui.searchWidget->hide();
    new QShortcut(QKeySequence("F1"), this, [this] {this->switchCurrentDB(); });
    new QShortcut(QKeySequence("F2"), this, [this] {this->toggleSearchBar(); });
    new QShortcut(QKeySequence("F3"), this, [this] {this->toggleDates(); });
    new QShortcut(QKeySequence("F4"), this, [this] {
        QString settings_str = QString();
        if (this->App->currentDB == "PLUS")
            settings_str = this->App->config->get("headers_plus_visible");
        else if (this->App->currentDB == "MINUS")
            settings_str = this->App->config->get("headers_minus_visible");
        QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (settings_list.contains("random%"))
            settings_list.removeAll("random%");
        else
            settings_list.append("random%");
        this->updateHeaderSettings(settings_list);
    });
    QShortcut *shortcutLogs = new QShortcut(QKeySequence("F5"), this, [this] {this->App->toggleLogWindow(); });

    QShortcut* shortcutSSE = new QShortcut(QKeySequence("F8"), this, [this] {
        this->playSpecialSoundEffect(true);
    });
    shortcutSSE->setContext(Qt::ApplicationShortcut);
    shortcutLogs->setContext(Qt::ApplicationShortcut);
    new QShortcut(QKeySequence("ESC"), this->ui.searchBar, [this] {this->ui.searchBar->setText(""); });
    this->UpdateWindowTitle();
    
    this->animatedIconEnabled = this->App->config->get_bool("animated_icon_flag");
    this->time_watched_limit = this->App->config->get("time_watched_limit").toInt();
    this->counter_use_actual_watch_time = this->App->config->get_bool("counter_use_actual_watch_time");
    this->ui.watchedTimePB->setMaximum(this->time_watched_limit);
    this->filterSettings = FilterSettings(this->App->db->getFilterSettings(this->App->currentDB));

    this->trayIcon = new QSystemTrayIcon(this);
    connect(this->trayIcon, &QSystemTrayIcon::activated, this, &MainWindow::iconActivated);
    //this->trayIcon->setContextMenu(this->trayIconContextMenu(this));
    // to do, implement random to normal icons and dont hard-code it
    this->loadIcons(QString(NORMAL_ICONS_PATH) + "/1");
    this->setIcon(QIcon(":/main/resources/icon.ico"));
    this->trayIcon->show();

    this->notificationManager = new NotificationManager(this);

    this->intro_played = !this->App->config->get_bool("sound_effects_start");
    this->special_effects_player = this->App->soundPlayer->get_player();
    this->special_effects_player->audioOutput()->setVolume(utils::volume_convert(this->App->config->get("sound_effects_special_volume").toInt()));

    this->initStyleSheets();
    this->ui.currentVideoScrollArea->installEventFilter(new scrollAreaEventFilter(this->ui.currentVideoScrollArea));

    this->ui.watchedTimeFrame->setMainWindow(this);
    this->initNextButtonMode(this->ui.next_button);
    this->initRandomButtonMode(this->ui.random_button);
    connect(this->ui.update_watched_button, &QToolButton::toggled, this, &MainWindow::setCheckedUpdateWatchedToggleButton);
    this->initUpdateWatchedToggleButton();
    this->ui.shoko_button->setMainWindow(this);

    this->searchThreadPool = new QThreadPool(this);
    this->searchThreadPool->setMaxThreadCount(QThread::idealThreadCount());
    this->randomProbabilitiesUpdateTimer.setSingleShot(true);
    connect(&this->randomProbabilitiesUpdateTimer, &QTimer::timeout, this, [this]() {
        this->updateVideoListRandomProbabilitiesIfVisible();
    });
    // Warm up the QtConcurrent thread pool
    QList<int> dummy_list = { 1 };
    QFuture<void> dummy_future = QtConcurrent::map(this->searchThreadPool, dummy_list, [](int value) {
        (void)value; // Suppress unused variable warning
    });

    // Setup model + proxies on the view
    this->videosModel = new VideosModel(this);
    this->videosSortProxy = new VideosSortProxyModel(this);
    this->videosSortProxy->setSourceModel(this->videosModel);
    this->videosProxy = new VideosProxyModel(this);
    this->videosProxy->setSourceModel(this->videosSortProxy);

    connect(this->videosModel, &QAbstractItemModel::dataChanged, this,
        [this](const QModelIndex& topLeft, const QModelIndex& bottomRight, const QVector<int>& roles) {
            Q_UNUSED(roles);
            const int randomCol = ListColumns["RANDOM%_COLUMN"];
            if (topLeft.column() == randomCol && bottomRight.column() == randomCol) {
                return;
            }
            this->scheduleRandomProbabilitiesUpdate();
            this->updateSaltSeedCache();
        });
    connect(this->videosModel, &QAbstractItemModel::rowsInserted, this,
        [this](const QModelIndex&, int, int) { this->scheduleRandomProbabilitiesUpdate(); });
    connect(this->videosModel, &QAbstractItemModel::rowsRemoved, this,
        [this](const QModelIndex&, int, int) { this->scheduleRandomProbabilitiesUpdate(); });
    connect(this->videosModel, &QAbstractItemModel::rowsMoved, this,
        [this](const QModelIndex&, int, int, const QModelIndex&, int) { this->scheduleRandomProbabilitiesUpdate(); });
    connect(this->videosModel, &QAbstractItemModel::modelReset, this,
        [this]() {
            this->scheduleRandomProbabilitiesUpdate();
            this->updateSaltSeedCache();
        });
    connect(this->videosModel, &QAbstractItemModel::layoutChanged, this,
        [this](const QList<QPersistentModelIndex>&, QAbstractItemModel::LayoutChangeHint) {
            this->scheduleRandomProbabilitiesUpdate();
        });

    this->ui.videosWidget->setModel(this->videosProxy);
    DateItemDelegate* datedelegate = new DateItemDelegate(this->ui.videosWidget, "dd/MM/yyyy hh:mm");
    this->ui.videosWidget->setItemDelegateForColumn(ListColumns["RATING_COLUMN"], new StarDelegate(this->active, this->halfactive, this->inactive, this->ui.videosWidget, this));
    this->ui.videosWidget->setItemDelegateForColumn(ListColumns["DATE_CREATED_COLUMN"], datedelegate);
    this->ui.videosWidget->setItemDelegateForColumn(ListColumns["LAST_WATCHED_COLUMN"], datedelegate);
    this->ui.videosWidget->setEditTriggers(this->ui.videosWidget->NoEditTriggers);
    this->ui.videosWidget->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    this->ui.videosWidget->setContextMenuPolicy(Qt::CustomContextMenu);
    this->ui.videosWidget->header()->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this->ui.videosWidget, &QWidget::customContextMenuRequested, this, &MainWindow::videosWidgetContextMenu);
    connect(this->ui.videosWidget->header(), &QWidget::customContextMenuRequested, this, &MainWindow::videosWidgetHeaderContextMenu);
    this->ui.videosWidget->configureHeader();
    int savedSortColumn = ListColumns[this->App->config->get("sort_column")];
    Qt::SortOrder savedSortOrder = static_cast<Qt::SortOrder>(sortingDict[this->App->config->get("sort_order")]);
    this->ui.videosWidget->sortByColumn(savedSortColumn, savedSortOrder);
    this->ui.videosWidget->configureHeader();
    auto header = this->ui.videosWidget->header();
    header->setSortIndicator(ListColumns[this->App->config->get("sort_column")], (Qt::SortOrder)sortingDict[this->App->config->get("sort_order")]);
    connect(header, &QHeaderView::sectionClicked, this, [this] { if(!this->toggleDatesFlag) this->updateSortConfig(); });
    connect(this->ui.videosWidget, &QTreeView::doubleClicked, this, [this](const QModelIndex& proxyIndex) {
        if (!proxyIndex.isValid()) return;
        if (proxyIndex.column() == ListColumns["RATING_COLUMN"]) {
            this->ui.videosWidget->edit(proxyIndex);
        } else {
            const QPersistentModelIndex modelIdx = this->modelIndexFromFilterIndex(proxyIndex);
            if (!modelIdx.isValid()) return;
            const QPersistentModelIndex pathIdx = modelIdx.sibling(modelIdx.row(), ListColumns["PATH_COLUMN"]);
            const int id = pathIdx.data(CustomRoles::id).toInt();
            const QString path = pathIdx.data(Qt::DisplayRole).toString();
            this->watchSelected(id, path);
        }
    });
    connect(this->ui.videosWidget, &VideosTreeView::itemMiddleClicked, this, [this](const QModelIndex& proxyIndex) {
        if (!proxyIndex.isValid()) return;
        const QPersistentModelIndex modelIdx = this->modelIndexFromFilterIndex(proxyIndex);
        if (!modelIdx.isValid()) return;
        const QString path = modelIdx.sibling(modelIdx.row(), ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
        this->openThumbnails(path);
    });
    connect(this->ui.videosWidget, &VideosTreeView::itemAltClicked, this, [this](const QModelIndex& proxyIndex) {
        this->showPreviewTooltip(proxyIndex);
    });
    // The list cursor is one of the pinned video sources, so landing on a new row is a new source.
    connect(this->ui.videosWidget->selectionModel(), &QItemSelectionModel::currentChanged, this, [this] {
        if (this->mascotController)
            this->mascotController->onPinnedSourceChanged();
    });
    connect(this, &MainWindow::fileDropped, this, [this](QStringList files, QWidget *widget) {
        if (files.size() == 1) {
            QMimeDatabase db;
            QMimeType guess_type = db.mimeTypeForFile(files[0]);
            if (not guess_type.isValid())
                return;
            if (guess_type.name() == "application/zip") {
                this->animatedIcon->setIcon(files[0],false);
                return;
            }
            if (guess_type.name().startsWith("audio/", Qt::CaseInsensitive)) {
                if (this->App->soundPlayer) {
                    this->App->soundPlayer->play(files[0], true, true);
                }
                return;
            }
            if (guess_type.name().startsWith("audio/", Qt::CaseInsensitive)) {
                if (this->App->soundPlayer) {
                    this->App->soundPlayer->play(files[0], true, true);
                }
                return;
            }
            if (guess_type.name().startsWith("image/", Qt::CaseInsensitive)) {
                // A drop on a mascot panel lands on that panel's MascotSurface, whose dropEvent
                // emits imageDropped to the controller, so it never reaches here; an image dropped
                // anywhere else is not imported by this window.
                return;
            }
        }
        this->InsertVideoFiles(files,false); 
    });    
    connect(this->ui.random_button, &QPushButton::clicked, this, [this] {
        NextVideoSettings settings = this->getNextVideoSettings();
        const bool multichoiceEnabled = this->App->config->get_bool("next_multichoice_enabled");
        const int choiceCount = multichoiceEnabled ? this->nextChoiceCountFromConfig() : 1;
        QList<NextVideoChoice> candidates = this->buildRandomCandidates(settings, choiceCount, false);

        if (candidates.isEmpty()) {
            bool video_changed = this->applyNextChoice(std::nullopt);
            if (this->App->VW->mainPlayer && video_changed) {
                this->changePlayerVideo(this->App->VW->mainPlayer, this->ui.currentVideo->path, this->ui.currentVideo->id, this->position);
            }
            return;
        }

        std::optional<NextVideoChoice> selectedChoice;
        if (multichoiceEnabled && candidates.size() > 1) {
            NextChoiceDialog dialog;
            const bool appendMode = this->appendOnRefreshEnabled();
            this->beginChoiceDisplaySession();
            if (!appendMode) {
                // setup() displays initialCandidates in refresh mode; in append mode it rebuilds from
                // buildCandidates() instead, so this list is never shown.
                this->noteChoiceCardsDisplayed(candidates);
            }
            dialog.setStarIcons(this->active, this->halfactive, this->inactive);
            dialog.setCounterLabel(this->ui.counterLabel);
            dialog.setAppendMode(appendMode);

            auto buildCandidates = [&](int count) {
                QList<NextVideoChoice> list = this->buildRandomCandidates(settings, count, false);
                this->noteChoiceCardsDisplayed(list);
                return list;
            };

            dialog.setup(
                buildCandidates,
                choiceCount,
                [this] { this->incrementCounterVar(-1); },
                [this] { return this->getNextChoiceRefreshCounter(); },
                [this](int v) { this->setNextChoiceRefreshCounter(v); },
                [this] { return this->getNextChoiceRollCounter(); },
                [this](int v) { this->setNextChoiceRollCounter(v); },
                candidates
            );

            // Random chooser — the current video hasn't finished, so replay
            // just restarts it without counter/view bookkeeping.
            this->connectReplayRequested(dialog, false);

            if (dialog.exec() == QDialog::Accepted) {
                selectedChoice = dialog.selectedChoice();
                this->finishChoiceDisplaySession(true, selectedChoice->id);
            }
            else {
                this->finishChoiceDisplaySession(false, -1);
                return;
            }
        }
        else {
            selectedChoice = candidates.first();
        }

        if (!this->ensureSafeVolumeForSwitch(this->App->VW->mainPlayer)) {
            return;
        }

        bool video_changed = this->applyNextChoice(selectedChoice);
        if (this->App->VW->mainPlayer && video_changed) {
            this->changePlayerVideo(this->App->VW->mainPlayer, this->ui.currentVideo->path, this->ui.currentVideo->id, this->position);
        }
    });
    connect(this->ui.random_button, &customQPushButton::middleClicked, this, [this] {
        FilterDialog dialog = FilterDialog(this,this->filterSettings.json,this);
        int value = dialog.exec();
        if (value == QDialog::Accepted) {
            QJsonObject json = dialog.toJson();
            this->filterSettings.setJson(json);
            this->App->db->setFilterSettings(QJsonDocument(dialog.toJson()).toJson(QJsonDocument::Compact), this->App->currentDB);
            this->updateVideoListRandomProbabilitiesIfVisible();
        }
    });
    connect(this->ui.random_button, &customQPushButton::rightClicked, this, [this] {
        customQPushButton* buttonSender = qobject_cast<customQPushButton*>(sender());
        this->switchRandomButtonMode(buttonSender);
     });
    connect(this->ui.watch_button, &QPushButton::clicked, this, [this] { 
        this->watchCurrent(); 
    });
    connect(this->ui.watch_button, &customQPushButton::rightClicked, this, [this] {
        this->openEmptyVideoPlayer();
    });
    connect(this->ui.insert_button, &QPushButton::clicked, this, [this] { 
        this->insertDialogButton(); 
    });
    connect(this->ui.tags_button, &QPushButton::clicked, this, [this] {
        this->TagsDialogButton();
    });
    connect(this->ui.next_button, &QPushButton::clicked, this, [this] {
        this->NextButtonClicked(true, this->getCheckedUpdateWatchedToggleButton());
    });
    connect(this->ui.next_button, &customQPushButton::middleClicked, this, [this] {
        this->SkipVideo();
    });
    connect(this->ui.next_button, &customQPushButton::rightClicked, this, [this] {
        customQPushButton* buttonSender = qobject_cast<customQPushButton*>(sender());
        this->switchNextButtonMode(buttonSender);
     });
    connect(this->ui.settings_button, &QPushButton::clicked, this, [this] {
        this->settingsDialogButton(); 
    });
    connect(this->ui.settings_button, &customQPushButton::rightClicked, this, [this] { 
        this->openStats();
    });

    connect(this->ui.totalListLabel, &ProgressBarQLabel::clicked, this, [this] {
        this->switchCurrentDB();
    });
    connect(this->ui.totalListLabel, &ProgressBarQLabel::textChanged, this, [this](const QString&) {
        this->updateSaltSeedCache();
    });
    this->ui.counterLabel->highlight_mode = true;
    connect(this->ui.counterLabel, &ProgressBarQLabel::clicked, this, [this] {
        this->setCounterDialogButton();
    });
    connect(this->ui.counterLabel, &ProgressBarQLabel::scrollUp, this, [this] {
        this->App->soundPlayer->playSoundEffect();
        this->incrementCounterVar(1);
    });
    connect(this->ui.counterLabel, &ProgressBarQLabel::scrollDown, this, [this] {
        this->App->soundPlayer->playSoundEffect();
        this->incrementCounterVar(-1);
    });

    connect(this->ui.currentVideo, &currentVideoQLabel::textChanged, this, [this](const QString&) {
        this->updateSaltSeedCache();
    });

    this->loadDailyProgressState(); // must load BEFORE initListDetails so progress checks see persisted state
    // The streak is read from the day log, and the reconcile sweep only stamps days after its
    // watermark, so history before it needs the rebuild before anything reads the streak.
    this->ensureStreakLog();
    this->reconcileStreakSaves();   // resolve/persist any missed-day saves before the UI reads the streak
    this->initListDetails();
    this->refreshHeadersVisibility();
    this->populateList();
    this->highlightCurrentItem(QPersistentModelIndex(), true);
    
    if (!this->initMusic() && this->App->config->get_bool("sound_effects_start") && this->App->soundPlayer && !this->App->soundPlayer->intro_effects.isEmpty()) {
        QString track = *utils::select_randomly(this->App->soundPlayer->intro_effects.begin(), this->App->soundPlayer->intro_effects.end());
        QMediaPlayer *intro_player = this->App->soundPlayer->play(track, true, true);
        QObject::connect(intro_player, &QMediaPlayer::mediaStatusChanged, [this](QMediaPlayer::MediaStatus status) {if (status == QMediaPlayer::EndOfMedia) { this->intro_played = true; } });
        QObject::connect(intro_player, &QMediaPlayer::errorOccurred, [this](QMediaPlayer::Error error, const QString& errorString) {qDebug() << errorString; this->intro_played = true; });
    }
    
    QMetaObject::invokeMethod(this, [this] {
        this->initMascotAnimation();
    }, Qt::QueuedConnection);
    if (this->App->config->get_bool("mascots")) {
        QMetaObject::invokeMethod(this, [this] {
            this->showMascots();
        }, Qt::QueuedConnection);
    } else if (this->App->config->get_bool("mascots_background")) {
        QMetaObject::invokeMethod(this, [this] {
            // The layer runs without the columns: start() builds it itself, so this is not
            // showMascots() and the two hosts stay hidden.
            this->ui.mascotLeftHost->hide();
            this->ui.mascotRightHost->hide();
            this->mascotController->start();
        }, Qt::QueuedConnection);
    } else {
        this->hideMascots();
    }

    connect(&this->update_title_timer, &QTimer::timeout, this, [this] {
        this->UpdateWindowTitle();
    });
    this->update_title_timer.start(1000);

    connect(this->ui.searchButton, &QPushButton::clicked, this, [this] {this->refreshVisibility(this->ui.searchBar->text()); });
    QList<QAction*> actionList = this->ui.searchBar->findChildren<QAction*>();
    connect(this->ui.searchBar, &QLineEdit::returnPressed, this, [this] {this->refreshVisibility(this->ui.searchBar->text()); });
    if (!actionList.isEmpty()) {
        connect(actionList.first(), &QAction::triggered, this, [this]() {qDebug() << "test"; this->ui.searchBar->setText(""); });
    }
    connect(this->ui.visibleOnlyCheckBox, &QCheckBox::checkStateChanged, this, [this](Qt::CheckState state) {
        this->refreshVisibility(this->ui.searchBar->text());
    });

    this->search_completer = new QCompleter(this);
    this->search_completer->setModel(new QStringListModel(this));
    this->updateSearchCompleter();
    this->search_completer->setCaseSensitivity(Qt::CaseInsensitive);
    this->search_completer->setFilterMode(Qt::MatchContains);
	this->search_completer->setCompletionMode(QCompleter::PopupCompletion);
	this->search_completer->setModelSorting(QCompleter::CaseInsensitivelySortedModel);
    this->ui.searchBar->setCompleter(this->search_completer);

    //connect(this->ui.searchBar, &QLineEdit::textChanged, this, [this] {this->search(this->ui.searchBar->text()); });

    this->search_timer = new QTimer(this);
    connect(this->search_timer, &QTimer::timeout, this, [this] {
        if(this->ui.searchBar->text() != this->old_search)
            this->refreshVisibility(this->ui.searchBar->text());
    });
    this->startDailyProgressTimer();

    this->ui.videosWidget->setItemDelegate(new AutoToolTipDelegate(this->ui.videosWidget));
    
    this->animatedIcon = new IconChanger(this->App, this->App->config->get_bool("random_icon"));
    connect(this->animatedIcon, &IconChanger::animatedIconSignal, this, [this](QIcon icon) {
        if (this->animatedIconEnabled && (this->isWatching || !this->App->config->get_bool("show_default_icon_when_idle")))
            this->setIcon(icon);
    });
    this->animatedIcon->start();

    this->setDebugMode(this->App->debug_mode);

    //QFont font1 = QFont();
    //font1.setPointSize(10);
    //QCustomButton *buttonTest1 = new QCustomButton(this->ui.centralwidget);
    //buttonTest1->setObjectName("buttonTest");
    //buttonTest1->setFont(font1);
    //buttonTest1->setText("TEST 1");
    //this->ui.MenuButtons->layout()->addWidget(buttonTest1);
    //connect(buttonTest1, &QCustomButton::clicked, this, [this] { 
    //    //QPalette p = this->App->palette();
    //    //p.setColor(QPalette::Highlight, QColor(randint(0,255), randint(0, 255), randint(0, 255)));
    //    //this->changePalette(p);
    //});
    //connect(buttonTest1, &QCustomButton::rightClicked, this, [this] {
    //    //QPalette p = this->App->style()->standardPalette();
    //    //this->changePalette(p);
    //});
    //connect(buttonTest1, &QCustomButton::middleClicked, this, [this] {
    //    //QPalette p = this->App->style()->standardPalette();
    //    //this->changePalette(p);
    //});
}

QString MainWindow::getCategoryName(QString currentdb) {
    return currentdb == "PLUS" ? this->App->config->get("plus_category_name") : (currentdb == "MINUS" ? this->App->config->get("minus_category_name") : currentdb);
}

QString MainWindow::getCategoryName() {
    return this->getCategoryName(this->App->currentDB);
}

void MainWindow::UpdateWindowTitle() {
    QString session_time;
    QString watched_time;
    QString thumb_work_count;
    QString bpm_work_count;
    QString main_title = QStringLiteral("Media Manager %1 %2").arg(this->getCategoryName()).arg(VERSION_TEXT);
    if (this->App->VW) {
        int sessionSeconds = static_cast<int>(this->App->VW->currentSessionTime());
        if (sessionSeconds > 0) {
            session_time = QStringLiteral(" [Session: %1]").arg(utils::formatSecondsCompactQt(sessionSeconds));
        }
        // NOTE: Summing live player times means the watched time drops
        // when a player closes. A better approach would be to maintain
        // a running session total inside VideoWatcherQt.
        double totalWatched = 0.0;
        for (const auto& player : this->App->VW->playersSnapshot()) {
            if (player)
                totalWatched += player->getTotalWatchedTime();
        }
        int watchedSeconds = static_cast<int>(totalWatched);
        if (watchedSeconds > 0) {
            watched_time = QStringLiteral(" [Watched: %1]").arg(utils::formatSecondsCompactQt(watchedSeconds));
        }
    }
    if (this->thumbnailManager->work_count > 0) {
        thumb_work_count = " [Thumb: " % QString::number(this->thumbnailManager->work_count) % "]";
    }
    if (this->App->BpmManager && this->App->BpmManager->get_work_count() > 0) {
        bpm_work_count = " [BPM: " % QString::number(this->App->BpmManager->get_work_count()) % "]";
    }
    this->setWindowTitle(main_title % thumb_work_count % bpm_work_count % session_time % watched_time);
}

void MainWindow::VideoInfoNotification(QPointer<NotificationWidget> resumeFrom) {
    if (resumeFrom) {
        this->notificationManager->resumeVideoInfo(resumeFrom);
    } else {
        this->notificationManager->showVideoInfo();
    }
}

void MainWindow::resetPalette() {
    QPalette p = get_palette("main");
    this->changePalette(p);
}

void MainWindow::changePalette(QPalette palette) {
    this->App->setPalette(palette);
    this->initRatingIcons();
    this->initStyleSheets();
    this->highlightCurrentItem(QPersistentModelIndex(), false);
    // Re-applied after the highlight pass: that pass runs a model change, and the repaint it
    // schedules can resolve the row brush against the palette set before ours -- the rows then
    // paint at the wrong alpha while the palette reads correct.
    this->applyBackgroundVeil();
}

void MainWindow::initStyleSheets() {
    this->ui.currentVideoScrollArea->setStyleSheet("QScrollBar:horizontal {height:0px;} QScrollBar:vertical {height:0px;}");
    this->ui.videosWidget->setStyleSheet(get_stylesheet("videoswidget"));
    this->ui.shoko_button->setStyleSheet(QString::fromUtf8("padding: 0; border: 0; margin:0;"));
    // ChangePalette() replaces the whole application palette before calling this, so the veil and
    // the rows' palette have to be re-derived here: with `mascots_background` off this restores the
    // inherited palette instead of leaving a stale translucent one behind after a toggle.
    this->applyBackgroundVeil();
}

void MainWindow::applyBackgroundVeil() {
    if (!this->App)
        return;
    const QPalette appPalette = this->App->palette();
    const bool backgroundEnabled = this->App->config
        && this->App->config->get_bool("mascots_background");
    // The whole-window veil alpha, not the rows' own -- that is the list alpha read below.
    int veilAlpha = BACKGROUND_ROW_ALPHA;
    if (this->App->config) {
        const double configured = this->App->config->get_double("mascots_background_opacity");
        veilAlpha = qBound(0, qRound(configured * 255.0), 255);
    }
    int rowAlpha = BACKGROUND_ROW_ALPHA;
    if (this->App->config) {
        const double configured = this->App->config->get_double("mascots_background_list_alpha");
        rowAlpha = qBound(0, qRound(configured * 255.0), 255);
    }
    // The alternate row's colour differs from the window's, so it is what decides how much layer
    // shows through every other row -- a readability question, not a taste one.
    int alternateAlpha = rowAlpha;
    if (this->App->config) {
        const double configured = this->App->config->get_double("mascots_background_alternate_alpha");
        alternateAlpha = qBound(0, qRound(configured * 255.0), 255);
    }
    // The layer is only worth scrimming while some of it shows: at a fully opaque veil the extra
    // fills changed the strip's grey, so the surfaces above ask this.
    const bool layerVisible = backgroundEnabled && veilAlpha < 255;
    const QPalette rowPalette = layerVisible
        ? get_background_row_palette(appPalette, rowAlpha, alternateAlpha)
        : appPalette;
    // The viewport's Base is cleared to alpha 0: both it and the rows paint a scrim, and stacking
    // the two made the layer invisible -- 0.85 over 0.85 leaves about 2% under a row. Only Base and
    // AlternateBase differ; no stylesheet, alternatingRowColors or delegate is touched.
    const QPalette viewportPalette = layerVisible
        ? get_background_row_palette(appPalette, 0, 0)
        : appPalette;
    this->ui.videosWidget->setPalette(rowPalette);
    this->ui.videosWidget->viewport()->setPalette(viewportPalette);
    // Qt's own alternating-rows painting cannot be translucent, so with the layer off the view is
    // handed back to it.
    this->ui.videosWidget->setTranslucentRows(layerVisible);
    // The palette does not colour the groove -- the style resolves it through the stylesheet
    // machinery, which stayed at the list alpha whatever palette was set -- so the alpha is a
    // stylesheet; at 1.00 it is cleared and the bar is stock again.
    int scrollbarAlpha = 255;
    if (layerVisible && this->App->config) {
        const double configured = this->App->config->get_double("mascots_background_scrollbar_alpha");
        scrollbarAlpha = qBound(0, qRound(configured * 255.0), 255);
    }
    for (QScrollBar* bar : { this->ui.videosWidget->verticalScrollBar(),
                             this->ui.videosWidget->horizontalScrollBar() }) {
        if (scrollbarAlpha >= 255) {
            bar->setStyleSheet(QString());
            continue;
        }
        const QColor groove = appPalette.color(QPalette::Window);
        const QColor handle = appPalette.color(QPalette::Button);
        bar->setStyleSheet(QStringLiteral(
            "QScrollBar { background: rgba(%1,%2,%3,%4); }"
            "QScrollBar::handle { background: rgba(%5,%6,%7,%4); }"
            "QScrollBar::add-page, QScrollBar::sub-page { background: none; }")
            .arg(groove.red()).arg(groove.green()).arg(groove.blue()).arg(scrollbarAlpha)
            .arg(handle.red()).arg(handle.green()).arg(handle.blue()));
    }
    // An alpha-0 palette is not enough: a polish after this call resets the viewport's palette to
    // the view's, so it paints a second scrim (0.85 over 0.85 measured (55,52,49) where the single
    // scrim is (68,49,30)). Stopping the fill makes the row fill the only scrim whatever the polish does.
    this->ui.videosWidget->viewport()->setAutoFillBackground(!layerVisible);
    // Both the current-video scroll area's viewport and its contents widget autofill with the
    // Window role, and the contents painted over the viewport's clear, so both are cleared here.
    // The restore below is Window, not Base: restoring Base moved the off state by 18 levels.
    QWidget* currentVideoFills[2] = {
        this->ui.currentVideoScrollArea->viewport(),
        this->ui.currentVideoScrollArea->widget()
    };
    for (QWidget* fill : currentVideoFills) {
        if (!fill)
            continue;
        if (layerVisible) {
            fill->setBackgroundRole(QPalette::NoRole);
            fill->setAutoFillBackground(false);
        }
        else {
            fill->setBackgroundRole(QPalette::Window);
            fill->setAutoFillBackground(true);
        }
    }
    // The window-wide veil is one rectangle in the controller's QQuickWidget scene: a widget veil
    // cannot be placed under the columns, since their QQuickWidget carries
    // Qt::WA_AlwaysStackOnTop, which the widget stack does not override. This scrim is the strip
    // above the list, which paints above that scene and takes the rows' alpha -- otherwise the layer
    // runs at full strength there and the two halves read as different transparencies.
    if (layerVisible) {
        if (!this->backgroundScrim) {
            this->backgroundScrim = new QWidget(this->ui.CenterContainer);
            // A plain QWidget fills with its Window role by default; the strip's colour is Base.
            this->backgroundScrim->setBackgroundRole(QPalette::Base);
            this->backgroundScrim->setAutoFillBackground(true);
            // It is scenery: clicks and hovers belong to the widgets above it.
            this->backgroundScrim->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            // The list moves without the window resizing -- a search bar opening -- and its y sets
            // the scrim's height.
            this->ui.videosWidget->installEventFilter(this);
        }
        this->backgroundScrim->setPalette(
            get_background_row_palette(appPalette, rowAlpha, alternateAlpha));
        // Below every sibling: the strip's own widgets paint on top of the scrim.
        this->backgroundScrim->lower();
        this->backgroundScrim->show();
        this->updateBackgroundScrim();
    }
    else if (this->backgroundScrim) {
        this->ui.videosWidget->removeEventFilter(this);
        this->backgroundScrim->hide();
    }
    // Last, whatever order the form built the panes in: all three are above the controller's
    // sheet by the time this returns.
    this->stackMascotPanes();
    // The veil and the backdrop are painted in the palette's Window colour, and a theme switch
    // reaches this method through changePalette(); without this push the scene keeps the previous
    // theme's colour until the next settings apply.
    if (this->mascotController)
        this->mascotController->pushVeil();
}

void MainWindow::updateBackgroundScrim() {
    if (!this->backgroundScrim)
        return;
    // No visibility gate: the scrim is built while the window is still hidden, and a child of a
    // hidden parent is not "visible". videosWidget's y() is already in CenterContainer's space.
    const QWidget* container = this->ui.CenterContainer;
    const int height = qBound(0, this->ui.videosWidget->y(), container->height());
    const QRect rect(0, 0, container->width(), height);
    if (this->backgroundScrim->geometry() != rect)
        this->backgroundScrim->setGeometry(rect);
}

void MainWindow::stackMascotPanes() {
    // The controller lowers its sheet to the bottom when it is created, so this only orders the
    // three panes among themselves -- their QQuickWidgets carry Qt::WA_AlwaysStackOnTop, which the
    // widget stack does not override, so no widget veil can be placed under them.
    this->ui.mascotLeftHost->raise();
    this->ui.mascotRightHost->raise();
    // Last, so the centre pane is above both columns whatever order the form built them in.
    this->ui.CenterContainer->raise();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event) {
    // The strip's height is the list's y, and the list moves inside its container without the
    // window resizing -- a search bar opening -- which the Resize branch above would miss.
    if (this->backgroundScrim && watched == this->ui.videosWidget
        && (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
        this->updateBackgroundScrim();
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::initRatingIcons() {
    QColor highlight_color = this->App->palette().color(QPalette::Highlight);
    QColor comp_color = utils::complementary_color(highlight_color);
    QPainter p;
    QIcon* oldicon = nullptr;
    QImage star_inactive = QImage(":/main/resources/star_inactive.png");

    if (this->inactive->isNull()) {
        oldicon = new QIcon(QPixmap::fromImage(star_inactive));
        this->inactive->swap(*oldicon);
        delete oldicon;
    }
    //
    QImage img_base = QImage(star_inactive);
    QImage img_star = QImage(":/main/resources/star_active.png");
    QImage star_border = QImage(":/main/resources/star_border_full.png");
    utils::changeQImageHue(img_star, highlight_color,0.9);
    //changeQImageHue(star_border, comp_color,0.9);
    p.begin(&img_base);
    p.drawImage(0, 0, img_star);
    p.drawImage(0, 0, star_border);
    p.end();
    oldicon = new QIcon(QPixmap::fromImage(img_base));
    this->active->swap(*oldicon);
    delete oldicon;
    //
    img_base = QImage(star_inactive);
    img_star = QImage(":/main/resources/star_half.png");
    star_border = QImage(":/main/resources/star_border_half.png");
    utils::changeQImageHue(img_star, highlight_color,0.9);
    //changeQImageHue(star_border, comp_color,0.9);
    p.begin(&img_base);
    p.drawImage(0, 0, img_star);
    p.drawImage(0, 0, star_border);
    p.end();
    oldicon = new QIcon(QPixmap::fromImage(img_base));
    this->halfactive->swap(*oldicon);
    delete oldicon;
}

QPersistentModelIndex MainWindow::modelIndexByPath(const QString& path) const {
    if (!this->videosModel) return QPersistentModelIndex();
    int r = this->videosModel->rowByPath(path);
    if (r < 0) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosModel->index(r, 0));
}

QPersistentModelIndex MainWindow::sortProxyIndexByPath(const QString& path) const {
    if (!this->videosSortProxy) return QPersistentModelIndex();
    const QPersistentModelIndex src = modelIndexByPath(path);
    if (!src.isValid()) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosSortProxy->mapFromSource(src));
}

QPersistentModelIndex MainWindow::filterProxyIndexByPath(const QString& path) const {
    const QPersistentModelIndex sortIdx = sortProxyIndexByPath(path);
    if (!sortIdx.isValid()) return QPersistentModelIndex();
    if (this->videosProxy) {
        return QPersistentModelIndex(this->videosProxy->mapFromSource(sortIdx));
    }
    return sortIdx;
}

QStringList MainWindow::selectedPaths() const {
    QStringList out;
    if (!this->videosProxy) return out;
    const auto rows = this->ui.videosWidget->selectionModel()->selectedRows(ListColumns["PATH_COLUMN"]);
    out.reserve(rows.size());
    for (const QModelIndex& proxyIdx : rows) {
        const QPersistentModelIndex persistent(proxyIdx);
        out.push_back(persistent.data(Qt::DisplayRole).toString());
    }
    return out;
}

QString MainWindow::currentSelectionPath() const {
    if (!this->videosProxy || !this->ui.videosWidget || !this->ui.videosWidget->selectionModel())
        return QString();
    // The cursor, not `selectedRows()` first: with a multi-row selection the cursor is the row the
    // user last landed on, which is the one "selected" means here.
    QModelIndex proxyIdx = this->ui.videosWidget->currentIndex();
    if (!proxyIdx.isValid()) {
        const auto rows = this->ui.videosWidget->selectionModel()->selectedRows(ListColumns["PATH_COLUMN"]);
        if (rows.isEmpty())
            return QString();
        proxyIdx = rows.first();
    }
    const QPersistentModelIndex pathProxyIdx(
        proxyIdx.sibling(proxyIdx.row(), ListColumns["PATH_COLUMN"]));
    if (!pathProxyIdx.isValid())
        return QString();
    return pathProxyIdx.data(Qt::DisplayRole).toString();
}

QList<int> MainWindow::selectedIds() const {
    QList<int> out;
    if (!this->videosProxy) return out;
    const auto rows = this->ui.videosWidget->selectionModel()->selectedRows(ListColumns["PATH_COLUMN"]);
    out.reserve(rows.size());
    for (const QModelIndex& proxyIdx : rows) {
        const QPersistentModelIndex persistent(proxyIdx);
        out.push_back(persistent.data(CustomRoles::id).toInt());
    }
    return out;
}

QString MainWindow::pathById(int id) const {
    const QPersistentModelIndex src = this->modelIndexById(id);
    if (!src.isValid()) return QString();
    return src.sibling(src.row(), ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
}

QPersistentModelIndex MainWindow::modelIndexById(int id) const {
    if (!this->videosModel) return QPersistentModelIndex();
    int r = this->videosModel->rowById(id);
    if (r < 0) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosModel->index(r, 0));
}

QPersistentModelIndex MainWindow::sortProxyIndexById(int id) const {
    if (!this->videosSortProxy) return QPersistentModelIndex();
    const QPersistentModelIndex src = modelIndexById(id);
    if (!src.isValid()) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosSortProxy->mapFromSource(src));
}

QPersistentModelIndex MainWindow::sortProxyIndexFromFilterIndex(const QModelIndex& filterIndex) const {
    if (!filterIndex.isValid() || !this->videosProxy) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosProxy->mapToSource(filterIndex));
}

QPersistentModelIndex MainWindow::modelIndexFromFilterIndex(const QModelIndex& filterIndex) const {
    return modelIndexFromSortIndex(sortProxyIndexFromFilterIndex(filterIndex));
}

QPersistentModelIndex MainWindow::modelIndexFromSortIndex(const QPersistentModelIndex& sortIndex) const {
    if (!sortIndex.isValid() || !this->videosSortProxy) return QPersistentModelIndex();
    return QPersistentModelIndex(this->videosSortProxy->mapToSource(sortIndex));
}

QPersistentModelIndex MainWindow::modelIndexFromAny(const QModelIndex& index) const {
    return modelIndexFromAny(QPersistentModelIndex(index));
}

QPersistentModelIndex MainWindow::modelIndexFromAny(const QPersistentModelIndex& index) const {
    if (!index.isValid()) return QPersistentModelIndex();
    if (index.model() == this->videosModel) return index;
    if (this->videosProxy && index.model() == this->videosProxy) {
        const QPersistentModelIndex sortIdx(this->videosProxy->mapToSource(index));
        return modelIndexFromSortIndex(sortIdx);
    }
    if (this->videosSortProxy && index.model() == this->videosSortProxy) {
        return modelIndexFromSortIndex(index);
    }
    return QPersistentModelIndex();
}

void MainWindow::updateRating(QPersistentModelIndex index, double old_value, double new_value) {
    if (!index.isValid()) return;
    const QPersistentModelIndex modelIdx = modelIndexFromAny(index);
    if (!modelIdx.isValid()) return;
    const QPersistentModelIndex pathIdx = modelIdx.sibling(modelIdx.row(), ListColumns["PATH_COLUMN"]);
    const QString path = pathIdx.data(Qt::DisplayRole).toString();
    const int id = pathIdx.data(CustomRoles::id).toInt();
    qMainApp->logger->log(QStringLiteral("Updating rating from %1 to %2 for \"%3\"").arg(old_value).arg(new_value).arg(path), "Stats", path);
    this->App->db->updateRating(id, new_value);
}

void MainWindow::updatePath(int video_id, QString new_path) {
    QMimeDatabase db;
    QMimeType guess_type = db.mimeTypeForFile(new_path);
    if (guess_type.isValid() && guess_type.name().startsWith("video")) {
        qMainApp->logger->log(QStringLiteral("Updating video with id \"%1\" to %2").arg(video_id).arg(new_path), "UpdatePath", new_path);
        this->App->db->db.transaction();
        this->App->db->updateItem(video_id, new_path);
        QString author = InsertSettingsDialog::get_author(new_path);
        QString name = InsertSettingsDialog::get_name(new_path);
        this->App->db->updateAuthor(video_id, author);
        this->App->db->updateName(video_id, name);
        this->App->db->db.commit();
        if (video_id == this->ui.currentVideo->id) {
            this->setCurrentVideo(video_id, new_path, name, author, this->ui.currentVideo->tags, false);
        }
        if (this->thumbnailManager) {
            this->thumbnailManager->enqueue_work({ new_path, false, false });
            this->thumbnailManager->start();
        }
        if (this->App->BpmManager) {
            QString bpmTypesStr = this->App->config->get("bpm_calculation_types");
            if (!bpmTypesStr.isEmpty()) {
                QStringList types = bpmTypesStr.split(',', Qt::SkipEmptyParts);
                QPersistentModelIndex srcIdx = modelIndexById(video_id);
                if (srcIdx.isValid()) {
                    QString type = srcIdx.sibling(srcIdx.row(), ListColumns["TYPE_COLUMN"]).data(Qt::DisplayRole).toString();
                    if (types.contains(type)) {
                        this->App->BpmManager->enqueue_work({ video_id, new_path });
                        this->App->BpmManager->start();
                    }
                }
            }
        }
        this->refreshVideosWidget(false, false);
        this->ui.videosWidget->findAndScrollToDelayed(new_path, true);
    }
}

 

void MainWindow::toggleSearchBar() {
    if (!this->ui.searchWidget->isVisible()) {
        this->lastScrolls.append({ "toggleSearchBar" ,this->ui.videosWidget->verticalScrollBar()->value() });
        this->ui.searchWidget->setVisible(true);
        if (!this->search_timer->isActive())
            this->search_timer->start(this->App->config->get("search_timer_interval").toInt());
        this->ui.searchBar->setFocus();
        if (!this->ui.searchBar->text().isEmpty())
            this->refreshVisibility(this->ui.searchBar->text());
    }
    else {
        this->ui.searchWidget->setVisible(false);
        this->refreshVisibility("");
        if (this->search_timer->isActive())
            this->search_timer->stop();
        do {
            if (this->lastScrolls.isEmpty()) {
                QPersistentModelIndex pidx = this->filterProxyIndexByPath(this->ui.currentVideo->path);
                if (pidx.isValid()) this->ui.videosWidget->scrollToDelayed(pidx, QAbstractItemView::PositionAtCenter);
                break;
            }
            QPair<QString, int> scroll_value = this->lastScrolls.takeLast();
            if (scroll_value.first == "toggleSearchBar") {
                this->ui.videosWidget->scrollToVerticalPositionDelayed(scroll_value.second);
                break;
            }
        } while (!this->lastScrolls.isEmpty());
    }
}

void MainWindow::toggleDates(bool scroll) {
    auto header = this->ui.videosWidget->header();
    if (!this->toggleDatesFlag) {
        header->setSectionHidden(ListColumns["DATE_CREATED_COLUMN"], false);
        header->setSectionHidden(ListColumns["LAST_WATCHED_COLUMN"], false);
        if (scroll) {
            this->lastScrolls.append({"toggleDates" ,this->ui.videosWidget->verticalScrollBar()->value()});
            this->ui.videosWidget->scrollToTop();
        }
        header->setSortIndicator(ListColumns["LAST_WATCHED_COLUMN"],Qt::SortOrder::DescendingOrder);
        this->toggleDatesFlag = true;
    }
    else {
        QString settings_str = QString();
        if (this->App->currentDB == "PLUS")
            settings_str = this->App->config->get("headers_plus_visible");
        else if (this->App->currentDB == "MINUS")
            settings_str = this->App->config->get("headers_minus_visible");
        QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (settings_list.contains("date_created"))
            header->setSectionHidden(ListColumns["DATE_CREATED_COLUMN"], false);
        else
            header->setSectionHidden(ListColumns["DATE_CREATED_COLUMN"], true);
        if (settings_list.contains("last_watched"))
            header->setSectionHidden(ListColumns["LAST_WATCHED_COLUMN"], false);
        else
            header->setSectionHidden(ListColumns["LAST_WATCHED_COLUMN"], true);
        header->setSortIndicator(ListColumns[this->App->config->get("sort_column")], (Qt::SortOrder)sortingDict[this->App->config->get("sort_order")]);
        do {
            if (this->lastScrolls.isEmpty()) {
                if (scroll) {
                    QPersistentModelIndex pidx = this->filterProxyIndexByPath(this->ui.currentVideo->path);
                    if (pidx.isValid()) this->ui.videosWidget->scrollToDelayed(pidx, QAbstractItemView::PositionAtCenter);
                }
                break;
            }
            QPair<QString, int> scroll_value = this->lastScrolls.takeLast();
            if (scroll_value.first == "toggleDates") {
                if(scroll)
                    this->ui.videosWidget->scrollToVerticalPositionDelayed(scroll_value.second);
                break;
            }
        } while (!this->lastScrolls.isEmpty());
        this->toggleDatesFlag = false;
    }
}

 

void MainWindow::refreshVisibility(QString search_text)
{
    bool watched_yes = true, watched_no = true, watched_mixed = false;
    QString settings_str;
    if (this->App->currentDB == "PLUS")
        settings_str = this->App->config->get("headers_plus_visible");
    else if (this->App->currentDB == "MINUS")
        settings_str = this->App->config->get("headers_minus_visible");
    QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    watched_yes = settings_list.contains("watched_yes");
    watched_no = settings_list.contains("watched_no");
    watched_mixed = settings_list.contains("watched_mixed");
    QString option = this->getWatchedVisibilityOption(watched_yes, watched_no, watched_mixed, this->ui.searchBar->isVisible(), this->ui.visibleOnlyCheckBox->isChecked());

    if (this->videosProxy) {
        this->videosProxy->setWatchedOption(option);
        this->videosProxy->setSearchText(search_text);
    }
    this->old_search = search_text;
}

void MainWindow::queueBpmCalculation(const QVector<VideoData>& rows) {
    if (!this->App->BpmManager) return;
    
    QString bpmTypesStr = this->App->config->get("bpm_calculation_types");
    if (bpmTypesStr.isEmpty()) return;
    
    QStringList types = bpmTypesStr.split(',', Qt::SkipEmptyParts);
    if (types.isEmpty()) return;
    
    int queuedCount = 0;

    for (const auto& row : rows) {
        if ((row.bpm <= 0) && types.contains(row.type)) {
            // Enqueue only if not already active
            if (!this->App->BpmManager->is_id_active(row.id)) {
                this->App->BpmManager->enqueue_work({row.id, row.path});
                queuedCount++;
            }
        }
    }
    
    if (queuedCount > 0) {
        this->App->BpmManager->start();
    }
}



// Model-based batch operations (ids)
void MainWindow::updateAuthors(const QList<int>& ids) {
    if (ids.isEmpty()) return;
    QString last = pathById(ids.last());
    int lastScroll = this->ui.videosWidget->verticalScrollBar()->value();
    this->App->db->db.transaction();
    for (int id : ids) {
        QString author = InsertSettingsDialog::get_author(pathById(id));
        this->App->db->updateAuthor(id, author);
    }
    this->App->db->db.commit();
    this->refreshVideosWidget(false, true);
    this->ui.videosWidget->findAndScrollToDelayed(last, false);
    this->ui.videosWidget->scrollToVerticalPositionDelayed(lastScroll);
}

void MainWindow::updateAuthors(QString value, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    QString last = pathById(ids.last());
    int lastScroll = this->ui.videosWidget->verticalScrollBar()->value();
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->updateAuthor(id, value);
    this->App->db->db.commit();
    this->refreshVideosWidget(false, true);
    this->ui.videosWidget->findAndScrollToDelayed(last, false);
    this->ui.videosWidget->scrollToVerticalPositionDelayed(lastScroll);
}

void MainWindow::updateNames(const QList<int>& ids) {
    if (ids.isEmpty()) return;
    QString last = pathById(ids.last());
    int lastScroll = this->ui.videosWidget->verticalScrollBar()->value();
    this->App->db->db.transaction();
    for (int id : ids) {
        QString name = InsertSettingsDialog::get_name(pathById(id));
        this->App->db->updateName(id, name);
    }
    this->App->db->db.commit();
    this->refreshVideosWidget(false, true);
    this->ui.videosWidget->findAndScrollToDelayed(last, false);
    this->ui.videosWidget->scrollToVerticalPositionDelayed(lastScroll);
}

void MainWindow::updateNames(QString value, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    QString last = pathById(ids.last());
    int lastScroll = this->ui.videosWidget->verticalScrollBar()->value();
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->updateName(id, value);
    this->App->db->db.commit();
    this->refreshVideosWidget(false, true);
    this->ui.videosWidget->findAndScrollToDelayed(last, false);
    this->ui.videosWidget->scrollToVerticalPositionDelayed(lastScroll);
}

void MainWindow::setType(QString type, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->updateType(id, type);
    this->App->db->db.commit();
    this->refreshVideosWidget(true, true);
    
    if (this->App->BpmManager) {
        QString bpmTypesStr = this->App->config->get("bpm_calculation_types");
        if (!bpmTypesStr.isEmpty()) {
            QStringList types = bpmTypesStr.split(',', Qt::SkipEmptyParts);
            if (types.contains(type)) {
                bool queued = false;
                for (int id : ids) {
                    QString p = pathById(id);
                    if (!p.isEmpty() && !this->App->BpmManager->is_id_active(id)) {
                        this->App->BpmManager->enqueue_work({ id, p });
                        queued = true;
                    }
                }
                if (queued) {
                    this->App->BpmManager->start();
                }
            }
        }
    }
}

void MainWindow::setViews(int value, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->setViews(id, value);
    this->App->db->db.commit();
    this->refreshVideosWidget(true, true);
}

void MainWindow::setBpm(double value, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->updateBpm(id, value);
    this->App->db->db.commit();
    this->refreshVideosWidget(true, true);
}

void MainWindow::incrementViews(int count, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->incrementVideoViews(id, count, false);
    this->App->db->db.commit();
    this->refreshVideosWidget(true, true);
}

void MainWindow::setWatched(QString value, const QList<int>& ids) {
    if (ids.isEmpty()) return;
    this->App->db->db.transaction();
    for (int id : ids) this->App->db->updateWatchedState(id, value, false, value == "Yes");
    this->App->db->db.commit();
    this->refreshVideosWidget(true, true);
}

void MainWindow::DeleteDialogButton(const QList<int>& ids) {
    DeleteDialog dialog = DeleteDialog(this);
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        if (!ids.isEmpty()) {
            if (this->App->VW->mainPlayer && ids.contains(this->App->VW->mainPlayer->video_id)) {
                if (watchhistory::hasWatchToPersist(this->App->VW->mainPlayer) && watchhistory::isTrackedVideo(this->App->VW->mainPlayer)) {
                    watchhistory::flushPlayer(this->App->db, *this->App->VW->mainPlayer, this->App->VW->currentSessionId(), false, false);
                    this->App->VW->mainPlayer->activeWatchHistoryRowId = -1;
                }
            }
            this->App->db->db.transaction();
            for (int id : ids) {
                QString p = pathById(id);
                this->App->db->deleteVideo(id);
                generateThumbnailRunnable::deleteThumbnail(p);
            }
            this->App->db->db.commit();
            this->refreshVideosWidget();
            this->updateTotalListLabel();
        }
    }
}

void MainWindow::refreshVisibility()
{
    if (this->ui.searchBar->isVisible()) {
        this->refreshVisibility(this->old_search);
    }
    else {
        this->refreshVisibility("");
    }
}

void MainWindow::init_icons() {
    if (this->animatedIconEnabled && this->animatedIcon && this->App->config->get_bool("show_default_icon_when_idle")) {
        this->animatedIcon->initIcon(false);
    }
    else if (this->animatedIconEnabled && this->animatedIcon && not this->App->config->get_bool("show_default_icon_when_idle")) {
        this->animatedIcon->initIcon(true);
    }
    else {
        this->setIcon(this->getIconByStage(0));
    }
}

void MainWindow::openStats() {
    StatsDialog *dialog = new StatsDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    
    // Setup all statistics sections
    dialog->setupTimeStats(this->App);
    dialog->setupVideoStats(this->App);
    dialog->setupRatingStats(this->App);
    dialog->setupAchievements(this->App);
    dialog->setupStreaksTab(this->App);
    dialog->setupAuthorsTab(this->App);
    dialog->setupChartsTab(this->App);
    dialog->setupRecordsTab(this->App);
    dialog->setupLibraryTab(this->App);
    dialog->setupTagsTab(this->App);
    dialog->setupSessionsTab(this->App);

    // Play sound effects
    this->App->soundPlayer->playSoundEffectChain(1.1);
    this->App->soundPlayer->playSoundEffectChain(1.1);
    this->App->soundPlayer->playSoundEffectChain(1.1);
    this->App->soundPlayer->playSoundEffectChain(1);
    this->App->soundPlayer->playSoundEffectChain(1);
    this->App->soundPlayer->playSoundEffectChain(1);

    dialog->show();
    dialog->raise();
}

void MainWindow::iconActivated(QSystemTrayIcon::ActivationReason reason) {
    switch (reason) {
    case QSystemTrayIcon::Trigger:
    case QSystemTrayIcon::DoubleClick: {
        this->showNormal();
        this->raise();
        this->activateWindow();
        this->updateProgressBar(this->position, this->duration);
        break;
    }
    case QSystemTrayIcon::MiddleClick: {
        this->App->soundPlayer->playSoundEffect();
        this->watchCurrent();
        break;
    }
    case QSystemTrayIcon::Context: {
        QMenu *menu = this->trayIconContextMenu(this);
        menu->popup(QCursor::pos());
        this->connect(menu, &QMenu::aboutToHide, menu, [menu] {menu->deleteLater(); });
        break;
    }
    default:
        ;
    }
}

QMenu* MainWindow::trayIconContextMenu(QWidget* parent) {
    QMenu* traycontextmenu = new QMenu(parent);
    noRightClickEventFilter* filter = new noRightClickEventFilter(traycontextmenu);
    traycontextmenu->installEventFilter(filter);
    traycontextmenu->setObjectName("TrayContextMenu");
    traycontextmenu->setContextMenuPolicy(Qt::CustomContextMenu);
    traycontextmenu->addAction("Watch", [this] {
        this->watchCurrent();
        });
    NextVideoModes::Mode mode = this->getNextVideoMode();
    QString mode_text;
    switch (mode) {
        case NextVideoModes::Sequential:
            mode_text = "Next";
            break;
        case NextVideoModes::Random:
            mode_text = "Next (R)";
            break;
        case NextVideoModes::SeriesRandom:
            mode_text = "Next (SR)";
            break;
        default:
            mode_text = "Next"; // Default to Sequential
            break;
    }
    traycontextmenu->addAction(mode_text, [this] {
        this->NextButtonClicked(true, this->getCheckedUpdateWatchedToggleButton());
    });
    traycontextmenu->addAction(QStringLiteral("Change (%1)").arg(this->getCategoryName()), [this] {
        this->switchCurrentDB();
    });
    traycontextmenu->addSeparator();
    traycontextmenu->addAction("Settings", [this] {this->settingsDialogButton(); });
    traycontextmenu->addAction("Stats", [this] {this->openStats(); });
    traycontextmenu->addAction(QIcon(":/shoko/resources/shoko_icon.png"), "Shoko", [this] {this->ui.shoko_button->button_clicked(); });
    traycontextmenu->addSeparator();
    traycontextmenu->addAction("Exit", [this] {this->quit(); });
    return traycontextmenu;
}

void MainWindow::setCounterDialogButton() {
    setCounterDialog dialog = setCounterDialog(this);
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        if (dialog.flag == "set")
            this->setCounterVar(dialog.ui.spinBox->value());
        if (dialog.flag == "add")
            this->incrementCounterVar(dialog.ui.spinBox->value());
        if (dialog.flag == "substract")
            this->incrementCounterVar(-dialog.ui.spinBox->value());
    }
}

void MainWindow::loadIcons(QString path)
{
    if (QDir(path).exists()) {
        this->IconsStage[0] = utils::getFilesQt(path + "/0");
        this->IconsStage[1] = utils::getFilesQt(path + "/1");
        this->IconsStage[2] = utils::getFilesQt(path + "/2");
    }
    else {
        this->IconsStage[0] = { "" };
        this->IconsStage[1] = { "" };
        this->IconsStage[2] = { "" };
    }
}

QIcon MainWindow::getIconByStage(int stage)
{
    int size = this->IconsStage[stage].size();
    if (size > 0){
        int random_index = utils::randint(0, size - 1);
        return QIcon(this->IconsStage[stage][random_index]);
    }
    return QIcon();
}

void MainWindow::setIsWatching(bool watching)
{
    this->isWatching = watching;
}

void MainWindow::updateIconByWatchingState() {
    if (this->animatedIconEnabled and this->animatedIcon) {
        if (this->isWatching == true)
            this->animatedIcon->animatedIconEvent.set();
        else {
            this->animatedIcon->animatedIconEvent.clear();
            if (this->App->config->get_bool("show_default_icon_when_idle")) {
                this->setIcon(this->getIconByStage(2));
            }
        }
    }
    else {
        if (this->isWatching == true)
            this->setIcon(this->getIconByStage(1));
        else
            this->setIcon(this->getIconByStage(2));
    }
}

void MainWindow::setIcon(QIcon icon)
{
    if (!icon.isNull()) {
        QGuiApplication::setWindowIcon(icon);
        //this->setWindowIcon(icon);
        if (this->trayIcon != nullptr) {
            this->trayIcon->setIcon(icon);
        }
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    event->ignore();
    if (this->trayIcon->isVisible() && this->isVisible()) {
        this->App->soundPlayer->playSoundEffect();
        // The preview is a separate top-level window, so hiding the main window no
        // longer hides it implicitly.
        this->closePreviewTooltip();
        this->hide();
    }
    else {
        this->quit();
    }
}

void MainWindow::quit() {
    if (this->dailyProgressTimer)
        this->dailyProgressTimer->stop();
    this->saveDailyProgressState();
    this->App->stop_handle();
    QCoreApplication::quit();
}

void MainWindow::initMascotAnimation()
{
    if (this->App->config->get_bool("mascots_animated") and this->App->MascotsAnimation) {
        this->App->MascotsAnimation->start_running();
    }
}

void MainWindow::updateMascot(MascotSide mascot, int bandIndex) {
    this->mascotController->advanceBand(mascot, bandIndex);
}

void MainWindow::updateMascots(bool forced_mirror)
{
    try {
        this->mascotController->nextImages(forced_mirror);
    }
    catch (...) {
        this->hideMascots();
        qDebug("Set Mascots exception.");
    }
}

void MainWindow::updateThemeHighlightColorFromMascot(MascotSide mascot, int bandIndex, bool weighted) {
    // The decode already extracted the palette, so there is nothing to re-extract here.
    color_area color = this->mascotController->colorForBand(mascot, bandIndex, weighted);
    if (color.color.isValid())
        this->setThemeHighlightColor(color.color);
}

void MainWindow::setThemeHighlightColor(QColor color) {
    QPalette p = this->App->palette();
    p.setColor(QPalette::Highlight, color);
    p.setColor(QPalette::HighlightedText, utils::complementary_color(color));
    this->changePalette(p);
}

void MainWindow::openThumbnails(QString path) {
    QString cachename = generateThumbnailRunnable::getThumbnailFilename(path);
    QString cachepath = QString(THUMBNAILS_CACHE_PATH) + "/" + cachename;
    QFileInfo file(cachepath);
    if (file.exists()) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(file.absoluteFilePath()));
    }
    else {
        this->thumbnailManager->enqueue_work_front({ path, false, true });
        this->thumbnailManager->start();
    }
}

PreviewVideoWindow* MainWindow::createPreviewPopup(const QString& path, QWidget* parent, bool rememberPosition, bool randomHover)
{
    // Native QQuickView popup, transient to the window that opened it. This avoids the
    // QQuickWidget-as-popup white flicker (QTBUG-88706 / QTBUG-69558) while keeping a
    // real window-level parent/owner relationship.
    auto* popup = new PreviewVideoWindow(parent ? parent : this);
    popup->path = path;
    popup->setSeekSeconds(this->App->config->get("preview_seek_seconds").toDouble());

    popup->setSource(path);
    popup->setStartDelay(0);
    int previewVolume = qBound(0, this->App->config->get("preview_volume").toInt(), 100);
    popup->setVolume(previewVolume);
    popup->setRandomOnHoverEnabled(randomHover);
    popup->setRandomStartEnabled(this->App->config->get_bool("preview_random_start"));
    bool useRemember = rememberPosition && !randomHover;
    popup->setRememberPositionEnabled(useRemember);
    bool seeded = this->App->config->get_bool("preview_seeded_random") && this->App->config->get_bool("random_use_seed");
    popup->setSeededRandom(seeded, this->App->config->get("random_seed"));
    double overlayScale = std::max(0.1, this->App->config->get("preview_overlay_scale").toDouble());
    int overlayPadX = std::max(0, this->App->config->get("preview_overlay_pad_x").toInt());
    int overlayPadY = std::max(0, this->App->config->get("preview_overlay_pad_y").toInt());
    int overlayMargin = std::max(0, this->App->config->get("preview_overlay_margin").toInt());
    popup->setOverlayStyle(overlayScale, overlayPadX, overlayPadY, overlayMargin);
    popup->setMuted(false);

    if (useRemember) {
        qint64 cached = this->cachedPreviewPosition(path);
        if (cached > 0)
            popup->restoreLastPosition(cached);
    }

    return popup;
}

void MainWindow::showPreviewTooltip(const QModelIndex& proxyIndex)
{
    if (!this->App->config->get_bool("preview_main_enabled"))
        return;

    if (!proxyIndex.isValid())
        return;
    const QPersistentModelIndex modelIdx = this->modelIndexFromFilterIndex(proxyIndex);
    if (!modelIdx.isValid())
        return;
    const QString path = modelIdx.sibling(modelIdx.row(), ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    if (path.isEmpty())
        return;
    QFileInfo info(path);
    if (!info.exists())
        return;

    this->closePreviewTooltip();

    // Main list previews do not use hover-random; keep deterministic position handling here
    bool randomHover = false;
    bool rememberPosition = this->App->config->get_bool("preview_remember_position") && !randomHover;
    auto* popup = this->createPreviewPopup(path, this, rememberPosition, randomHover);
    popup->setProperty("storeOnClose", true);
    this->previewTooltip = popup;

    QPoint globalPos = QCursor::pos();
    QRect screenRect;
    if (QScreen* screen = QGuiApplication::screenAt(globalPos)) {
        screenRect = screen->availableGeometry();
    } else if (QScreen* primary = QGuiApplication::primaryScreen()) {
        screenRect = primary->availableGeometry();
    }

    int screenMaxW = screenRect.isValid() ? screenRect.width() : 1920;
    int screenMaxH = screenRect.isValid() ? screenRect.height() : 1080;
    int popupW = qBound(160, this->App->config->get("preview_main_width").toInt(), screenMaxW);
    int popupH = qBound(120, this->App->config->get("preview_main_height").toInt(), screenMaxH);
    QSize popupSize(popupW, popupH);
    popup->resize(popupSize);

    const QPoint anchorTarget = PreviewVideoWindow::popupPosition(screenRect, globalPos, popupSize);
    auto clampForSize = [screenRect, anchorTarget](int w, int h) {
        return PreviewVideoWindow::clampToScreen(screenRect, anchorTarget, QSize(w, h));
    };

    popup->setPosition(clampForSize(popupW, popupH));

    auto popupSizeState = std::make_shared<QSize>(popupSize);
    QObject::connect(popup, &PreviewVideoWindow::videoSizeKnown, popup, [popup, popupSizeState, clampForSize, screenMaxW, screenMaxH](const QSize& videoSize) {
        if (!videoSize.isValid() || videoSize.height() == 0 || !popup)
            return;
        const int nonPreviewHeight = 0; // QQuickView has no widget layout margins
        QSize baseSize = *popupSizeState;
        double aspect = static_cast<double>(videoSize.width()) / static_cast<double>(videoSize.height());
        QSize adjusted = utils::adjustSizeForAspect(baseSize, 1.0, nonPreviewHeight, { aspect });
        int newW = qBound(160, adjusted.width(), screenMaxW);
        int newH = qBound(120, adjusted.height(), screenMaxH);
        popupSizeState->setWidth(newW);
        popupSizeState->setHeight(newH);
        popup->resize(*popupSizeState);
        QPoint pos = clampForSize(newW, newH);
        popup->setPosition(pos);
    });

    connect(popup, &PreviewVideoWindow::finished, this, [this, popup, rememberPosition]() {
        if (!popup->property("storeOnClose").toBool()) {
            this->previewTooltip = nullptr;
            return;
        }
        qint64 resume = popup->positionForResume();
        QString pathKey = popup->path;
        if (rememberPosition && resume > 0 && !pathKey.isEmpty()) {
            this->updatePreviewPositionCache(pathKey, resume);
        }
        this->previewTooltip = nullptr;
    });

    popup->show();
    popup->prepareInitialFrame(true);
}

void MainWindow::closePreviewTooltip(bool storePosition)
{
    if (!this->previewTooltip)
        return;
    auto* popup = this->previewTooltip.data();
    if (popup) {
        popup->setProperty("storeOnClose", storePosition);
    }
    this->previewTooltip->close();
    this->previewTooltip = nullptr;
}

void MainWindow::updatePreviewPositionCache(const QString& path, qint64 positionMs)
{
    int limit = this->previewHistoryLimit();
    if (limit <= 0 || positionMs <= 0) {
        this->previewPositionCache.remove(path);
        this->previewHistoryOrder.removeAll(path);
        return;
    }

    if (this->previewPositionCache.contains(path))
        this->previewHistoryOrder.removeAll(path);
    this->previewPositionCache.insert(path, positionMs);
    this->previewHistoryOrder.prepend(path);

    while (this->previewHistoryOrder.size() > limit) {
        QString evicted = this->previewHistoryOrder.takeLast();
        this->previewPositionCache.remove(evicted);
    }
}

qint64 MainWindow::cachedPreviewPosition(const QString& path) const
{
    return this->previewPositionCache.value(path, 0);
}

int MainWindow::previewHistoryLimit() const
{
    int limit = this->App ? this->App->config->get("preview_main_history_count").toInt() : 0;
    return std::max(0, limit);
}

void MainWindow::flipMascots()
{
    this->mascotController->flipBoth();
}

void MainWindow::showMascots()
{
    this->ui.mascotLeftHost->show();
    this->ui.mascotRightHost->show();
    // Before start(): the hosts start at the .ui's min 0 / max 16777215, so without this the first
    // frame's width would depend on an unrelated later resize.
    this->applyMascotWidth(this->width(), this->App->config->get_double("mascots_width_percent"));
    this->mascotController->start();
    //QTimer::singleShot(20, [this] {this->resize_center(1300, this->height()); });
}

void MainWindow::hideMascots()
{
    // With `mascots_background` on, turning the columns off must not kill the layer behind them:
    // only the panel pair is torn down. With the key off the controller stops completely.
    if (this->App->config->get_bool("mascots_background"))
        this->mascotController->stopPanels();
    else
        this->mascotController->stop();
    this->ui.mascotLeftHost->hide();
    this->ui.mascotRightHost->hide();
    //QTimer::singleShot(20, [this] {this->resize_center(800, this->height()); });
}

void MainWindow::shutdownMascots()
{
    // The window is going away, so the host visibility is left alone; stop() releases the pins
    // that keep the cache inside its bounds.
    this->mascotController->stop();
}

bool MainWindow::initMusic()
{
    if (this->App->musicPlayer != nullptr) {
        QString inittrack = this->App->config->get("music_init_track_path");
        QString playlist = this->App->config->get("music_playlist_path");
        this->App->musicPlayer->setVolume(this->App->config->get("music_volume").toInt());
        bool music_random_start = this->App->config->get_bool("music_random_start");
        bool music_loop_first = this->App->config->get_bool("music_loop_first");
        if (music_random_start && !music_loop_first) {
            this->App->musicPlayer->init("", playlist,false,true, this->App->config->get_bool("sound_effects_start"));
        }
        else if (music_random_start && music_loop_first) {
            this->App->musicPlayer->init("", playlist,true,true, this->App->config->get_bool("sound_effects_start"));
        }
        else if (!music_random_start && !music_loop_first) {
            this->App->musicPlayer->init(inittrack, playlist,false,false, this->App->config->get_bool("sound_effects_start"));
        }
        else if (!music_random_start && music_loop_first) {
            this->App->musicPlayer->init(inittrack, playlist, true,false, this->App->config->get_bool("sound_effects_start"));
        }
        this->App->musicPlayer->play();
        return true;
    }
    return false;
}

void MainWindow::bringWindowToFront()
{
    this->setWindowState((this->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    this->raise();
    this->activateWindow();
}

void MainWindow::center() {
    QRect frame_geo = this->frameGeometry();
    QScreen *screen = this->window()->windowHandle()->screen();
    QPoint center_loc = screen->geometry().center();
    frame_geo.moveCenter(center_loc);
    this->move(frame_geo.topLeft());
}

void MainWindow::resize_center(int w, int h)
{
    if (this->windowState() != Qt::WindowMaximized) {
        this->resize(w, h);
        this->center();
    }
}

int MainWindow::readPlayerVolume(QSharedPointer<BasePlayer> player, int timeoutMs)
{
    if (!player)
        return -1;
    int reported = -1;
    QEventLoop loop;
    QTimer timeout;
    timeout.setSingleShot(true);
    QTimer settle;
    settle.setSingleShot(true);
    // Do not quit on the first report: a notification that was already queued could be
    // older than the CMD_GETVOLUME response. Wait a short settle window for the latest.
    const QMetaObject::Connection volumeConnection = QObject::connect(
        player.data(), &BasePlayer::volumeChanged, &loop,
        [&reported, &settle](int volume) {
            reported = volume;
            settle.start(MainWindow::VOLUME_READ_SETTLE_MS);
        });
    QObject::connect(&settle, &QTimer::timeout, &loop, &QEventLoop::quit);
    QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
    timeout.start(timeoutMs);
    player->requestVolume();
    loop.exec();
    QObject::disconnect(volumeConnection);
    return reported;
}

bool MainWindow::setPlayerVolumeAndVerify(QSharedPointer<BasePlayer> player, int target, int timeoutMs)
{
    if (!player)
        return false;
    const int clampedTarget = qBound(0, target, 100);
    QElapsedTimer elapsed;
    elapsed.start();
    int attempts = 0;
    while (elapsed.elapsed() < timeoutMs && attempts < 4) {
        player->setVolume(clampedTarget);
        const int remaining = timeoutMs - static_cast<int>(elapsed.elapsed());
        const int queryTimeout = std::max(100, std::min(VOLUME_SET_QUERY_TIMEOUT_MS, remaining));
        if (this->readPlayerVolume(player, queryTimeout) == clampedTarget)
            return true;
        ++attempts;
    }
    return false;
}

bool MainWindow::ensureSafeVolumeForSwitch(QSharedPointer<BasePlayer> player)
{
    Config* config = this->App ? this->App->config : nullptr;
    if (!config || !config->get_bool("next_volume_guard_enabled") || !player)
        return true;
    if (this->volumeGuardActive)
        return false;
    QScopedValueRollback<bool> guardActive(this->volumeGuardActive, true);

    bool thresholdOk = false;
    bool targetOk = false;
    int threshold = config->get("next_volume_guard_threshold").toInt(&thresholdOk);
    int target = config->get("next_volume_guard_target").toInt(&targetOk);
    if (!thresholdOk)
        threshold = 50;
    if (!targetOk)
        target = 20;
    threshold = qBound(1, threshold, 100);
    target = qBound(0, target, 100);

    const int current = this->readPlayerVolume(player, VOLUME_QUERY_TIMEOUT_MS);
    if (current < 0) {
        qMainApp->logger->log(QStringLiteral("Next volume guard: the player did not report its volume, check skipped."), "Video");
        return true;
    }
    if (current < threshold)
        return true;

    QMessageBox box;
    box.setWindowTitle(QStringLiteral("High player volume"));
    box.setIcon(QMessageBox::NoIcon);
    box.setText(QStringLiteral("The player volume is at %1%.").arg(current));
    box.setInformativeText(QStringLiteral("The next video can be much louder. Lower the volume before switching?"));
    QPushButton* lowerButton = box.addButton(QStringLiteral("Set to %1% and continue").arg(target), QMessageBox::AcceptRole);
    QPushButton* ignoreButton = box.addButton(QStringLiteral("Ignore and continue"), QMessageBox::AcceptRole);
    QPushButton* cancelButton = box.addButton(QMessageBox::Cancel);
    box.setDefaultButton(lowerButton);
    box.setEscapeButton(cancelButton);

    utils::exec_topmost_message_box(box, qMainApp->uiAutomation, player->player_hwnd);

    QAbstractButton* clicked = box.clickedButton();
    if (clicked == ignoreButton) {
        qMainApp->logger->log(QStringLiteral("Next volume guard: volume %1% is at or above %2%; ignored.").arg(current).arg(threshold), "Video");
        return true;
    }
    if (clicked != lowerButton) {
        qMainApp->logger->log(QStringLiteral("Next volume guard: volume change to %1% cancelled.").arg(target), "Video");
        return false;
    }

    qMainApp->logger->log(QStringLiteral("Next volume guard: lowering the player volume from %1% to %2% before switching.").arg(current).arg(target), "Video");
    if (!this->setPlayerVolumeAndVerify(player, target, VOLUME_SET_TIMEOUT_MS)) {
        const QString message = QStringLiteral("The player did not confirm the volume change to %1%. The video was not switched.").arg(target);
        qMainApp->logger->log(message, "Error");
        QMessageBox errorBox;
        errorBox.setWindowTitle(QStringLiteral("Volume not changed"));
        errorBox.setIcon(QMessageBox::NoIcon);
        errorBox.setText(message);
        utils::exec_topmost_message_box(errorBox, qMainApp->uiAutomation, player->player_hwnd);
        return false;
    }
    qMainApp->logger->log(QStringLiteral("Next volume guard: volume change to %1% confirmed.").arg(target), "Video");
    return true;
}

bool MainWindow::NextButtonClicked(bool increment, bool update_watched_state, bool skipped) {
    return this->NextButtonClicked(this->App->VW->mainPlayer, increment, update_watched_state, skipped);
}

bool MainWindow::NextButtonClicked(QSharedPointer<BasePlayer> player, bool increment, bool update_watched_state, bool skipped, bool volumeGuardChecked) {
    if (!volumeGuardChecked && !this->ensureSafeVolumeForSwitch(player))
        return false;
    NextVideoModes::Mode mode = this->getNextVideoMode();

    int oldVideoId = -1;
    double oldWatchedTime = 0.0, oldPos = -1, oldStartProgress = 0;
    QString oldCategory, oldVideoPath;
    if (increment && player) {
        oldVideoId = player->video_id;
        oldCategory = player->category();
        oldVideoPath = player->videoPath();
        oldStartProgress = player->startProgress;
        oldPos = player->position;
        oldWatchedTime = player->videoWatchedTime();
    } else if (increment) {
        oldVideoId = this->ui.currentVideo->id;
        oldCategory = this->App->currentDB;
        oldVideoPath = this->ui.currentVideo->path;
    }

    int oldWatchHistoryRowId = player ? player->activeWatchHistoryRowId : -1;

    double actualDelta = 0.0;
    if (this->counter_use_actual_watch_time && increment && player) {
        actualDelta = oldWatchedTime - player->lastCheckpointWatchedTime;
        player->lastCheckpointWatchedTime = oldWatchedTime;
    }

    bool video_changed = this->NextVideo(mode, increment, update_watched_state, skipped, actualDelta);

    if (increment && video_changed && oldVideoId >= 0) {
        this->App->VW->ensureSession();
        watchhistory::RowState oldRow;
        oldRow.rowId = oldWatchHistoryRowId;
        oldRow.videoId = oldVideoId;
        oldRow.category = oldCategory;
        oldRow.videoPath = oldVideoPath;
        oldRow.watchedStart = oldStartProgress;
        oldRow.watchedEnd = watchhistory::resolveEndPosition(oldPos, player ? player->duration : -1.0, oldStartProgress, true);
        oldRow.watchedTime = oldWatchedTime;
        oldRow.completed = true;
        watchhistory::flush(this->App->db, oldRow, this->App->VW->currentSessionId());
        // flush() may have INSERTed a new row; the resulting id is written back
        // into oldRow.rowId. The snapshot is passed explicitly so we never need
        // to temporarily mutate the player's own row id here.
        if (player) player->activeWatchHistoryRowId = -1;
        this->checkDailyProgress();
    }

    if (player) {
        if (video_changed) {
            this->changePlayerVideo(player, this->ui.currentVideo->path, this->ui.currentVideo->id, 0);
        }
        else {
            player->change_in_progress = false;
        }
    }
    if (video_changed) {
        if (this->animatedIconEnabled)
            this->animatedIcon->setRandomIcon(not this->App->config->get_bool("show_default_icon_when_idle"));
        if (this->App->config->get_bool("mascots"))
            this->updateMascots();
    }
    this->updateVideoListRandomProbabilitiesIfVisible();
    return video_changed;
}

NextVideoSettings MainWindow::getNextVideoSettings() {
    NextVideoSettings settings;
    settings.random_mode = static_cast<RandomModes::Mode>(this->App->config->get(this->getRandomButtonConfigKey()).toInt());
    const bool specialTypesConfigured = !svTypes.isEmpty();
    if (specialTypesConfigured && this->sv_count >= this->sv_target_count) {
        settings.vid_type_include = svTypes;
        settings.vid_type_exclude = {};
        QJsonObject random_settings = getRandomSettings(settings.random_mode, settings.ignore_filters_and_defaults, settings.vid_type_include, settings.vid_type_exclude);
        QString seed = this->App->config->get_bool("random_use_seed") ? this->App->config->get("random_seed") : "";
        //settings.sv_is_available = !this->getRandomVideo(seed, this->getWeightedBiasSettings(), random_settings).isEmpty();
        settings.sv_is_available = !this->App->db->getVideos(this->App->currentDB, random_settings, true).isEmpty();
        settings.next_video_is_sv = true;
        if (!settings.sv_is_available) {
            settings.vid_type_include = {};
        }
    }
    else {
        settings.next_video_is_sv = false;
        settings.vid_type_include = {};
        settings.vid_type_exclude = specialTypesConfigured ? svTypes : QStringList{};
    }
    return settings;
}

int MainWindow::nextChoiceCountFromConfig() const {
    int count = this->App->config->get("next_multichoice_count").toInt();
    if (count < 1) {
        count = 1;
    }
    return count;
}

int MainWindow::getNextChoiceRefreshCounter() const {
    return this->App->db->getMainInfoValue("next_choice_refresh_counter", this->App->currentDB, "0").toInt();
}

void MainWindow::setNextChoiceRefreshCounter(int value) {
    if (value < 0) {
        value = 0;
    }
    this->App->db->setMainInfoValue("next_choice_refresh_counter", this->App->currentDB, QString::number(value));
}

int MainWindow::getNextChoiceRollCounter() const {
    return this->App->db->getMainInfoValue("next_choice_roll_counter", this->App->currentDB, "0").toInt();
}

void MainWindow::setNextChoiceRollCounter(int value) {
    if (value < 0) {
        value = 0;
    }
    this->App->db->setMainInfoValue("next_choice_roll_counter", this->App->currentDB, QString::number(value));
}

bool MainWindow::appendOnRefreshEnabled() const
{
    return this->App->config->get_bool("next_multichoice_append_on_refresh");
}

void MainWindow::beginChoiceDisplaySession() {
    this->choiceDisplaySession = ChoiceDisplaySession();
    this->choiceDisplaySession.active = true;
}

// Mirrors NextChoiceDialog::setChoices(): the same three outcomes (append tail / truncate /
// replace) decide which cards are on screen, so the skip records agree with the display.
void MainWindow::noteChoiceCardsDisplayed(const QList<NextVideoChoice>& candidates) {
    ChoiceDisplaySession& session = this->choiceDisplaySession;
    if (!session.active) return;

    QList<int> next;
    next.reserve(candidates.size());
    for (const NextVideoChoice& choice : candidates) {
        if (choice.id >= 0) next.append(choice.id);
    }
    if (next == session.displayedIds) return;

    auto isPrefix = [](const QList<int>& prefix, const QList<int>& whole) {
        if (prefix.size() > whole.size()) return false;
        for (int i = 0; i < prefix.size(); ++i) {
            if (prefix[i] != whole[i]) return false;
        }
        return true;
    };

    // The dialog's appendMode flips on right-click inside the dialog. toggleAppendMode()
    // rebuilds the cards before it writes the config, so during the toggle's own rebuild this
    // read can still see the old mode; that is safe because branch 3 skips only ids absent
    // from the new list, so a prefix extension records nothing — identical to branch 1.
    const bool appendMode = this->appendOnRefreshEnabled();

    // 1. Append/roll: the retained cards stay on screen, only the tail is new; nothing skipped.
    if (appendMode && next.size() > session.displayedIds.size() && isPrefix(session.displayedIds, next)) {
        session.displayedIds = next;
        return;
    }
    // 2. Truncation: setChoices() keeps the cards it has and drops the excess tail (counter reset).
    if (next.size() <= session.displayedIds.size() && isPrefix(next, session.displayedIds)) {
        const QList<int> removed = session.displayedIds.mid(next.size());
        session.displayedIds = next;
        if (!removed.isEmpty()) this->App->db->recordChoiceSkipped(removed);
        return;
    }
    // 3. Replace (refresh, or a roll whose prefix changed): every card is rebuilt.
    const QSet<int> keep(next.cbegin(), next.cend());
    QList<int> dropped;
    for (int id : session.displayedIds) {
        if (!keep.contains(id)) dropped.append(id);
    }
    session.displayedIds = next;
    if (!dropped.isEmpty()) this->App->db->recordChoiceSkipped(dropped);
}

void MainWindow::finishChoiceDisplaySession(bool accepted, int pickedId) {
    ChoiceDisplaySession& session = this->choiceDisplaySession;
    if (!session.active) return;
    QList<int> skipped;
    if (accepted && pickedId >= 0) {
        for (int id : session.displayedIds) {
            if (id != pickedId) skipped.append(id);
        }
    } else {
        skipped = session.displayedIds;
    }
    if (!skipped.isEmpty()) this->App->db->recordChoiceSkipped(skipped);
    session = ChoiceDisplaySession();
}

std::optional<NextVideoChoice> MainWindow::buildChoiceFromPath(const QString& path, bool reset_progress) const {
    const QPersistentModelIndex src = this->modelIndexByPath(path);
    if (!src.isValid()) return std::nullopt;
    const int row = src.row();
    NextVideoChoice choice;
    choice.id = src.sibling(row, ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
    choice.path = src.sibling(row, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    choice.name = src.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
    choice.author = src.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
    choice.tags = src.sibling(row, ListColumns["TAGS_COLUMN"]).data(Qt::DisplayRole).toString();
    choice.type = src.sibling(row, ListColumns["TYPE_COLUMN"]).data(Qt::DisplayRole).toString();
    const QVariant lastWatchedData = src.sibling(row, ListColumns["LAST_WATCHED_COLUMN"]).data(Qt::DisplayRole);
    if (lastWatchedData.type() == QVariant::DateTime) {
        const QDateTime dt = lastWatchedData.toDateTime();
        if (dt.isValid()) {
            const QDateTime now = QDateTime::currentDateTime();
            const qint64 secondsDiff = dt.secsTo(now);
            choice.lastWatched = utils::formatTimeAgo(secondsDiff);
        }
    }
    if (choice.lastWatched.isEmpty()) {
        choice.lastWatched = lastWatchedData.toString();
    }
    choice.views = src.sibling(row, ListColumns["VIEWS_COLUMN"]).data(Qt::DisplayRole).toInt();
    choice.rating = src.sibling(row, ListColumns["RATING_COLUMN"]).data(CustomRoles::rating).toDouble();
    choice.bpm = src.sibling(row, ListColumns["BPM_COLUMN"]).data(CustomRoles::bpm).toDouble();
    choice.resetProgress = reset_progress;
    return choice;
}

std::optional<NextVideoChoice> MainWindow::buildSequentialCandidate(const QPersistentModelIndex& current_source_index) const {
    if (!this->videosModel) return std::nullopt;
    int nextRow = this->nextSequentialRow(current_source_index);
    if (nextRow < 0) return std::nullopt;

    const QPersistentModelIndex rowIdx(this->videosModel->index(nextRow, 0));
    const QString path = rowIdx.sibling(nextRow, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    return this->buildChoiceFromPath(path, true);
}

QList<NextVideoChoice> MainWindow::buildRandomCandidates(const NextVideoSettings& settings, int maxCount, bool reset_progress) const {
    QList<NextVideoChoice> choices;
    if (!this->videosModel || maxCount <= 0) {
        return choices;
    }

    QJsonObject json_settings = this->getRandomSettings(settings.random_mode, settings.ignore_filters_and_defaults,
        settings.vid_type_include, settings.vid_type_exclude);
    QString seed = this->App->config->get_bool("random_use_seed") ? this->App->config->get("random_seed") : "";
    const int refreshCounter = this->getNextChoiceRefreshCounter();
    if (!seed.isEmpty() && refreshCounter != 0 && !this->appendOnRefreshEnabled()) {
        seed = seed % QString::number(refreshCounter);
    }

    QList<VideoWeightedData> pool = this->App->db->getVideos(this->App->currentDB, json_settings);
    if (pool.isEmpty()) {
        return choices;
    }

    QMap<int, long double> probabilities;
    WeightedBiasSettings weighted_settings = this->getWeightedBiasSettings();
    if (!weighted_settings.weighted_random_enabled) {
        weighted_settings.bias_general = 0;
        weighted_settings.bias_staleness = 0;
    }
    probabilities = utils::calculateProbabilities(pool, weighted_settings.bias_views, weighted_settings.bias_rating,
        weighted_settings.bias_tags, weighted_settings.bias_bpm, weighted_settings.bias_general, weighted_settings.bias_staleness,
        weighted_settings.no_views_weight, weighted_settings.no_rating_weight,
        weighted_settings.no_tags_weight, weighted_settings.staleness_skip_weight);

    QRandomGenerator generator;
    if (seed.isEmpty()) {
        generator.seed(QRandomGenerator::global()->generate());
    }
    else {
        generator.seed(utils::stringToSeed(this->saltSeed(seed)));
    }

    const int picks = std::max(1, maxCount);
    QList<VideoWeightedData> remaining = pool;
    for (int i = 0; i < picks && !remaining.isEmpty(); ++i) {
        const QString selected_path = utils::weightedRandomChoice(remaining, generator, weighted_settings.bias_views, weighted_settings.bias_rating,
            weighted_settings.bias_tags, weighted_settings.bias_bpm, weighted_settings.bias_general, weighted_settings.bias_staleness,
            weighted_settings.no_views_weight, weighted_settings.no_rating_weight, weighted_settings.no_tags_weight,
            weighted_settings.staleness_skip_weight);
        if (selected_path.isEmpty()) break;

        auto choice = this->buildChoiceFromPath(selected_path, reset_progress);
        auto it = std::find_if(remaining.begin(), remaining.end(), [&](const VideoWeightedData& video) {
            return video.path == selected_path;
        });
        if (it != remaining.end()) {
            remaining.erase(it);
        }
        if (choice.has_value()) {
            if (probabilities.contains(choice->id)) {
                choice->probability = static_cast<double>(probabilities.value(choice->id));
            }
            choices.append(choice.value());
        }
    }

    this->applyRarities(choices, settings, weighted_settings);

    return choices;
}

QList<NextVideoChoice> MainWindow::buildSeriesRandomCandidates(const QPersistentModelIndex& current_source_index, const NextVideoSettings& settings, int maxCount, bool& continuedSeries) const {
    QList<NextVideoChoice> choices;
    continuedSeries = false;
    if (!this->videosModel) return choices;

    QJsonObject json_settings = this->getRandomSettings(settings.random_mode, settings.ignore_filters_and_defaults,
        settings.vid_type_include, settings.vid_type_exclude);
    QString seed = this->App->config->get_bool("random_use_seed") ? this->App->config->get("random_seed") : "";
    const int refreshCounter = this->getNextChoiceRefreshCounter();
    if (!seed.isEmpty() && refreshCounter != 0 && !this->appendOnRefreshEnabled()) {
        seed = seed % QString::number(refreshCounter);
    }

    QString current_author;
    QString deterministic_path;

    QPersistentModelIndex currentSourceIdx = current_source_index;
    if (!currentSourceIdx.isValid()) {
        currentSourceIdx = this->modelIndexByPath(this->ui.currentVideo->path);
    }

    if (currentSourceIdx.isValid() && this->videosModel) {
        const int authorCol = ListColumns["AUTHOR_COLUMN"];
        const int pathCol = ListColumns["PATH_COLUMN"];

        const QPersistentModelIndex currentModelIdx(currentSourceIdx);
        const int currentRow = currentModelIdx.row();
        current_author = currentModelIdx.sibling(currentRow, authorCol).data(Qt::DisplayRole).toString();
        QString current_path = currentModelIdx.sibling(currentRow, pathCol).data(Qt::DisplayRole).toString();
        if (current_author.isEmpty()) current_author = current_path;

        QVector<int> author_source_rows = this->authorUnwatchedSourceRows(current_author);
        int currentSourceRow = currentSourceIdx.row();
        int nextSourceRow = this->nextAuthorRow(author_source_rows, currentSourceRow);

        if (nextSourceRow >= 0) {
            const QPersistentModelIndex rowIdx(this->videosModel->index(nextSourceRow, 0));
            deterministic_path = rowIdx.sibling(nextSourceRow, pathCol).data(Qt::DisplayRole).toString();
        }
    }

    if (!deterministic_path.isEmpty()) {
        continuedSeries = true;
        auto choice = this->buildChoiceFromPath(deterministic_path, true);
        if (choice.has_value()) {
            choices.append(choice.value());
            // Deterministic series continuation is a guaranteed pick.
            // Set 100% so the "Chance: X%" label shows even when rarity is off.
            // applyRarities below sets the rarity tier from the full-pool probability.
            choices.last().probability = 100.0;
        }
        // Compute rarity against the full category so the deterministic
        // choice also gets a rarity tier.
        WeightedBiasSettings detBias = this->getWeightedBiasSettings();
        if (!detBias.weighted_random_enabled) {
            detBias.bias_general = 0;
            detBias.bias_staleness = 0;
        }
        this->applyRarities(choices, settings, detBias);
        return choices;
    }

    QList<VideoWeightedData> all_videos = this->App->db->getVideos(this->App->currentDB, json_settings);
    QString exclude_author = currentSourceIdx.isValid() ? current_author : "";
    QMap<QString, AuthorVideoModelData> author_map = this->buildAuthorVideoMap(exclude_author, all_videos);

    WeightedBiasSettings weighted_settings = this->getWeightedBiasSettings();
    if (!weighted_settings.weighted_random_enabled) {
        weighted_settings.bias_general = 0;
        weighted_settings.bias_staleness = 0;
    }

    QList<VideoWeightedData> author_weighted_data = this->calculateAuthorWeights(author_map, weighted_settings.bias_staleness, weighted_settings.staleness_skip_weight);

    if (author_weighted_data.isEmpty()) {
        return choices;
    }

    QMap<int, long double> probabilities = utils::calculateProbabilities(author_weighted_data, weighted_settings.bias_views, weighted_settings.bias_rating,
        weighted_settings.bias_tags, weighted_settings.bias_bpm, weighted_settings.bias_general, weighted_settings.bias_staleness,
        weighted_settings.no_views_weight, weighted_settings.no_rating_weight,
        weighted_settings.no_tags_weight, weighted_settings.staleness_skip_weight);

    QRandomGenerator generator;
    if (seed.isEmpty()) generator.seed(QRandomGenerator::global()->generate());
    else generator.seed(utils::stringToSeed(this->saltSeed(seed)));

    const int picks = std::max(1, maxCount);
    QList<VideoWeightedData> remaining = author_weighted_data;
    for (int i = 0; i < picks && !remaining.isEmpty(); ++i) {
        QString selected_path = utils::weightedRandomChoice(remaining, generator,
            weighted_settings.bias_views, weighted_settings.bias_rating, weighted_settings.bias_tags, weighted_settings.bias_bpm,
            weighted_settings.bias_general, weighted_settings.bias_staleness,
            weighted_settings.no_views_weight, weighted_settings.no_rating_weight,
            weighted_settings.no_tags_weight, weighted_settings.staleness_skip_weight);

        if (selected_path.isEmpty()) break;

        auto choice = this->buildChoiceFromPath(selected_path, true);
        auto it = std::find_if(remaining.begin(), remaining.end(), [&](const VideoWeightedData& video) {
            return video.path == selected_path;
        });
        if (it != remaining.end()) {
            remaining.erase(it);
        }
        if (choice.has_value()) {
            if (probabilities.contains(choice->id)) {
                choice->probability = static_cast<double>(probabilities.value(choice->id));
            }
            choices.append(choice.value());
        }
    }

    this->applyRarities(choices, settings, weighted_settings);

    return choices;
}

void MainWindow::applyRarities(QList<NextVideoChoice>& choices,
                               const NextVideoSettings& settings,
                               const WeightedBiasSettings& bias) const
{
    if (!this->App->config->get_bool("rarity_enabled")) return;
    if (choices.isEmpty()) return;

    QJsonObject fullPoolSettings = this->getRandomSettings(settings.random_mode, true,
        settings.vid_type_include, settings.vid_type_exclude);
    QList<VideoWeightedData> fullPool = this->App->db->getVideos(this->App->currentDB, fullPoolSettings);
    if (fullPool.isEmpty()) return;

    QMap<int, long double> fullProbabilities = utils::calculateProbabilities(fullPool,
        bias.bias_views, bias.bias_rating,
        bias.bias_tags, bias.bias_bpm,
        bias.bias_general, bias.bias_staleness,
        bias.no_views_weight, bias.no_rating_weight,
        bias.no_tags_weight, bias.staleness_skip_weight);
    utils::computeRarities(choices, fullProbabilities,
        this->App->config->get("rarity_ssr_pct").toInt(),
        this->App->config->get("rarity_sr_pct").toInt(),
        this->App->config->get("rarity_r_pct").toInt());
}

bool MainWindow::applyNextChoice(const std::optional<NextVideoChoice>& choice) {
    if (choice.has_value() && !choice->path.isEmpty()) {
    if (this->getNextChoiceRefreshCounter() != 0) {
        this->setNextChoiceRefreshCounter(0);
    }
    if (this->getNextChoiceRollCounter() != 0) {
        this->setNextChoiceRollCounter(0);
    }
        const NextVideoChoice& data = choice.value();
        this->setCurrentVideo(data.id, data.path, data.name, data.author, data.tags, data.resetProgress);
        this->highlightCurrentItem();
        return true;
    }
    this->setCurrentVideo(-1, "", "", "", "");
    this->highlightCurrentItem();
    return false;
}

bool MainWindow::NextVideo(bool random, bool increment, bool update_watched_state, bool skipped, double actualWatchTimeDelta) {
    NextVideoModes::Mode mode = random ? NextVideoModes::Random : getNextVideoMode();
    return this->NextVideo(mode, increment, update_watched_state, skipped, actualWatchTimeDelta);
}

bool MainWindow::NextVideo(NextVideoModes::Mode mode, bool increment, bool update_watched_state, bool skipped, double actualWatchTimeDelta) {
    bool video_changed = false;
    const QString currentPath = this->ui.currentVideo->path;
    QPersistentModelIndex currentSrcIdx = this->modelIndexByPath(currentPath);
    const int pathCol = ListColumns["PATH_COLUMN"];
    const int watchedCol = ListColumns["WATCHED_COLUMN"];
    const int typeCol = ListColumns["TYPE_COLUMN"];
    int currentId = -1;
    if (currentSrcIdx.isValid()) {
        const QPersistentModelIndex currentModelIdx(currentSrcIdx);
        currentId = currentModelIdx.sibling(currentModelIdx.row(), pathCol).data(CustomRoles::id).toInt();
    }

    const bool multichoiceEnabled = this->App->config->get_bool("next_multichoice_enabled");
    const int requestedChoices = (mode == NextVideoModes::Random || mode == NextVideoModes::SeriesRandom) && multichoiceEnabled
        ? this->nextChoiceCountFromConfig()
        : 1;

    NextVideoSettings settings;
    bool hasSettings = false;
    QList<NextVideoChoice> candidates;
    bool continuedSeries = false;

    switch (mode) {
        case NextVideoModes::Sequential:
            {
                auto choice = this->buildSequentialCandidate(currentSrcIdx);
                if (choice.has_value()) {
                    candidates.append(choice.value());
                }
            }
            break;
        case NextVideoModes::Random:
            settings = this->getNextVideoSettings();
            hasSettings = true;
            candidates = this->buildRandomCandidates(settings, requestedChoices, true);
            break;
        case NextVideoModes::SeriesRandom:
            settings = this->getNextVideoSettings();
            hasSettings = true;
            candidates = this->buildSeriesRandomCandidates(currentSrcIdx, settings, requestedChoices, continuedSeries);
            break;
    }

    const bool offerChoiceDialog = multichoiceEnabled && candidates.size() > 1 &&
        (mode == NextVideoModes::Random || (mode == NextVideoModes::SeriesRandom && !continuedSeries));
        std::optional<NextVideoChoice> selectedChoice;
        if (offerChoiceDialog) {
            NextChoiceDialog dialog;
            const bool appendMode = this->appendOnRefreshEnabled();
            this->beginChoiceDisplaySession();
            if (!appendMode) {
                // setup() displays initialCandidates in refresh mode; in append mode it rebuilds from
                // buildCandidates() instead, so this list is never shown.
                this->noteChoiceCardsDisplayed(candidates);
            }

            dialog.setStarIcons(this->active, this->halfactive, this->inactive);
            dialog.setCounterLabel(this->ui.counterLabel);
            dialog.setAppendMode(appendMode);

            auto buildCandidates = [&](int count) -> QList<NextVideoChoice> {
                QList<NextVideoChoice> result;
                if (mode == NextVideoModes::Random) {
                    result = this->buildRandomCandidates(settings, count, true);
                } else if (mode == NextVideoModes::SeriesRandom) {
                    bool continuedSeries = false;
                    result = this->buildSeriesRandomCandidates(currentSrcIdx, settings, count, continuedSeries);
                }
                this->noteChoiceCardsDisplayed(result);
                return result;
            };

            dialog.setup(
                buildCandidates,
                requestedChoices,
                [this] { this->incrementCounterVar(-1); },
                [this] { return this->getNextChoiceRefreshCounter(); },
                [this](int v) { this->setNextChoiceRefreshCounter(v); },
                [this] { return this->getNextChoiceRollCounter(); },
                [this](int v) { this->setNextChoiceRollCounter(v); },
                candidates
            );

            this->connectReplayRequested(dialog, true);

            if (dialog.exec() == QDialog::Accepted) {
                selectedChoice = dialog.selectedChoice();
                this->finishChoiceDisplaySession(true, selectedChoice->id);
            }
            else {
                this->finishChoiceDisplaySession(false, -1);
                return false;
            }
        }
    else if (!candidates.isEmpty()) {
        selectedChoice = candidates.first();
    }

    this->App->db->db.transaction();
    if (mode == NextVideoModes::Random && hasSettings) {
        const bool specialWillBePicked = settings.next_video_is_sv && settings.sv_is_available && (this->App->currentDB == "MINUS" || (this->App->currentDB == "PLUS" && this->App->config->get_bool("sv_track_in_plus")));
        if (specialWillBePicked && selectedChoice.has_value()) {
            this->sv_count = 0;
            this->ui.counterLabel->setProgress(this->sv_count);
            this->App->db->setMainInfoValue("sv_count", "ALL", QString::number(this->sv_count));
        }
    }

    if (currentSrcIdx.isValid() && currentId >= 0) {
        this->App->db->setMainInfoValue("current", this->App->currentDB, "");
        QString watched = (update_watched_state)
            ? "Yes"
            : currentSrcIdx.sibling(currentSrcIdx.row(), watchedCol).data(Qt::DisplayRole).toString();
        if (increment)
            this->App->db->updateWatchedState(currentId, this->position, watched, true, true);
        else
            this->App->db->updateWatchedState(currentId, watched, false, false);
    }

    video_changed = this->applyNextChoice(selectedChoice);
    if (skipped && video_changed && currentSrcIdx.isValid() && currentId >= 0) {
        this->App->db->recordChoiceSkipped(QList<int>{ currentId });
    }
    this->App->db->db.commit();

    if (currentSrcIdx.isValid() && currentId >= 0) {
        const int currentRow = currentSrcIdx.row();
        QDateTime currenttime = QDateTime::currentDateTime();
        if (increment) {
            const QPersistentModelIndex viewsIdx = currentSrcIdx.sibling(currentRow, ListColumns["VIEWS_COLUMN"]);
            int v = viewsIdx.data(Qt::DisplayRole).toInt();
            this->videosModel->setData(viewsIdx, QString::number(v + 1), Qt::DisplayRole);
        }
        if (update_watched_state) {
            const QPersistentModelIndex watchedIdx = currentSrcIdx.sibling(currentRow, ListColumns["WATCHED_COLUMN"]);
            this->videosModel->setData(watchedIdx, QStringLiteral("Yes"), Qt::DisplayRole);
        }
        const QPersistentModelIndex lastWatchedIdx = currentSrcIdx.sibling(currentRow, ListColumns["LAST_WATCHED_COLUMN"]);
        this->videosModel->setData(lastWatchedIdx, currenttime, Qt::DisplayRole);
        this->refreshVisibility(this->old_search);

        this->App->db->db.transaction();
        const QString curType = currentSrcIdx.sibling(currentSrcIdx.row(), typeCol).data(Qt::DisplayRole).toString();
        bool playedSpecialType = this->applyPostWatchAdjustments(curType, currentId, increment, 0.0, false, skipped, actualWatchTimeDelta);
        this->updateSvCountersAfterPlayback(playedSpecialType, skipped);

        this->updateTotalListLabel();
        this->checktimeWatchedIncrement();
        this->updateWatchedProgressBar();
        this->App->db->db.commit();
    }
    return video_changed;
}

bool MainWindow::applyPostWatchAdjustments(const QString& videoType, int videoId, bool increment, double watchedProgressOverride, bool useOverrideProgress, bool skipped, double actualWatchTimeDelta, bool skipSvRecalc) {
    const bool isSpecialType = svTypes.contains(videoType);
    const bool treatSpecialAsPlus = this->App->config->get("sv_mode").compare(QStringLiteral("PLUS"), Qt::CaseInsensitive) == 0;

    double watchedProgress = watchedProgressOverride;
    if (!useOverrideProgress) {
        watchedProgress = this->App->db->getVideoProgress(videoId, "0").toDouble();
    }

    const double effectiveTimeDelta = this->counter_use_actual_watch_time
        ? actualWatchTimeDelta : watchedProgress;

    int counterDelta = 0;
    double timeWatchedDelta = 0.0;

    if(!skipped) {
        if (this->App->currentDB == "MINUS") {
            counterDelta = -1;
        }
        else if (this->App->currentDB == "PLUS" && increment) {
            timeWatchedDelta += effectiveTimeDelta;
        }
        if (isSpecialType && treatSpecialAsPlus && this->App->currentDB == "MINUS") {
            counterDelta = 0; // negate the base decrement
            if (increment) {
                timeWatchedDelta += effectiveTimeDelta;
            }
        }
	} else if (skipped && this->App->config->get_bool("skip_progress_enabled") == true) {
        if (this->App->currentDB == "MINUS") {
            counterDelta = -1; // negate the base decrement on skip
        }
	}

    if (isSpecialType && !skipSvRecalc) {
        if (this->App->currentDB != "PLUS" || this->App->config->get_bool("sv_track_in_plus")) {
            int val = this->calculate_sv_target();
            this->App->db->setMainInfoValue("sv_target_count", "ALL", QString::number(val));
            this->sv_target_count = val;
            this->ui.counterLabel->setMinMax(0, val);
        }
    }

    if (counterDelta != 0) {
        this->incrementCounterVar(counterDelta);
    }
    if (timeWatchedDelta != 0.0) {
        this->incrementtimeWatchedIncrement(timeWatchedDelta);
    }
    return isSpecialType;
}

void MainWindow::updateSvCountersAfterPlayback(bool playedSpecialType, bool skipped) {
    if (this->App->currentDB == "PLUS" && !this->App->config->get_bool("sv_track_in_plus")) {
        return;
    }
    if (playedSpecialType) {
        this->sv_count = 0;
    }
    else if (not skipped or (skipped && this->App->config->get_bool("skip_progress_enabled") == true)){
        this->sv_count++;
    }
    this->ui.counterLabel->setProgress(this->sv_count);
    this->App->db->setMainInfoValue("sv_count", "ALL", QString::number(this->sv_count));
}

int MainWindow::nextSequentialRow(const QPersistentModelIndex& current_source_index) const {
    if (!this->videosModel || !this->videosSortProxy) return -1;
    const int watchedCol = ListColumns["WATCHED_COLUMN"];

    auto isUnwatchedRow = [&](const QPersistentModelIndex& srcIdx) -> bool {
        if (!srcIdx.isValid()) return false;
        return srcIdx.sibling(srcIdx.row(), watchedCol).data(Qt::DisplayRole).toString() == "No";
    };

    const int proxyRowCount = this->videosSortProxy->rowCount();
    if (proxyRowCount == 0) return -1;

    int startProxyRow = -1;
    if (current_source_index.isValid()) {
        const QPersistentModelIndex proxyIdx(this->videosSortProxy->mapFromSource(current_source_index));
        if (proxyIdx.isValid()) {
            startProxyRow = proxyIdx.row();
        }
    }

    int proxyRow = (startProxyRow >= 0 ? (startProxyRow + 1) % proxyRowCount : 0);
    int visited = 0;
    while (proxyRow >= 0 && visited < proxyRowCount) {
        if (startProxyRow >= 0 && proxyRow == startProxyRow) {
            break; // wrapped around to the starting video without finding a candidate
        }
        const QPersistentModelIndex sortIdx(this->videosSortProxy->index(proxyRow, 0));
        const QPersistentModelIndex srcIdx = this->modelIndexFromSortIndex(sortIdx);
        if (isUnwatchedRow(srcIdx)) {
            return srcIdx.row();
        }
        proxyRow = (proxyRow + 1) % proxyRowCount;
        ++visited;
    }

    return -1;
}

bool MainWindow::setNextVideo(const QPersistentModelIndex& current_source_index) {
    auto choice = this->buildSequentialCandidate(current_source_index);
    return this->applyNextChoice(choice);
}


int MainWindow::calculate_sv_target() {
    if (this->App->currentDB == "MINUS") {
        int special = 0;
        int others = 0;
        if (this->videosModel) {
            for (int r = 0; r < this->videosModel->rowCount(); ++r) {
                const QPersistentModelIndex rowIdx(this->videosModel->index(r, 0));
                const QString watched = rowIdx.sibling(r, ListColumns["WATCHED_COLUMN"]).data(Qt::DisplayRole).toString();
                if (watched != "No") continue;
                const QString type = rowIdx.sibling(r, ListColumns["TYPE_COLUMN"]).data(Qt::DisplayRole).toString();
                if (svTypes.contains(type)) ++special; else ++others;
            }
        }
        if (special > 0) return floor((double)others / (double)special);
        return others;
    }
    else {
        return this->sv_target_count;
    }
}

bool MainWindow::setCurrentVideoByPathFromModel(QString path, bool reset_progress){
    const QPersistentModelIndex src = this->modelIndexByPath(path);
    if (!src.isValid()) return false;
    const QPersistentModelIndex modelIdx = src;
    const int row = modelIdx.row();
    int id = modelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
    QString name = modelIdx.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
    QString author = modelIdx.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
    QString tags = modelIdx.sibling(row, ListColumns["TAGS_COLUMN"]).data(Qt::DisplayRole).toString();
    QString p = modelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    this->setCurrentVideo(id, p, name, author, tags, true);
    return true;
}

bool MainWindow::seriesRandomVideo(const QPersistentModelIndex& current_source_index) {
    bool continuedSeries = false;
    NextVideoSettings settings = this->getNextVideoSettings();
    QList<NextVideoChoice> choices = this->buildSeriesRandomCandidates(current_source_index, settings, 1, continuedSeries);
    if (choices.isEmpty()) {
        this->setCurrentVideo(-1, "", "", "", "");
        this->highlightCurrentItem();
        return false;
    }
    return this->applyNextChoice(choices.first());
}

void MainWindow::insertDialogButton() {
    InsertDialog dialog = InsertDialog(this);
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        QStringList files = dialog.ui.pathText->text().split(" , ");
        QStringList new_files = QStringList();
        for (QString& file : QStringList(files)) {
            QFileInfo fi(file);
            if (fi.exists() && fi.isDir()) {
                files.removeAll(file);
                new_files += utils::getFilesQt(file , true);
            }
        }
        files += new_files;
        this->InsertVideoFiles(files,false);
    }
}

bool MainWindow::TagsDialogButton() {
    TagsDialog dialog = TagsDialog(this->App->db->db,this);
    dialog.model->database().transaction();
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        if (dialog.model->submitAll()) {
            dialog.model->database().commit();
            this->refreshVideosWidget(false, true);
            this->refreshCurrentVideo();
            return true;
        }
        else {
            dialog.model->database().rollback();
            if (qApp)
                qMainApp->showErrorMessage("Database error: " + dialog.model->lastError().text());
        }
    }
    else {
        dialog.model->revertAll();
        dialog.model->database().rollback();
    }
    return false;
}

void MainWindow::resetDB(QString directory) {
    if (qMainApp && qMainApp->logger) {
        qMainApp->logger->log(QStringLiteral("Resetting database for category %1 to %2").arg(this->getCategoryName(),directory), "Database", directory);
    }
    this->App->VW->clearData(true);
    this->App->db->resetDB(this->App->currentDB);
    if (this->videosModel) this->videosModel->clear();
    this->InsertVideoFiles(QStringList({ directory }));
    this->App->db->setMainInfoValue("sv_target_count", "ALL", QString::number(this->calculate_sv_target()));
    this->initListDetails();
    this->updateTotalListLabel();
    // The reset replaced the category's files; the bands must not keep the old pool's clips.
    if (this->mascotController)
        this->mascotController->refreshMedia();
}

void MainWindow::resetDBDialogButton(QWidget* parent) {
    ResetDBDialog dialog = ResetDBDialog(this->App->config->get("default_directory"), parent);
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        if (dialog.flag == "set") {
            this->resetDB(dialog.ui.pathText->text());
        }
        if (dialog.flag == "add") {
            this->InsertVideoFiles(QStringList({ dialog.ui.pathText->text() }));
        }
    }
}

bool MainWindow::loadDB(QString path, QWidget* parent) {
    QFileInfo file(path);
    qMainApp->logger->log(QStringLiteral("Loading Backup Database from \"%1\"").arg(path), "Database", path);
    QMessageBox *msg = new QMessageBox(parent);
    msg->setAttribute(Qt::WA_DeleteOnClose, true);
    msg->setWindowTitle("Load DB");
    int return_code = -1;
    try {
        if (file.exists() and file.isFile()) {
            if (this->App->VW->mainPlayer && watchhistory::isTrackedVideo(this->App->VW->mainPlayer)) {
                if (watchhistory::hasWatchToPersist(this->App->VW->mainPlayer)) {
                    watchhistory::flushPlayer(this->App->db, *this->App->VW->mainPlayer, this->App->VW->currentSessionId(), false, false);
                }
                this->App->VW->mainPlayer->activeWatchHistoryRowId = -1;
            }
            return_code = this->App->db->loadOrSaveDb(this->App->db->db, path.toStdString().c_str(), false);
            if (return_code == 0) {
                // Backups written before streak saves existed lack the table/keys.
                // A restore repairs no streak state here: loadDailyProgressState and
                // reconcileStreakSaves below are the launch sequence, so any load-only
                // fix-up would make a restore disagree with a plain startup.
                this->App->db->createTables();
                // restored DB has a different session_history — invalidate stale session ID.
                // A failed load leaves the current DB in use, so its session stays valid.
                this->App->VW->resetSession();
            }
            this->loadDailyProgressState(); // restore tracking state from the loaded DB before initListDetails triggers progress checks
            // A restored backup may carry no day log, and the streak is read from it.
            this->ensureStreakLog();
            this->reconcileStreakSaves();   // restore streak-save state from the loaded DB
            this->initListDetails();
            this->refreshVideosWidget(false, true);
            this->refreshHeadersVisibility();
            this->updateTotalListLabel();
            this->init_icons();
            this->filterSettings = FilterSettings(this->App->db->getFilterSettings(this->App->currentDB));
            // A restore replaces the category's files; the bands must not keep the old backup's clips.
            if (return_code == 0 && this->mascotController)
                this->mascotController->refreshMedia();
            if (this->App->VW->mainPlayer) {
                this->changePlayerVideo(this->App->VW->mainPlayer, this->ui.currentVideo->path, this->ui.currentVideo->id, this->position);
            }
            if (return_code == 0) {
                //msg->setIcon(QMessageBox::Information); // they trigger windows notifications sound, stupid
                msg->setText(QStringLiteral("<p align='center'>Load complete!<br>%1</p>").arg(file.fileName()));
            }
            else {
                //msg->setIcon(QMessageBox::Warning); // they trigger windows notifications sound, stupid
                msg->setText(QStringLiteral("<p align='center'>Load failed!<br>%1</p>").arg(file.fileName()));
            }
        }
        else {
            //msg->setIcon(QMessageBox::Warning); // they trigger windows notifications sound, stupid
            msg->setText(QStringLiteral("<p align='center'>Load failed! Backup file not found.<br>%1</p>").arg(file.fileName()));
        }
    }
    catch (...) {
        //msg->setIcon(QMessageBox::Warning); // they trigger windows notifications sound, stupid
        msg->setText(QStringLiteral("<p align='center'>Load failed!<br>%1</p>").arg(file.fileName()));
    }
    msg->show();
    return return_code == 0;
}

// A backup file is named after its creation time (see backupDB). A file whose name
// does not carry that timestamp cannot be ordered, so it is reported as invalid
// instead of silently comparing as "older than everything" and being deleted first.
static QDateTime backupDateTimeFromFileName(const QString& fileName) {
    return QDateTime::fromString(QFileInfo(fileName).baseName(), "yyyy-MM-dd hh mm ss");
}

bool MainWindow::loadDB(QWidget* parent)
{
    int return_code = -1;
    QDir bak_dir(DATABASE_BACKUPS_PATH);
    QStringList backups = bak_dir.entryList(QStringList() << "*.bak", QDir::Files);
    std::sort(backups.begin(), backups.end(), [](auto const& l, auto const& r) {
        const QDateTime left = backupDateTimeFromFileName(l);
        const QDateTime right = backupDateTimeFromFileName(r);
        // Keep unrecognised names listed, but sort them after the real backups.
        if (left.isValid() != right.isValid()) return left.isValid();
        return left > right;
    });
    loadBackupDialog loadDialog = loadBackupDialog(parent);
    loadDialog.ui.comboBox_backups->addItems(backups);
    if (not this->last_backup.isNull() and backups.contains(this->last_backup)) {
        loadDialog.ui.comboBox_backups->setCurrentText(this->last_backup);
        loadDialog.ui.checkBox_remember->setChecked(true);
    }
    if (loadDialog.exec() == QDialog::Accepted) {
        return_code = this->loadDB(QString(DATABASE_BACKUPS_PATH) + "/" + loadDialog.ui.comboBox_backups->currentText(), parent);
        if (loadDialog.ui.checkBox_remember->isChecked()) {
            this->last_backup = loadDialog.ui.comboBox_backups->currentText();
        }
    }
    if (not loadDialog.ui.checkBox_remember->isChecked()) {
        this->last_backup.clear();
    }
    return return_code == 0;
}

bool MainWindow::backupDB(QString path, QWidget* parent) {
    qMainApp->logger->log(QStringLiteral("Creating Backup Database to \"%1\"").arg(path), "Database", path);
    QMessageBox *msg = new QMessageBox(parent);
    msg->setAttribute(Qt::WA_DeleteOnClose, true);
    msg->setWindowTitle("Backup DB");
    int return_code = -1;
    try {
        return_code = this->App->db->loadOrSaveDb(this->App->db->db, path.toStdString().c_str(), true);
    }
    catch (...) {
    }
    if (return_code == 0) {
        //msg->setIcon(QMessageBox::Information); // they trigger windows notifications sound, stupid
        msg->setText(QStringLiteral("<p align='center'>Backup complete!<br>%1</p>").arg(QFileInfo(path).fileName()));
    }
    else {
        //msg->setIcon(QMessageBox::Warning); // they trigger windows notifications sound, stupid
        msg->setText(QStringLiteral("<p align='center'>Backup failed!<br>%1</p>").arg(QFileInfo(path).fileName()));
    }
    msg->show();
    return return_code == 0;
}

bool MainWindow::backupDB(QWidget* parent)
{
    QDir bak_dir(DATABASE_BACKUPS_PATH);
    QStringList backups = bak_dir.entryList(QStringList() << "*.bak", QDir::Files);
    // Only files named after a real backup timestamp take part in the rotation: a file
    // whose name cannot be parsed is never the "oldest" one, so it is left on disk.
    backups.erase(std::remove_if(backups.begin(), backups.end(), [](const QString& backup) {
        return not backupDateTimeFromFileName(backup).isValid();
    }), backups.end());
    std::sort(backups.begin(), backups.end(), [](auto const& l, auto const& r) {
        return backupDateTimeFromFileName(l) > backupDateTimeFromFileName(r);
    });
    while (backups.size() >= 15) {
        QString oldest_backup = backups.takeLast();
        QString oldest_backup_path = QString(DATABASE_BACKUPS_PATH) + "/" + oldest_backup;
        QFile file(oldest_backup_path);
        if (file.exists()) {
            file.remove();
        }
    }

    QDateTime date = QDateTime::currentDateTime();
    QString backup_time = date.toString("yyyy-MM-dd hh mm ss");
    QString new_backup_path = QString(DATABASE_BACKUPS_PATH) + "/" + backup_time + ".bak";
    return this->backupDB(new_backup_path, parent);
}

void MainWindow::resetWatchedDB(QWidget* parent) {
    FilterSettings settings = FilterSettings();
    settings.json.insert("watched", QJsonArray{ "All" });
    FilterDialog dialog = FilterDialog(this, settings.json, parent);
    dialog.setWindowTitle("Reset Watched Filter Dialog");
    QPushButton* b = dialog.ui.buttonBox->button(QDialogButtonBox::Cancel);
    if (b)
        b->setDefault(true);
    dialog.ui.ignore_defaults->setText("Set others watched state to \"Yes\"");
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        if(dialog.ui.ignore_defaults->isChecked())
            this->App->db->resetWatched(this->App->currentDB, -1, "Yes");
        this->App->db->resetWatched(this->App->currentDB,dialog.toJson());
        this->refreshVideosWidget(false,true);
        this->App->db->setMainInfoValue("sv_target_count", "ALL", QString::number(this->calculate_sv_target()));
        this->initListDetails();
    }
}

void MainWindow::cleanMissingFilesDialog(QWidget* parent) {
    auto allVideos = this->App->db->getVideosData(this->App->currentDB);
    MissingFilesDialog dialog(allVideos, parent ? parent : this);
    if (dialog.exec() == QDialog::Accepted) {
        if (dialog.hasChanged()) {
            this->refreshVideosWidget(false, true);
            this->App->db->setMainInfoValue("sv_target_count", "ALL", QString::number(this->calculate_sv_target()));
            this->initListDetails();
        }
    }
}

void MainWindow::handleMascotClickEvents(MascotSide mascot, int bandIndex, Qt::MouseButton button, Qt::KeyboardModifiers modifiers) {
    if (modifiers.testFlag(Qt::ControlModifier)) {
        switch (button)
        {
        case Qt::LeftButton:
            this->updateThemeHighlightColorFromMascot(mascot, bandIndex, true);
            break;
        case Qt::RightButton:
            this->updateThemeHighlightColorFromMascot(mascot, bandIndex, false);
            break;
        case Qt::MiddleButton:
            // The mirror pair is one clip per band, so both paths advance the pair, not half of it.
            if (modifiers.testFlag(Qt::ShiftModifier))
                this->mascotController->advanceStrip(mascot);
            else
                this->updateMascot(mascot, bandIndex);
            break;
        default:
            break;
        }
    }else if (this->App->debug_mode or modifiers.testFlag(Qt::ShiftModifier)) {
        if (button == Qt::LeftButton)
            this->mascotController->flipSide(mascot);
        else if (button == Qt::RightButton)
            this->flipMascots();
    }
}

void MainWindow::applyLegacyMascotEffects() {
    Config* config = this->App->config;
    if (!config)
        return;
    // The keys whose consumers do not read config live. The animation thread holds its cadence and
    // its dice as members, so a key alone reaches it only on the next start; the palette is rebuilt
    // only when the extraction switch actually flips, since resetPalette() discards a chosen theme.
    if (this->App->MascotsAnimation) {
        this->App->MascotsAnimation->frequency = config->get("mascots_frequency").toInt();
        this->App->MascotsAnimation->set_random_chance(
            config->get("mascots_random_chance").toDouble() / 100.0);
        this->App->MascotsAnimation->random_change = config->get_bool("mascots_random_change");
        if (config->get_bool("mascots_animated"))
            this->App->MascotsAnimation->start_running();
        else
            this->App->MascotsAnimation->stop_running();
    }
    this->applyMascotWidth(this->width(), config->get_double("mascots_width_percent"));
    const bool extractColours = config->get_bool("mascots_color_theme");
    if (extractColours != this->App->MascotsExtractColor) {
        this->App->MascotsExtractColor = extractColours;
        if (this->App->mascotPrefetcher)
            this->App->mascotPrefetcher->setExtractColors(extractColours);
        this->resetPalette();
    }
}

void MainWindow::applyLiveMascotRows() {
    this->applyLegacyMascotEffects();
    this->applyMascotSettings();
}

void MainWindow::applyMascotKey(const QString& key) {
    // One live change runs only the consumers that read that key: a whole-page apply costs four
    // palette rebuilds, two scrollbar re-polishes, a full list repaint, three re-presented panels
    // and every band's clip timer restarted.
    static const QSet<QString> veilKeys = {
        QStringLiteral("mascots_background_opacity"),
        QStringLiteral("mascots_columns_z"),
        QStringLiteral("mascots_background_list_alpha"),
        QStringLiteral("mascots_background_alternate_alpha"),
        QStringLiteral("mascots_background_scrollbar_alpha"),
    };
    static const QSet<QString> engineKeys = {
        QStringLiteral("mascots_frequency"),
        QStringLiteral("mascots_random_chance"),
        QStringLiteral("mascots_random_change"),
        QStringLiteral("mascots_animated"),
        QStringLiteral("mascots_color_theme"),
    };
    if (veilKeys.contains(key)) {
        // A veil key reaches the controller's scene as well as applyBackgroundVeil(), which owns
        // the rows', the strip's and the bars' alphas painted above it.
        this->applyBackgroundVeil();
        if (this->mascotController)
            this->mascotController->pushVeil();
        return;
    }
    if (key == QStringLiteral("mascots_width_percent")) {
        this->applyMascotWidth(this->width(), this->App->config->get_double(key));
        return;
    }
    if (key == QStringLiteral("mascots_image_cache_mb")
        || key == QStringLiteral("mascots_image_cache_max_items")) {
        this->App->updateMascotCacheLimits();
        return;
    }
    if (engineKeys.contains(key)) {
        this->applyLegacyMascotEffects();
        return;
    }
    // A panel or layer key: the columns' visibility, the controller's cached config and the layer's
    // state machine are one body and not separable, hence the catch-all.
    this->applyMascotSettings();
}

void MainWindow::applyMascotSettings() {
    Config* config = this->App->config;
    const bool columnsOn = config->get_bool("mascots");
    const bool backgroundOn = config->get_bool("mascots_background");
    if (columnsOn) {
        if (this->ui.mascotLeftHost->isHidden()) {
            // showMascots() starts the controller, which seeds both panels: updateMascots()
            // here would be a second swap.
            this->showMascots();
            if (config->get_bool("mascots_animated"))
                this->App->MascotsAnimation->start_running();
        }
    }
    else if (this->ui.mascotLeftHost->isVisible()) {
        this->hideMascots();
        this->App->MascotsAnimation->stop_running();
        // Only on this transition: applyMascotSettings() runs on every live control change, and
        // resetPalette() rebuilds the app palette from the theme, discarding a chosen theme or an
        // extracted highlight while a spin box is moved. Extraction can only have changed that
        // palette while the columns were visible.
        this->resetPalette();
    }
    // The columns off does not mean the layer off: when the layer is on and no controller runs,
    // start it as the startup path does -- hosts hidden, start() builds the layer itself.
    if (!columnsOn && backgroundOn && !this->mascotController->isRunning()) {
        this->ui.mascotLeftHost->hide();
        this->ui.mascotRightHost->hide();
        this->mascotController->start();
    }
    // The mascot keys the controller consumes (all-files-random, mirror, centred content, seed) are
    // read by it, so a changed key has to reach it unconditionally: with the panels hidden there is
    // nothing to re-layout, but the next start() would otherwise pick with stale values.
    this->mascotController->applyConfig();
    this->applyBackgroundVeil();
    this->App->updateMascotCacheLimits();
}

void MainWindow::applySettings(SettingsDialog* dialog) {
    Config* config = this->App->config;
    if (dialog->ui.volumeSpinBox->value() != dialog->oldVolume) {
        config->set("music_volume", QString::number(dialog->ui.volumeSpinBox->value()));
        if (this->App->musicPlayer)
            this->App->musicPlayer->setVolume(dialog->ui.volumeSpinBox->value());
        dialog->oldVolume = dialog->ui.volumeSpinBox->value();
    }
    if (dialog->ui.musicRandomStart->checkState() == Qt::CheckState::Checked)
        config->set("music_random_start", "True");
    else if (dialog->ui.musicRandomStart->checkState() == Qt::CheckState::Unchecked)
        config->set("music_random_start", "False");
    if (dialog->ui.musicLoopFirst->checkState() == Qt::CheckState::Checked)
        config->set("music_loop_first", "True");
    else if (dialog->ui.musicLoopFirst->checkState() == Qt::CheckState::Unchecked)
        config->set("music_loop_first", "False");
    if (dialog->ui.musicOnOff->checkState() == Qt::CheckState::Checked) {
        config->set("music_on", "True");
        if (this->App->musicPlayer == nullptr) {
            this->App->musicPlayer = new MusicPlayer(this->App);
            this->initMusic();
        }
    }
    else if (dialog->ui.musicOnOff->checkState() == Qt::CheckState::Unchecked) {
        config->set("music_on", "False");
        if (this->App->musicPlayer) {
            this->App->musicPlayer->stop();
            delete this->App->musicPlayer;
            this->App->musicPlayer = nullptr;
        }
    }
    if (dialog->ui.AnimatedIcons->checkState() == Qt::CheckState::Checked) {
        config->set("animated_icon_flag", "True");
        this->animatedIconEnabled = true;
        this->animatedIcon->showFirstIcon();
    }
    else if (dialog->ui.AnimatedIcons->checkState() == Qt::CheckState::Unchecked) {
        config->set("animated_icon_flag", "False");
        this->animatedIconEnabled = false;
        this->updateIconByWatchingState();
    }
    if (dialog->ui.showDefaultIconWhenIdle->checkState() == Qt::CheckState::Checked) {
        config->set("show_default_icon_when_idle", "True");
        this->updateIconByWatchingState();
    }
    else if (dialog->ui.showDefaultIconWhenIdle->checkState() == Qt::CheckState::Unchecked) {
        config->set("show_default_icon_when_idle", "False");
        this->updateIconByWatchingState();
    }
    if (dialog->ui.randomIcon->checkState() == Qt::CheckState::Checked) {
        config->set("random_icon", "True");
        if (this->animatedIcon != nullptr) {
            this->animatedIcon->random_icon = true;
            this->init_icons();
        }
    }
    else if (dialog->ui.randomIcon->checkState() == Qt::CheckState::Unchecked) {
        config->set("random_icon", "False");
        if (this->animatedIcon != nullptr) {
            this->animatedIcon->random_icon = false;
            this->init_icons();
        }
    }
    // The page's controls write their keys through one function, so Apply and the live path cannot
    // disagree about which key a control owns. That call applies too; the state machine runs once
    // more below, after the legacy keys, so the last apply sees all of them.
    dialog->syncMascotConfig();
    if (dialog->ui.mascotsOnOff->checkState() == Qt::CheckState::Checked) {
        config->set("mascots", "True");
    }
    else if (dialog->ui.mascotsOnOff->checkState() == Qt::CheckState::Unchecked) {
        config->set("mascots", "False");
    }
    if (dialog->ui.mascotsAllFilesRandom->checkState() == Qt::CheckState::Checked) {
        config->set("mascots_allfiles_random", "True");
    }
    else if (dialog->ui.mascotsAllFilesRandom->checkState() == Qt::CheckState::Unchecked) {
        config->set("mascots_allfiles_random", "False");
    }
    if (dialog->ui.mascotsMirror->checkState() == Qt::CheckState::Checked) {
        bool mascot_mirror_flag = config->get_bool("mascots_mirror");
        config->set("mascots_mirror", "True");
        if (!mascot_mirror_flag) {
            this->updateMascots();
        }
    }
    else if (dialog->ui.mascotsMirror->checkState() == Qt::CheckState::Unchecked) {
        bool mascot_mirror_flag = config->get_bool("mascots_mirror");
        config->set("mascots_mirror", "False");
        if (mascot_mirror_flag) {
            this->updateMascots();
        }
    }
    if (dialog->ui.mascotsAnimated->checkState() == Qt::CheckState::Checked) {
        bool mascot_anim_flag = config->get_bool("mascots_animated");
        config->set("mascots_animated", "True");
        if (!mascot_anim_flag) {
            this->App->MascotsAnimation->start_running();
        }
    }
    else if (dialog->ui.mascotsAnimated->checkState() == Qt::CheckState::Unchecked) {
        bool mascot_anim_flag = config->get_bool("mascots_animated");
        config->set("mascots_animated", "False");
        if (mascot_anim_flag) {
            this->App->MascotsAnimation->stop_running();
        }
    }
    if (dialog->ui.mascotsExtractColor->checkState() == Qt::CheckState::Checked) {
        this->App->MascotsExtractColor = true;
        config->set("mascots_color_theme", "True");
    }
    else if (dialog->ui.mascotsExtractColor->checkState() == Qt::CheckState::Unchecked) {
        this->App->MascotsExtractColor = false;
        config->set("mascots_color_theme", "False");
        this->resetPalette();
    }
    // The prefetcher reads no config, so the switch is pushed here too; an image already decoded
    // keeps the palette it was given, which is what the panel on screen draws from.
    if (this->App->mascotPrefetcher)
        this->App->mascotPrefetcher->setExtractColors(this->App->MascotsExtractColor);
    if (dialog->ui.mascotsCenterContent->checkState() == Qt::CheckState::Checked)
        config->set("mascots_center_content", "True");
    else if (dialog->ui.mascotsCenterContent->checkState() == Qt::CheckState::Unchecked)
        config->set("mascots_center_content", "False");
    if (this->ui.mascotLeftHost->isVisible()) {
        this->mascotController->updateLayout();
    }
    // `mascots_use_seed` is written before applyConfig(): the controller re-reads it inside
    // applySeedSource(), so a write after the call would only be seen by the next Apply.
    const bool oldMascotsUseSeed = config->get_bool("mascots_use_seed");
    const bool newMascotsUseSeed = dialog->ui.mascotsUseSeed->checkState() == Qt::CheckState::Checked;
    if (newMascotsUseSeed)
        config->set("mascots_use_seed", "True");
    else if (dialog->ui.mascotsUseSeed->checkState() == Qt::CheckState::Unchecked)
        config->set("mascots_use_seed", "False");
    this->applyMascotSettings();
    // This Apply becomes Cancel's restore baseline: without the rebase, Apply followed by Cancel
    // wrote the dialog-opening values straight back over what Apply had kept.
    dialog->rebaseMascotConfigSnapshot();
    if (oldMascotsUseSeed != newMascotsUseSeed) {
        if (this->ui.mascotLeftHost->isVisible()) {
            QTimer::singleShot(50, this, [this] {
                if (this->ui.mascotLeftHost->isVisible()) {
                    this->mascotController->applyConfig();
                    this->updateMascots();
                }
            });
        }
    }
    if (dialog->ui.videoAutoplay->checkState() == Qt::CheckState::Checked)
        config->set("video_autoplay", "True");
    else if (dialog->ui.videoAutoplay->checkState() == Qt::CheckState::Unchecked)
        config->set("video_autoplay", "False");
    if (dialog->ui.previewVolumeSpinBox->value() != dialog->oldPreviewVolume) {
        config->set("preview_volume", QString::number(dialog->ui.previewVolumeSpinBox->value()));
        dialog->oldPreviewVolume = dialog->ui.previewVolumeSpinBox->value();
    }
    if (dialog->ui.previewRandomStart->isChecked() != dialog->oldPreviewRandomStart) {
        config->set("preview_random_start", dialog->ui.previewRandomStart->isChecked() ? "True" : "False");
        dialog->oldPreviewRandomStart = dialog->ui.previewRandomStart->isChecked();
    }
    if (dialog->ui.previewRandomEachHover->isChecked() != dialog->oldPreviewRandomEachHover) {
        config->set("preview_random_each_hover", dialog->ui.previewRandomEachHover->isChecked() ? "True" : "False");
        dialog->oldPreviewRandomEachHover = dialog->ui.previewRandomEachHover->isChecked();
    }
    
    config->set("bpm_threads", QString::number(dialog->ui.bpmThreadsSpinBox->value()));
    
    QStringList selectedBpmTypes;
    QList<QCheckBox*> bpmCheckboxes = dialog->ui.bpmTypesWidget->findChildren<QCheckBox*>();
    for (QCheckBox* checkbox : bpmCheckboxes) {
        if (checkbox->isChecked()) {
            selectedBpmTypes.append(checkbox->property("type_name").toString());
        }
    }
    config->set("bpm_calculation_types", selectedBpmTypes.join(","));
    
    if (this->App->BpmManager) {
        this->App->BpmManager->setMaxThreadCount(dialog->ui.bpmThreadsSpinBox->value());
    }

    if (dialog->ui.previewAutoplayAllMute->isChecked() != dialog->oldPreviewAutoplayAllMute) {
        config->set("preview_autoplay_all_mute", dialog->ui.previewAutoplayAllMute->isChecked() ? "True" : "False");
        dialog->oldPreviewAutoplayAllMute = dialog->ui.previewAutoplayAllMute->isChecked();
    }
    if (dialog->ui.previewLazyLoading->isChecked() != dialog->oldPreviewLazyLoading) {
        config->set("preview_lazy_loading", dialog->ui.previewLazyLoading->isChecked() ? "True" : "False");
        dialog->oldPreviewLazyLoading = dialog->ui.previewLazyLoading->isChecked();
    }
    config->set("preview_seek_seconds", QString::number(dialog->ui.previewSeekSeconds->value()));
    double overlayScale = dialog->ui.previewOverlayScale->value();
    if (overlayScale != dialog->oldPreviewOverlayScale) {
        config->set("preview_overlay_scale", QString::number(overlayScale, 'f', 3));
        dialog->oldPreviewOverlayScale = overlayScale;
    }
    if (dialog->ui.previewOverlayPadX->value() != dialog->oldPreviewOverlayPadX) {
        config->set("preview_overlay_pad_x", QString::number(dialog->ui.previewOverlayPadX->value()));
        dialog->oldPreviewOverlayPadX = dialog->ui.previewOverlayPadX->value();
    }
    if (dialog->ui.previewOverlayPadY->value() != dialog->oldPreviewOverlayPadY) {
        config->set("preview_overlay_pad_y", QString::number(dialog->ui.previewOverlayPadY->value()));
        dialog->oldPreviewOverlayPadY = dialog->ui.previewOverlayPadY->value();
    }
    if (dialog->ui.previewOverlayMargin->value() != dialog->oldPreviewOverlayMargin) {
        config->set("preview_overlay_margin", QString::number(dialog->ui.previewOverlayMargin->value()));
        dialog->oldPreviewOverlayMargin = dialog->ui.previewOverlayMargin->value();
    }
    bool rememberPos = dialog->ui.previewRememberPosition->isChecked();
    if (rememberPos != dialog->oldPreviewRememberPosition) {
        config->set("preview_remember_position", rememberPos ? "True" : "False");
        dialog->oldPreviewRememberPosition = rememberPos;
    }
    bool seededRandom = dialog->ui.previewSeededRandom->isChecked();
    if (seededRandom != dialog->oldPreviewSeededRandom) {
        config->set("preview_seeded_random", seededRandom ? "True" : "False");
        dialog->oldPreviewSeededRandom = seededRandom;
    }
    if (dialog->ui.previewEnabled->isChecked() != dialog->oldPreviewNextChoicesEnabled) {
        config->set("preview_next_choices_enabled", dialog->ui.previewEnabled->isChecked() ? "True" : "False");
        dialog->oldPreviewNextChoicesEnabled = dialog->ui.previewEnabled->isChecked();
    }
    if (dialog->ui.previewMainEnabled->isChecked() != dialog->oldPreviewMainEnabled) {
        config->set("preview_main_enabled", dialog->ui.previewMainEnabled->isChecked() ? "True" : "False");
        dialog->oldPreviewMainEnabled = dialog->ui.previewMainEnabled->isChecked();
    }
    if (dialog->ui.previewMainHistoryCount->value() != dialog->oldPreviewMainHistoryCount) {
        config->set("preview_main_history_count", QString::number(dialog->ui.previewMainHistoryCount->value()));
        dialog->oldPreviewMainHistoryCount = dialog->ui.previewMainHistoryCount->value();
    }
    if (dialog->ui.previewPopupWidth->value() != dialog->oldPreviewPopupWidth) {
        config->set("preview_main_width", QString::number(dialog->ui.previewPopupWidth->value()));
        dialog->oldPreviewPopupWidth = dialog->ui.previewPopupWidth->value();
    }
    if (dialog->ui.previewPopupHeight->value() != dialog->oldPreviewPopupHeight) {
        config->set("preview_main_height", QString::number(dialog->ui.previewPopupHeight->value()));
        dialog->oldPreviewPopupHeight = dialog->ui.previewPopupHeight->value();
    }
    if (dialog->ui.autoContinue->checkState() == Qt::CheckState::Checked)
        config->set("auto_continue", "True");
    else if (dialog->ui.autoContinue->checkState() == Qt::CheckState::Unchecked)
        config->set("auto_continue", "False");
    config->set("auto_continue_delay", QString::number(dialog->ui.autoContinueDelay->value()));
    config->set("next_multichoice_enabled", dialog->ui.nextMultiChoiceEnabled->isChecked() ? "True" : "False");
    config->set("next_multichoice_count", QString::number(dialog->ui.nextMultiChoiceCount->value()));
    config->set("next_multichoice_append_on_refresh", dialog->ui.nextMultiChoiceAppendOnRefresh->isChecked() ? "True" : "False");
    config->set("next_volume_guard_enabled", dialog->nextVolumeGuardEnabled->isChecked() ? "True" : "False");
    config->set("next_volume_guard_threshold", QString::number(dialog->nextVolumeGuardThreshold->value()));
    config->set("next_volume_guard_target", QString::number(dialog->nextVolumeGuardTarget->value()));
    config->set("rarity_enabled", dialog->ui.rarityEnabled->isChecked() ? "True" : "False");
    // Enforce non-strict ascending: SSR ≤ SR ≤ R.
    // Equality is allowed — it merges adjacent tiers (the lower one becomes
    // unreachable, which is how you "disable" a single tier).
    int ssrPct = dialog->ui.raritySsrPct->value();
    int srPct  = std::max(dialog->ui.raritySrPct->value(), ssrPct);
    int rPct   = std::max(dialog->ui.rarityRPct->value(),  srPct);
    config->set("rarity_ssr_pct", QString::number(ssrPct));
    config->set("rarity_sr_pct", QString::number(srPct));
    config->set("rarity_r_pct",  QString::number(rPct));
    config->set("rarity_ssr_color", dialog->ui.raritySsrColorBtn->text());
    config->set("rarity_sr_color", dialog->ui.raritySrColorBtn->text());
    config->set("rarity_r_color", dialog->ui.rarityRColorBtn->text());
    config->set("search_timer_interval", QString::number(dialog->ui.searchTimerInterval->value()));
    config->set("notification_video_info_duration_ms", QString::number(dialog->notificationVideoInfoDurationSpinBox->value()));
    config->set("notification_video_info_enabled", dialog->notificationVideoInfoEnabled->isChecked() ? "True" : "False");
    config->set("notification_milestone_enabled",
        dialog->notificationMilestoneEnabled->isChecked() ? "True" : "False");
    config->set("notification_milestone_duration_ms",
        QString::number(dialog->notificationMilestoneDurationSpinBox->value()));
    config->set("notification_goal_met_enabled",
        dialog->notificationGoalMetEnabled->isChecked() ? "True" : "False");
    config->set("notification_goal_met_duration_ms",
        QString::number(dialog->notificationGoalMetDurationSpinBox->value()));
    config->set("daily_milestone_video_step",
        QString::number(dialog->milestoneVideoStepSpinBox->value()));
    config->set("daily_milestone_time_step_minutes",
        QString::number(dialog->milestoneTimeStepSpinBox->value()));
    config->set("notification_streak_at_risk_enabled",
        dialog->notificationStreakAtRiskEnabled->isChecked() ? "True" : "False");
    config->set("notification_streak_at_risk_duration_ms",
        QString::number(dialog->notificationStreakAtRiskDurationSpinBox->value()));
    config->set("streak_at_risk_min_days",
        QString::number(dialog->streakAtRiskMinDaysSpinBox->value()));
    config->set("streak_at_risk_cutoff_hour",
        QString::number(dialog->streakAtRiskCutoffHourSpinBox->value()));
    config->set("streak_at_risk_refire_minutes",
        QString::number(dialog->streakAtRiskRefireSpinBox->value()));
    config->set("streak_daily_time_target_minutes",
        QString::number(dialog->streakDailyTimeTargetSpinBox->value()));
    config->set("streak_save_enabled",
        dialog->streakSaveEnabled->isChecked() ? "True" : "False");
    config->set("streak_auto_save_enabled",
        dialog->streakAutoSaveEnabled->isChecked() ? "True" : "False");
    config->set("streak_auto_save_target_multiplier",
        QString::number(dialog->streakAutoSaveMultiplierSpinBox->value()));
    config->set("streak_auto_save_target_multiplier_increment",
        QString::number(dialog->streakAutoSaveMultiplierIncrementSpinBox->value()));
    config->set("streak_auto_save_max_consecutive",
        QString::number(dialog->streakAutoSaveMaxConsecutiveSpinBox->value()));
    config->set("streak_debt_carry_progress",
        dialog->streakDebtCarryProgressCheckBox->isChecked() ? "True" : "False");
    config->set("streak_freeze_enabled",
        dialog->streakFreezeEnabled->isChecked() ? "True" : "False");
    config->set("streak_freeze_base_price",
        QString::number(dialog->streakFreezeBasePriceSpinBox->value()));
    config->set("streak_freeze_price_increment",
        QString::number(dialog->streakFreezePriceIncrementSpinBox->value()));
    config->set("streak_freeze_max_stock",
        QString::number(dialog->streakFreezeMaxStockSpinBox->value()));
    config->set("streak_freeze_price_reset_days",
        QString::number(dialog->streakFreezePriceResetDaysSpinBox->value()));
    config->set("streak_freeze_consume_first",
        dialog->streakFreezeConsumeFirstCheckBox->isChecked() ? "True" : "False");
    config->set("notification_streak_saved_enabled",
        dialog->notificationStreakSavedEnabled->isChecked() ? "True" : "False");
    config->set("notification_streak_saved_duration_ms",
        QString::number(dialog->notificationStreakSavedDurationSpinBox->value()));
    config->set("streak_debt_refire_minutes",
        QString::number(dialog->streakDebtRefireSpinBox->value()));
    config->set("streak_debt_final_hour",
        QString::number(dialog->streakDebtFinalHourSpinBox->value()));
    config->set("notification_personal_best_enabled",
        dialog->notificationPersonalBestEnabled->isChecked() ? "True" : "False");
    config->set("notification_personal_best_duration_ms",
        QString::number(dialog->notificationPersonalBestDurationSpinBox->value()));
    config->set("pb_videos_step",
        QString::number(dialog->pbVideosStepSpinBox->value()));
    config->set("pb_time_step_minutes",
        QString::number(dialog->pbTimeStepSpinBox->value()));
    config->set("pb_videos_min_threshold",
        QString::number(dialog->pbVideosMinThresholdSpinBox->value()));
    config->set("pb_time_min_threshold_minutes",
        QString::number(dialog->pbTimeMinThresholdSpinBox->value()));
    config->set("notification_bg_opacity",
        QString::number(dialog->notificationBgOpacitySpinBox->value(), 'f', 2));
    config->set("notification_content_opacity",
        QString::number(dialog->notificationContentOpacitySpinBox->value(), 'f', 2));
    config->set("notification_timerbar_opacity",
        QString::number(dialog->notificationTimerBarOpacitySpinBox->value(), 'f', 2));
    config->set("notification_counter_opacity",
        QString::number(dialog->notificationCounterOpacitySpinBox->value(), 'f', 2));
    config->set("notification_session_summary_enabled",
        dialog->notificationSessionSummaryEnabled->isChecked() ? "True" : "False");
    config->set("notification_session_summary_duration_ms",
        QString::number(dialog->notificationSessionSummaryDurationSpinBox->value()));
    config->set("notification_session_summary_min_session_seconds",
        QString::number(dialog->notificationSessionSummaryMinSessionSpinBox->value()));
    config->set("notification_session_summary_min_video_watch_seconds",
        QString::number(dialog->notificationSessionSummaryMinVideoWatchSpinBox->value()));
    int heatmapMonths = kHeatmapMonthOptions[dialog->ui.statsHeatmapMonthsCombo->currentIndex()];
    if (heatmapMonths != qBound(1, config->get("stats_heatmap_months").toInt(), 24))
        config->set("stats_heatmap_months", QString::number(heatmapMonths));
    config->set("daily_progress_check_interval_seconds",
        QString::number(dialog->ui.dailyProgressIntervalSpinBox->value()));
    this->startDailyProgressTimer();
    if (this->search_timer->isActive()) {
        this->search_timer->stop();
        this->search_timer->start(this->App->config->get("search_timer_interval").toInt());
    }
    
    if (dialog->ui.minusCatRadioBtn->isChecked())
        config->set("current_db", "MINUS");
    if (dialog->ui.plusCatRadioBtn->isChecked())
        config->set("current_db", "PLUS");
    if (dialog->ui.singleInstance->checkState() == Qt::CheckState::Checked) {
        if (this->App->instanceServer == nullptr) {
            this->App->startSingleInstanceServer(QString::fromStdString(utils::getAppId(VERSION_TEXT)));
        }
        config->set("single_instance", "True");
    }
    else if (dialog->ui.singleInstance->checkState() == Qt::CheckState::Unchecked) {
        if (this->App->instanceServer) {
            this->App->stopSingleInstanceServer();
        }
        config->set("single_instance", "False");
    }
    if (dialog->ui.numlockOnly->checkState() == Qt::CheckState::Checked) {
        this->App->numlock_only_on = true;
        config->set("numlock_only_on", "True");
    }
    else if (dialog->ui.numlockOnly->checkState() == Qt::CheckState::Unchecked) {
        this->App->numlock_only_on = false;
        config->set("numlock_only_on", "False");
    }
    if (dialog->ui.SVspinBox->value() != dialog->oldSVmax) {
        this->App->db->setMainInfoValue("sv_target_count", "ALL", QString::number(dialog->ui.SVspinBox->value()));
        this->sv_target_count = dialog->ui.SVspinBox->value();
        this->ui.counterLabel->setMinMax(0, this->sv_target_count);
        dialog->oldSVmax = dialog->ui.SVspinBox->value();
    }
    QString specialModeSelection = dialog->ui.specialSvModeCombo->currentText().toUpper();
    if (specialModeSelection != "PLUS")
        specialModeSelection = "MINUS";
	config->set("sv_mode", specialModeSelection);
	if (dialog->ui.svTrackInPlus->checkState() == Qt::CheckState::Checked)
		config->set("sv_track_in_plus", "True");
	else
		config->set("sv_track_in_plus", "False");
	if (dialog->ui.mascotsChanceSpinBox->value() != dialog->old_mascotsChanceSpinBox) {
        config->set("mascots_random_chance", QString::number(dialog->ui.mascotsChanceSpinBox->value()));
        this->App->MascotsAnimation->set_random_chance(dialog->ui.mascotsChanceSpinBox->value() / 100.0);
        dialog->old_mascotsChanceSpinBox = dialog->ui.mascotsChanceSpinBox->value();
    }
    if (dialog->ui.mascotsFreqSpinBox->value() != dialog->old_mascotsFreqSpinBox) {
        config->set("mascots_frequency", QString::number(dialog->ui.mascotsFreqSpinBox->value()));
        this->App->MascotsAnimation->frequency = dialog->ui.mascotsFreqSpinBox->value();
        dialog->old_mascotsFreqSpinBox = dialog->ui.mascotsFreqSpinBox->value();
    }
    if (dialog->ui.mascotsWidthSpinBox->value() != dialog->old_mascotsWidthSpinBox) {
        config->set("mascots_width_percent", QString::number(dialog->ui.mascotsWidthSpinBox->value()));
        this->applyMascotWidth(this->width(), dialog->ui.mascotsWidthSpinBox->value());
        dialog->old_mascotsWidthSpinBox = dialog->ui.mascotsWidthSpinBox->value();
    }
    if (dialog->ui.mascotsRandomChange->checkState() == Qt::CheckState::Checked) {
        config->set("mascots_random_change", "True");
        this->App->MascotsAnimation->random_change = true;
    }
    else if (dialog->ui.mascotsRandomChange->checkState() == Qt::CheckState::Unchecked) {
        config->set("mascots_random_change", "False");
        this->App->MascotsAnimation->random_change = false;
    }
    if (dialog->ui.soundEffectsOnOff->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_on", "True");
        if(!this->App->soundPlayer->running)
            this->App->soundPlayer->loadSoundEffects();
        this->App->soundPlayer->start();
    }
    else if (dialog->ui.soundEffectsOnOff->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_on", "False");
        this->App->soundPlayer->stop();
    }
    config->set("sound_effects_volume", QString::number(dialog->ui.soundEffectsVolume->value()));
    this->App->soundPlayer->setVolume(dialog->ui.soundEffectsVolume->value());
    if (dialog->ui.specialSoundEffectsOnOff->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_special_on", "True");
    }
    else if (dialog->ui.specialSoundEffectsOnOff->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_special_on", "False");
        this->special_effects_player->stop();
    }
    config->set("sound_effects_special_volume", QString::number(dialog->ui.specialSoundEffectsVolume->value()));
    if(this->special_effects_player and this->special_effects_player->audioOutput()){
        this->special_effects_player->audioOutput()->setVolume(utils::volume_convert(dialog->ui.specialSoundEffectsVolume->value()));
    }
    if (dialog->ui.soundEffectsExit->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_exit", "True");
    }
    else if (dialog->ui.soundEffectsExit->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_exit", "False");
    }
    if (dialog->ui.soundEffectsStart->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_start", "True");
    }
    else if (dialog->ui.soundEffectsStart->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_start", "False");
    }
    if (dialog->ui.soundEffectsClicks->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_clicks", "True");
        this->App->installEventFilter(this->App->genEventFilter);
    }
    else if (dialog->ui.soundEffectsClicks->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_clicks", "False");
        this->App->removeEventFilter(this->App->genEventFilter);

    }
    if (dialog->ui.soundEffectsPlay->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_playpause", "True");
        this->App->soundPlayer->effects_playpause = true;
    }
    else if (dialog->ui.soundEffectsPlay->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_playpause", "False");
        this->App->soundPlayer->effects_playpause = false;
    }
    config->set("sound_effects_chance_playpause", QString::number(dialog->ui.soundEffectsChance->value()));
    this->App->soundPlayer->effect_chance = dialog->ui.soundEffectsChance->value() / 100.0;
    if (dialog->ui.soundEffectsChainPlay->checkState() == Qt::CheckState::Checked) {
        config->set("sound_effects_chain_playpause", "True");
        this->App->soundPlayer->effects_chain_playpause = true;
    }
    else if (dialog->ui.soundEffectsChainPlay->checkState() == Qt::CheckState::Unchecked) {
        config->set("sound_effects_chain_playpause", "False");
        this->App->soundPlayer->effects_chain_playpause = false;
    }
    config->set("sound_effects_chain_chance", QString::number(dialog->ui.soundEffectsChainChance->value()));
    this->App->soundPlayer->effect_chain_chance = dialog->ui.soundEffectsChainChance->value() / 100.0;

    config->set("random_seed", dialog->ui.seedLineEdit->text());
    if (dialog->ui.seedCheckBox->checkState() == Qt::CheckState::Checked) {
        config->set("random_use_seed", "True");
    }
    else if (dialog->ui.seedCheckBox->checkState() == Qt::CheckState::Unchecked) {
        config->set("random_use_seed", "False");
    }

    //MINUS Weighted settings
    if (dialog->ui.weightedRandMinusGroupBox->isChecked()) {
        config->set("weighted_random_minus", "True");
    }
    else {
        config->set("weighted_random_minus", "False");
    }
    config->set("random_general_bias_minus", QString::number(dialog->ui.generalBiasMinusSpinBox->value()));
    config->set("random_views_bias_minus", QString::number(dialog->ui.viewsBiasMinusSpinBox->value()));
    config->set("random_rating_bias_minus", QString::number(dialog->ui.ratingBiasMinusSpinBox->value()));
    config->set("random_tags_bias_minus", QString::number(dialog->ui.tagsBiasMinusSpinBox->value()));
    config->set("random_bpm_bias_minus", QString::number(dialog->ui.bpmBiasMinusSpinBox->value()));
    config->set("random_staleness_bias_minus", QString::number(dialog->ui.stalenessBiasMinusSpinBox->value()));
    config->set("random_staleness_skip_weight_minus", QString::number(dialog->ui.stalenessSkipMinusSpinBox->value()));
    config->set("random_no_views_weight_minus", QString::number(dialog->ui.noViewsMinusSpinBox->value()));
    config->set("random_no_ratings_weight_minus", QString::number(dialog->ui.noRatingMinusSpinBox->value()));
    config->set("random_no_tags_weight_minus", QString::number(dialog->ui.noTagsMinusSpinBox->value()));

    //PLUS Weighted settings
    if (dialog->ui.weightedRandPlusGroupBox->isChecked()) {
        config->set("weighted_random_plus", "True");
    }
    else {
        config->set("weighted_random_plus", "False");
    }
    config->set("random_general_bias_plus", QString::number(dialog->ui.generalBiasPlusSpinBox->value()));
    config->set("random_views_bias_plus", QString::number(dialog->ui.viewsBiasPlusSpinBox->value()));
    config->set("random_rating_bias_plus", QString::number(dialog->ui.ratingBiasPlusSpinBox->value()));
    config->set("random_tags_bias_plus", QString::number(dialog->ui.tagsBiasPlusSpinBox->value()));
    config->set("random_bpm_bias_plus", QString::number(dialog->ui.bpmBiasPlusSpinBox->value()));
    config->set("random_staleness_bias_plus", QString::number(dialog->ui.stalenessBiasPlusSpinBox->value()));
    config->set("random_staleness_skip_weight_plus", QString::number(dialog->ui.stalenessSkipPlusSpinBox->value()));
    config->set("random_no_views_weight_plus", QString::number(dialog->ui.noViewsPlusSpinBox->value()));
    config->set("random_no_ratings_weight_plus", QString::number(dialog->ui.noRatingPlusSpinBox->value()));
    config->set("random_no_tags_weight_plus", QString::number(dialog->ui.noTagsPlusSpinBox->value()));

    int new_time_watched_limit = (dialog->ui.MinutesSpinBox->value() * 60) + dialog->ui.SecondsSpinBox->value();
    if (this->time_watched_limit != new_time_watched_limit) {
        this->time_watched_limit = new_time_watched_limit;
        this->ui.watchedTimePB->setMaximum(this->time_watched_limit);
        config->set("time_watched_limit", QString::number(new_time_watched_limit));
        this->App->db->db.transaction();
        this->checktimeWatchedIncrement();
        this->updateWatchedProgressBar();
        this->App->db->db.commit();
    }
    if (dialog->ui.aicon_fps_modifier_spinBox->value() != dialog->old_aicon_fps_modifier) {
        config->set("animated_icon_fps_modifier", QString::number(dialog->ui.aicon_fps_modifier_spinBox->value()));
        this->animatedIcon->fps_modifier = dialog->ui.aicon_fps_modifier_spinBox->value();
        dialog->old_aicon_fps_modifier = dialog->ui.aicon_fps_modifier_spinBox->value();
    }
    if (dialog->ui.debugMode->checkState() == Qt::CheckState::Checked) {
        this->setDebugMode(true);
    }
    else {
        this->setDebugMode(false);
    }
    if (dialog->ui.skipAllowedProgress->checkState() == Qt::CheckState::Checked)
        config->set("skip_progress_enabled", "True");
    else
        config->set("skip_progress_enabled", "False");
    if (dialog->ui.counterUseActualWatchTime->checkState() == Qt::CheckState::Checked)
        config->set("counter_use_actual_watch_time", "True");
    else
        config->set("counter_use_actual_watch_time", "False");
    this->counter_use_actual_watch_time = config->get_bool("counter_use_actual_watch_time");
    config->set("session_save_interval_seconds", QString::number(dialog->ui.sessionSaveIntervalSpinBox->value()));
    config->set("daily_video_goal", QString::number(dialog->ui.dailyVideoGoalSpinBox->value()));
    config->set("daily_time_goal_minutes", QString::number(dialog->ui.dailyTimeGoalSpinBox->value()));
    config->set("goal_reached_counter_enabled",
        dialog->goalReachedCounterEnabled->isChecked() ? "True" : "False");
    config->set("goal_reached_counter_amount",
        QString::number(dialog->goalReachedCounterAmountSpinBox->value()));
    if (dialog->ui.emptyPlayerTracking->checkState() == Qt::CheckState::Checked)
        config->set("empty_player_tracking", "True");
    else
        config->set("empty_player_tracking", "False");
    bool tooltipsChanged = false;
    bool tooltipsEnabled = dialog->ui.tooltipsEnabled->isChecked();
    if (tooltipsEnabled != dialog->oldTooltipsEnabled) {
        config->set("tooltips_enabled", tooltipsEnabled ? "True" : "False");
        dialog->oldTooltipsEnabled = tooltipsEnabled;
        tooltipsChanged = true;
    }
    int tooltipDelay = dialog->ui.tooltipDelaySpinBox->value();
    if (tooltipDelay != dialog->oldTooltipDelayMs) {
        config->set("tooltip_delay_ms", QString::number(tooltipDelay));
        dialog->oldTooltipDelayMs = tooltipDelay;
        tooltipsChanged = true;
    }
    if (tooltipsChanged)
        qMainApp->tooltipFilter->reloadConfig();
    // These need to be at the bottom
    config->save_config();

    // Re-evaluate streak saves with the new settings. The watermark is already current,
    // so this cannot backfill past days; it only picks up newly enabled saves.
    this->streakReconcileDate = QDate();
    this->reconcileStreakSaves();
}

void MainWindow::setDebugMode(bool debug) {
    if (debug == true) {
        this->setIsWatching(true);
        this->updateIconByWatchingState();
        QPushButton* btn1 = this->ui.MenuButtons->findChild<QPushButton*>("resetIconBtn");
        if (!btn1) {
            QPushButton* btn1 = new QPushButton(this->ui.MenuButtons);
            btn1->setObjectName("resetIconBtn");
            btn1->setText("Reset Icon");
            connect(btn1, &QPushButton::clicked, this, [this] {this->animatedIcon->setIcon(this->animatedIcon->currentIconPath, false); });
            this->ui.MenuButtons->layout()->addWidget(btn1);
        }
        QPushButton* btn2 = this->ui.MenuButtons->findChild<QPushButton*>("changeThemeBtn");
        if (!btn2) {
            customQPushButton* btn2 = new customQPushButton(this->ui.centralwidget);
            btn2->setObjectName("changeThemeBtn");
            btn2->setText("Theme");
            connect(btn2, &customQPushButton::clicked, this, [this] {
                QPalette p = this->App->palette();
                p.setColor(QPalette::Highlight, QColor(utils::randint(0, 255), utils::randint(0, 255), utils::randint(0, 255)));
                this->changePalette(p);
            });
            connect(btn2, &customQPushButton::rightClicked, this, [this] {
                QPalette p = this->App->style()->standardPalette();
                this->changePalette(p);
            });
            connect(btn2, &customQPushButton::middleClicked, this, [this] {
                QColorDialog d = QColorDialog();
                connect(&d, &QColorDialog::currentColorChanged, this, [this](const QColor& color) {
                    if (color.isValid()) {
                        QPalette p = this->App->palette();
                        p.setColor(QPalette::Highlight, color);
                        this->changePalette(p);
                    }
                });
                d.exec();
                if (d.currentColor().isValid()) {
                    QPalette p = this->App->palette();
                    p.setColor(QPalette::Highlight, d.currentColor());
                    this->changePalette(p);
                }
            });
            this->ui.MenuButtons->layout()->addWidget(btn2);
        }
    }
    else {
        QPushButton* btn1 = this->ui.MenuButtons->findChild<QPushButton*>("resetIconBtn");
        if (btn1)
            btn1->deleteLater();
        QPushButton* btn2 = this->ui.MenuButtons->findChild<QPushButton*>("changeThemeBtn");
        if (btn2)
            btn2->deleteLater();
    }
    this->App->debug_mode = debug;
}

void MainWindow::settingsDialogButton()
{
    SettingsDialog dialog = SettingsDialog(this);
    connect(dialog.ui.buttonBox->button(QDialogButtonBox::Apply), &QPushButton::clicked, this, [this, &dialog] {
        this->applySettings(&dialog); dialog.ui.buttonBox->button(QDialogButtonBox::Apply)->setEnabled(false); 
        dialog.oldVolume = dialog.ui.volumeSpinBox->value();
        dialog.old_mascotsChanceSpinBox = dialog.ui.mascotsChanceSpinBox->value();
        dialog.old_mascotsFreqSpinBox = dialog.ui.mascotsFreqSpinBox->value();
        dialog.old_mascotsWidthSpinBox = dialog.ui.mascotsWidthSpinBox->value();
        dialog.old_aicon_fps_modifier = dialog.ui.aicon_fps_modifier_spinBox->value();
        dialog.oldTooltipsEnabled = dialog.ui.tooltipsEnabled->isChecked();
        dialog.oldTooltipDelayMs = dialog.ui.tooltipDelaySpinBox->value();
    });
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        this->applySettings(&dialog);
        this->updateVideoListRandomProbabilitiesIfVisible();
    }
    else if (value == QDialog::Rejected) {
        // Live apply wrote config, so Cancel writes it back from the snapshot; the `old_*` restores
        // below then push those values into the runtime objects the page never wrote.
        dialog.restoreMascotConfig();
        if (dialog.ui.volumeSpinBox->value() != dialog.oldVolume) {
            if (this->App->musicPlayer)
                this->App->musicPlayer->setVolume(dialog.oldVolume);
        }
        if (dialog.ui.mascotsChanceSpinBox->value() != dialog.old_mascotsChanceSpinBox) {
            this->App->MascotsAnimation->set_random_chance(dialog.old_mascotsChanceSpinBox);
        }
        if (dialog.ui.mascotsFreqSpinBox->value() != dialog.old_mascotsFreqSpinBox) {
            this->App->MascotsAnimation->frequency = dialog.old_mascotsFreqSpinBox;
        }
        if (dialog.ui.mascotsWidthSpinBox->value() != dialog.old_mascotsWidthSpinBox) {
            this->applyMascotWidth(this->width(), dialog.old_mascotsWidthSpinBox);
        }
        if (dialog.ui.aicon_fps_modifier_spinBox->value() != dialog.old_aicon_fps_modifier) {
            this->animatedIcon->fps_modifier = dialog.old_aicon_fps_modifier;
        }
    }
}

QString MainWindow::saltSeed(QString seed) const {
    QMutexLocker locker(&this->saltSeedMutex);
    if (this->saltSeedParts.isEmpty())
        return seed;
    return seed % this->saltSeedParts;
}

void MainWindow::updateSaltSeedCache() {
    QString parts = this->ui.currentVideo->path % this->ui.totalListLabel->text() % QString::number(this->App->db->getTotalViews(this->App->currentDB));
    QPersistentModelIndex srcIdx = this->modelIndexByPath(this->ui.currentVideo->path);
    if (srcIdx.isValid()) {
        const int row = srcIdx.row();
        const QString views = srcIdx.sibling(row, ListColumns["VIEWS_COLUMN"]).data(Qt::DisplayRole).toString();
        const QString rating = srcIdx.sibling(row, ListColumns["RATING_COLUMN"]).data(CustomRoles::rating).toString();
        parts = parts % views % rating;
    }
    QMutexLocker locker(&this->saltSeedMutex);
    this->saltSeedParts = parts;
}

WeightedBiasSettings MainWindow::getWeightedBiasSettings() const {
    WeightedBiasSettings settings;
    if (this->App->currentDB == "PLUS") {
        settings.weighted_random_enabled = this->App->config->get_bool("weighted_random_plus");
        settings.bias_general = this->App->config->get("random_general_bias_plus").toDouble();
        settings.bias_views = this->App->config->get("random_views_bias_plus").toDouble();
        settings.bias_rating = this->App->config->get("random_rating_bias_plus").toDouble();
        settings.bias_tags = this->App->config->get("random_tags_bias_plus").toDouble();
        settings.bias_bpm = this->App->config->get("random_bpm_bias_plus").toDouble();
        settings.bias_staleness = this->App->config->get("random_staleness_bias_plus").toDouble();
        settings.staleness_skip_weight = this->App->config->get("random_staleness_skip_weight_plus").toDouble();
        settings.no_views_weight = this->App->config->get("random_no_views_weight_plus").toDouble();
        settings.no_rating_weight = this->App->config->get("random_no_ratings_weight_plus").toDouble();
        settings.no_tags_weight = this->App->config->get("random_no_tags_weight_plus").toDouble();
    }
    else if (this->App->currentDB == "MINUS") {
        settings.weighted_random_enabled = this->App->config->get_bool("weighted_random_minus");
        settings.bias_general = this->App->config->get("random_general_bias_minus").toDouble();
        settings.bias_views = this->App->config->get("random_views_bias_minus").toDouble();
        settings.bias_rating = this->App->config->get("random_rating_bias_minus").toDouble();
        settings.bias_tags = this->App->config->get("random_tags_bias_minus").toDouble();
        settings.bias_bpm = this->App->config->get("random_bpm_bias_minus").toDouble();
        settings.bias_staleness = this->App->config->get("random_staleness_bias_minus").toDouble();
        settings.staleness_skip_weight = this->App->config->get("random_staleness_skip_weight_minus").toDouble();
        settings.no_views_weight = this->App->config->get("random_no_views_weight_minus").toDouble();
        settings.no_rating_weight = this->App->config->get("random_no_ratings_weight_minus").toDouble();
        settings.no_tags_weight = this->App->config->get("random_no_tags_weight_minus").toDouble();
    }
    return settings;
}

QString MainWindow::getRandomVideoPath(QString seed, WeightedBiasSettings weighted_settings, QJsonObject settings) {
    QList<VideoWeightedData> videos = this->App->db->getVideos(this->App->currentDB, settings);
    if (!videos.isEmpty()) {
        QRandomGenerator generator;
        if (seed.isEmpty()) {
            generator.seed(QRandomGenerator::global()->generate());
        }
        else {
            generator.seed(utils::stringToSeed(this->saltSeed(seed)));
        }
        if (not weighted_settings.weighted_random_enabled) {
            weighted_settings.bias_general = 0;
            weighted_settings.bias_staleness = 0;
        }
        return utils::weightedRandomChoice(videos, generator, weighted_settings.bias_views, weighted_settings.bias_rating, weighted_settings.bias_tags, weighted_settings.bias_bpm, weighted_settings.bias_general, weighted_settings.bias_staleness, weighted_settings.no_views_weight, weighted_settings.no_rating_weight, weighted_settings.no_tags_weight, weighted_settings.staleness_skip_weight);
    }
    return "";
}

QJsonObject MainWindow::getRandomSettings(RandomModes::Mode random_mode, bool ignore_filters_and_defaults, QStringList vid_type_include, QStringList vid_type_exclude) const {
    QJsonObject settings = FilterSettings().json; //default settings
    if (ignore_filters_and_defaults) {
        settings.insert("ignore_defaults", "True");
    }
    else if (random_mode == RandomModes::Filtered) {
        settings = QJsonObject(this->filterSettings.json); //filter settings
    }
    else if (random_mode == RandomModes::Normal) {
        //default behaviour for next when not filtered
        settings.insert("ignore_defaults", "False");
    }
    else if (random_mode == RandomModes::All) {
        settings.insert("ignore_defaults", "True");
    }
    else {
        //still default settings but we shouldnt be here
    }
    bool ignore_defaults = utils::text_to_bool(settings.value("ignore_defaults").toString().toStdString());
    if (not ignore_defaults) {
        settings.insert("watched", QJsonArray{ "No" });
        //these will not work as intented if you want to ignore default and use include/exclude from function call but its not used for now so whatever
        settings.insert("types_include", QJsonArray::fromStringList(vid_type_include));
        settings.insert("types_exclude", QJsonArray::fromStringList(vid_type_exclude));
    }
    return settings;
}

bool MainWindow::randomVideo(RandomModes::Mode random_mode, bool ignore_filters_and_defaults, QStringList vid_type_include, QStringList vid_type_exclude, bool reset_progress) {
    // Early exit if no videos
    if (!this->videosModel || this->videosModel->rowCount() == 0) {
        return false;
    }

    // Get random settings
    QJsonObject settings = this->getRandomSettings(random_mode, ignore_filters_and_defaults, vid_type_include, vid_type_exclude);
    QString seed = this->App->config->get_bool("random_use_seed") ? this->App->config->get("random_seed") : "";

    // Get random video path
    QString item_path = this->getRandomVideoPath(seed, this->getWeightedBiasSettings(), settings);

    // Early exit if no video selected
    if (item_path.isEmpty()) {
        this->setCurrentVideo(-1, "", "", "", "");
        this->highlightCurrentItem();
        return false;
    }

    // Set current video by path via model
    QPersistentModelIndex src = this->modelIndexByPath(item_path);
    if (!src.isValid()) {
        this->setCurrentVideo(-1, "", "", "", "");
        this->highlightCurrentItem();
        return false;
    }
    const QPersistentModelIndex srcModelIdx(src);
    const int row = srcModelIdx.row();
    int id = srcModelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
    QString name = srcModelIdx.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
    QString author = srcModelIdx.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
    QString tags = srcModelIdx.sibling(row, ListColumns["TAGS_COLUMN"]).data(Qt::DisplayRole).toString();
    QString path = srcModelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    this->setCurrentVideo(id, path, name, author, tags, reset_progress);
    this->highlightCurrentItem();
    return true;
}

void MainWindow::refreshCurrentVideo() {
    this->ui.currentVideo->setValues(this->App->db->getCurrentVideo(this->App->currentDB));
    // The DB current video is a pinnable mascot source and this path bypasses setCurrentVideo().
    if (this->mascotController)
        this->mascotController->onPinnedSourceChanged();
}

void MainWindow::syncCurrentVideoFromModel() {
    if (!this->videosModel || !this->ui.currentVideo)
        return;
    const QString currentPath = this->ui.currentVideo->path;
    if (currentPath.isEmpty())
        return;
    const QPersistentModelIndex src = this->modelIndexByPath(currentPath);
    if (!src.isValid()) {
        // Current path no longer exists in the model; fall back to DB snapshot.
        this->refreshCurrentVideo();
        return;
    }
    const QPersistentModelIndex srcModelIdx(src);
    const int row = srcModelIdx.row();
    const int id = srcModelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
    const QString path = srcModelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    const QString name = srcModelIdx.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
    const QString author = srcModelIdx.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
    const QString tags = srcModelIdx.sibling(row, ListColumns["TAGS_COLUMN"]).data(Qt::DisplayRole).toString();
    this->ui.currentVideo->setValues(id, path, name, author, tags);
    // The DB current video is a pinnable mascot source and this path bypasses setCurrentVideo().
    if (this->mascotController)
        this->mascotController->onPinnedSourceChanged();
}

void MainWindow::initListDetails() {
    this->App->db->db.transaction();
    this->refreshCurrentVideo();
    this->ui.counterLabel->setText(this->App->db->getMainInfoValue("counterVar", "ALL", "0"));
    this->sv_count = this->App->db->getMainInfoValue("sv_count","ALL", "0").toInt();
    this->sv_target_count = this->App->db->getMainInfoValue("sv_target_count", "ALL", "0").toInt();
    this->ui.counterLabel->setMinMax(0, this->sv_target_count);
    this->ui.counterLabel->setProgress(this->sv_count);
    this->checktimeWatchedIncrement();
    this->updateWatchedProgressBar();
    this->updateProgressBar(this->App->db->getVideoProgress(this->ui.currentVideo->id,"0"), utils::getVideoDuration(this->ui.currentVideo->path));
    this->App->db->db.commit();
}

void MainWindow::updateWatchedProgressBar() {
    int value = round(this->App->db->getMainInfoValue("timeWatchedIncrement", "ALL", "0").toDouble());
    this->ui.watchedTimePB->setValue(value);
    int minutes = value / 60;
    int seconds = value % 60;
    //minutes = minutes % 60;
    int minutes_limit = this->time_watched_limit / 60;
    int seconds_limit = this->time_watched_limit % 60;
    //minutes_limit = minutes_limit % 60;
    this->ui.watchedTimePB->setFormat(QString::fromStdString(std::format("{:02d}:{:02d} / {:02d}:{:02d}",minutes,seconds, minutes_limit, seconds_limit)));
}

void MainWindow::updateProgressBar(double position, double duration) {
    if (position >= 0 && this->position != position)
        this->position = position;
    if (duration >= 0 && this->duration != duration)
        this->duration = duration;

    int percent = (this->duration == 0) ? 0 : (int)((this->position / this->duration) * 100);
    this->ui.progressBar->setValue(percent);
    if (this->App->taskbar != nullptr) {
        this->App->taskbar->setProgress(this->App->hwnd, static_cast<ULONGLONG>(percent) * 100, 10000);
    }
    const bool showHours = this->duration >= 3600 * 1000;
    this->ui.progressBar->setFormat(QStringLiteral("%1 / %2").arg(utils::formatSecondsQt(this->position,showHours), utils::formatSecondsQt(this->duration,showHours)));
}

void MainWindow::updateProgressBar(double position, double duration, QSharedPointer<BasePlayer> player, bool running)
{
    if (not player->change_in_progress and player->videoPath() == this->ui.currentVideo->path) {
        this->updateProgressBar(position, duration);
    }
}

void MainWindow::showEndOfVideoDialog(bool ignore_end_of_video, bool show_notification, QPointer<NotificationWidget> resumeNotification) {
    this->showEndOfVideoDialog(this->App->VW->mainPlayer, finishDialog::PlayerContext::MainPlayer,
        ignore_end_of_video, show_notification, resumeNotification);
}

void MainWindow::showEndOfVideoDialog(QSharedPointer<BasePlayer> player, finishDialog::PlayerContext context,
    bool ignore_end_of_video, bool show_notification, QPointer<NotificationWidget> resumeNotification) {
    if (player
        && !player->videoPath().isEmpty()
        && (ignore_end_of_video || player->end_of_video)
        && player->change_in_progress == false) {
        if (not this->finish_dialog) {
            this->finish_dialog = new finishDialog(this, player, context);
            this->finish_dialog->setAttribute(Qt::WA_DeleteOnClose);
            this->finish_dialog->setWindowFlag(Qt::WindowStaysOnTopHint, true);
            this->finish_dialog->setWindowState((this->finish_dialog->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
            // Show first: raising/activating before the native window exists
            // creates it at its unpositioned origin, which flashes the window
            // outline at the top-left before it moves into place.
            utils::cloak_until_first_paint(this->finish_dialog);
            this->finish_dialog->open();
            this->finish_dialog->raise();
            this->finish_dialog->activateWindow();
            connect(this->finish_dialog, &finishDialog::finished, this, [this, player, context, resumeNotification](int result) mutable {
                if (result == finishDialog::Accepted) {
                    // Next (MainPlayer) or End (WatchSelected/WatchExternal)
                    if (context == finishDialog::PlayerContext::MainPlayer) {
                        // Run the guard before touching player or database state so a
                        // cancellation leaves the finished video exactly as it is.
                        if (this->ensureSafeVolumeForSwitch(player)) {
                            player->change_in_progress = true;
                            if (player->position != -1) {
                                this->App->db->updateVideoProgress(player->video_id, player->position);
                            }
                            // Preserve the finish state so a Replay in the Next chooser
                            // can still credit this completed watch — the Next flow resets
                            // position to -1 and advances the checkpoint below.
                            player->replayEndPosition = player->position;
                            player->replayCheckpoint = player->lastCheckpointWatchedTime;
                            player->position = -1;
                            this->NextButtonClicked(player, true, this->getCheckedUpdateWatchedToggleButton(), false, true);
                            this->position = 0;
                            // changePlayerVideo already shows a new notification
                        }
                    } else {
                        // WatchSelected or WatchExternal — End button
                        // Finalize watch history with completed = true
                        double watched = player->videoWatchedTime();
                        double endActualDelta = watched - player->lastCheckpointWatchedTime;
                        player->lastCheckpointWatchedTime = watched;
                        if (watchhistory::hasWatchToPersist(player) && watchhistory::isTrackedVideo(player)) {
                            watchhistory::flushPlayer(this->App->db, *player, this->App->VW->currentSessionId(), true, true); // completed = true
                            player->activeWatchHistoryRowId = -1;
                        }
                        if (player->position != -1 && player->video_id >= 0) {
                            this->App->db->updateVideoProgress(player->video_id, player->position);
                        }

                        // Counter pipeline — counter deltas, time-watched, and
                        // SV-count increment apply to all contexts. SV-target
                        // recalculation and sv_count reset are MainPlayer-only
                        // (never reached from End, but the guards are
                        // self-documenting).
                        {
                            QPersistentModelIndex srcIdx = this->modelIndexByPath(player->videoPath());
                            QString currentType;
                            if (srcIdx.isValid()) {
                                currentType = srcIdx.sibling(srcIdx.row(), ListColumns["TYPE_COLUMN"]).data(Qt::DisplayRole).toString();
                            }
                            double actualDelta = this->counter_use_actual_watch_time ? endActualDelta : 0.0;
                            bool playedSpecialType = this->applyPostWatchAdjustments(currentType, player->video_id, true, player->position, true, false, actualDelta, true);
                            playedSpecialType = false; // allow sv_count++ but never sv_count=0
                            this->updateSvCountersAfterPlayback(playedSpecialType, false);
                            this->checktimeWatchedIncrement();
                            this->updateWatchedProgressBar();
                            if (srcIdx.isValid()) {
                                const int row = srcIdx.row();
                                const QPersistentModelIndex viewsIdx = srcIdx.sibling(row, ListColumns["VIEWS_COLUMN"]);
                                int views = viewsIdx.data(Qt::DisplayRole).toInt();
                                this->videosModel->setData(viewsIdx, QString::number(views + 1), Qt::DisplayRole);
                                const QPersistentModelIndex lastWatchedIdx = srcIdx.sibling(row, ListColumns["LAST_WATCHED_COLUMN"]);
                                this->videosModel->setData(lastWatchedIdx, QDateTime::currentDateTime(), Qt::DisplayRole);
                            }
                            if (player->video_id >= 0) {
                                this->App->db->incrementVideoViews(player->video_id, 1, true);
                            }
                        }

                        // Reset timing so the watcher loop doesn't create a duplicate entry
                        player->resetVideoTiming();
                        this->checkDailyProgress();

                        if (context == finishDialog::PlayerContext::WatchSelected) {
                            // Close the player window entirely.
                            // Clear video_path so checkpointPlayer and the player
                            // thread's end-of-video loop don't touch this player
                            // while we wait for the process to die.
                            player->setVideoPath(QString());
                            player->closePlayer();
                        } else {
                            // WatchExternal — unload the file, keep player open for reuse
                            player->unloadCurrentFile();
                            player->startProgress = 0;
                            player->video_id = -1;
                            player->setTrackedVideoPath(QString());
                            player->setVideoPath(QString());
                        }
                    }
                }
                else if (result == finishDialog::Replay) {
                    // Replay — work for all contexts
                    this->replayVideo(player, context);
                }
                else if (result == finishDialog::Skip) {
                    // Skip is only valid for MainPlayer
                    if (context == finishDialog::PlayerContext::MainPlayer) {
                        this->SkipVideo();
                    }
                }
                // Resume the original notification that was paused by the
                // right-click — after all result handling completes (which may
                // open sub-dialogs like NextChoiceDialog). Restart the timer
                // without repopulating, so content stays as originally shown.
                if (resumeNotification) {
                    resumeNotification->showNotification();
                }
                this->finish_dialog = nullptr;
            });
        }
    } else if (resumeNotification) {
        // Dialog couldn't open (e.g. change_in_progress is true, player closed,
        // or any future condition that blocks the dialog). Resume the notification
        // that was paused by the right-click handler so it doesn't stay stuck.
        // Use showNotification() rather than VideoInfoNotification() to avoid
        // repopulating with potentially stale/incorrect current-video data.
        resumeNotification->showNotification();
    }
}

void MainWindow::connectReplayRequested(NextChoiceDialog& dialog, bool finalize)
{
    connect(&dialog, &NextChoiceDialog::replayRequested, this, [this, finalize] {
        this->replayVideo(this->App->VW->mainPlayer, finishDialog::PlayerContext::MainPlayer, finalize);
    });
}

void MainWindow::replayVideo(QSharedPointer<BasePlayer> player, finishDialog::PlayerContext context, bool finalize)
{
	if (!finalize) {
		// Simple restart (Random chooser): the current video is still playing,
		// so replay just restarts it without the counter, time-watched and
		// view bookkeeping that a "finished watching" replay applies.
		if (player) {
			player->queue.push(std::make_shared<MpcDirectCommand>(CMD_SETPOSITION, "0"));
		} else if (this->ui.currentVideo && this->ui.currentVideo->id >= 0) {
			this->App->db->updateVideoProgress(this->ui.currentVideo->id, 0.0);
			// No player means the watcher has no position to push — refresh the
			// progress bar here so it reflects the reset immediately.
			this->updateProgressBar("0", utils::getVideoDuration(this->ui.currentVideo->path));
		}
		this->position = 0;
		return;
	}
	// The video to replay is the player's current video, or the currently
	// selected video when no player is open. Without a player there is no
	// immediate playback — the saved progress is reset instead so the video
	// starts from the beginning the next time it is opened.
	const QString replayPath = player ? player->videoPath() : this->ui.currentVideo->path;
	if (replayPath.isEmpty()) {
		return;
	}
	const int replayVideoId = player ? player->video_id : this->ui.currentVideo->id;
	// Replay — work for all contexts
	this->App->db->db.transaction();
	QPersistentModelIndex srcIdx = this->modelIndexByPath(replayPath);
	QString currentType;
	if (srcIdx.isValid()) {
		currentType = srcIdx.sibling(srcIdx.row(), ListColumns["TYPE_COLUMN"]).data(Qt::DisplayRole).toString();
	}
	double replayProgress = std::max(0.0, player ? player->position : this->position);
	double replayActualDelta = player ? player->videoWatchedTime() - player->lastCheckpointWatchedTime : 0.0;
	if (player && player->end_of_video && player->position < 0 && player->replayEndPosition >= 0) {
		// End-of-video Next resets position to -1 and advances the checkpoint
		// before the chooser can fire Replay — restore the preserved finish state
		// so the completed watch still credits its time-watched.
		replayProgress = player->replayEndPosition;
		replayActualDelta = player->videoWatchedTime() - player->replayCheckpoint;
	}
	if (player) {
		player->lastCheckpointWatchedTime = player->videoWatchedTime();
		player->replayEndPosition = -1;
		player->replayCheckpoint = -1;
	}
	// Counter deltas and time-watched increments apply to all
	// contexts. SV-target recalculation and sv_count reset are
	// MainPlayer-only — WatchSelected/WatchExternal replays
	// shouldn't touch the main playlist's SV progress.
	const bool isMainPlayer = (context == finishDialog::PlayerContext::MainPlayer);
	bool playedSpecialType = this->applyPostWatchAdjustments(currentType, replayVideoId, true, replayProgress, true, false, this->counter_use_actual_watch_time ? replayActualDelta : 0.0, !isMainPlayer);
	if (!isMainPlayer) {
		playedSpecialType = false; // allow sv_count++ but never sv_count=0
	}
	this->updateSvCountersAfterPlayback(playedSpecialType, false);
	this->checktimeWatchedIncrement();
	this->updateWatchedProgressBar();
	if (srcIdx.isValid()) {
		const int row = srcIdx.row();
		const QPersistentModelIndex viewsIdx = srcIdx.sibling(row, ListColumns["VIEWS_COLUMN"]);
		int views = viewsIdx.data(Qt::DisplayRole).toInt();
		this->videosModel->setData(viewsIdx, QString::number(views + 1), Qt::DisplayRole);
		const QPersistentModelIndex lastWatchedIdx = srcIdx.sibling(row, ListColumns["LAST_WATCHED_COLUMN"]);
		this->videosModel->setData(lastWatchedIdx, QDateTime::currentDateTime(), Qt::DisplayRole);
	}
	if (replayVideoId >= 0) {
		this->App->db->incrementVideoViews(replayVideoId, 1, true);
	}

	if (player) {
		if (watchhistory::hasWatchToPersist(player) && watchhistory::isTrackedVideo(player)) {
			watchhistory::flushPlayer(this->App->db, *player, this->App->VW->currentSessionId(), true, true);
			player->activeWatchHistoryRowId = -1;
		}
		player->resetVideoTiming();
		player->startProgress = 0;
	}
	// Reset the saved progress so the video starts from the beginning the
	// next time it is opened (this is what triggers the restart when no
	// player is currently open).
	if (replayVideoId >= 0) {
		this->App->db->updateVideoProgress(replayVideoId, 0.0);
	}
	this->App->db->db.commit();
	this->checkDailyProgress();
	if (player) {
		player->queue.push(std::make_shared<MpcDirectCommand>(CMD_SETPOSITION, "0"));
	} else if (this->ui.currentVideo && !this->ui.currentVideo->path.isEmpty()) {
		// No player — the watcher has no position to push, so refresh the
		// progress bar here to reflect the reset.
		this->updateProgressBar("0", utils::getVideoDuration(this->ui.currentVideo->path));
	}
	this->position = 0;
}

void MainWindow::SkipVideo() {
    // Before the skip bookkeeping below: a cancelled guard must not mark the
    // video skipped or touch the player position.
    if (!this->ensureSafeVolumeForSwitch(this->App->VW->mainPlayer))
        return;
    const double previousUiPosition = this->position;
    double previousPlayerPosition = -1;
    if (this->App->VW->mainPlayer) {
        previousPlayerPosition = this->App->VW->mainPlayer->position;
        if (watchhistory::hasWatchToPersist(this->App->VW->mainPlayer) && watchhistory::isTrackedVideo(this->App->VW->mainPlayer)) {
            watchhistory::flushPlayer(this->App->db, *this->App->VW->mainPlayer, this->App->VW->currentSessionId(), true, false);
            this->App->VW->mainPlayer->activeWatchHistoryRowId = -1;
        }
        this->App->VW->mainPlayer->change_in_progress = true;
        this->App->VW->mainPlayer->position = -1;
    }
    const bool video_changed = this->NextButtonClicked(this->App->VW->mainPlayer, false, this->getCheckedUpdateWatchedToggleButton(), true, true);
    if (video_changed) {
        this->position = 0;
    } else {
        this->position = previousUiPosition;
        if (this->App->VW->mainPlayer) {
            this->App->VW->mainPlayer->position = previousPlayerPosition;
        }
    }
}

void MainWindow::updateProgressBar(QString position, QString duration) {
    if (!position.isEmpty()) {
        double p = position.toDouble();
        if (p >= 0)
            this->position = p;
    }
    if (!duration.isEmpty()) {
        double d = duration.toDouble();
        if (d >= 0 && this->duration != d)
            this->duration = d;
    }
    else if (duration.isEmpty()) {
        this->duration = 0;
    }

    int percent = (this->duration == 0) ? 0 : (int)((this->position / this->duration) * 100);
    this->ui.progressBar->setValue(percent);
    if (this->App->taskbar != nullptr) {
        this->App->taskbar->setProgress(this->App->hwnd, static_cast<ULONGLONG>(percent) * 100, 10000);
    }
    const bool showHours = this->duration >= 3600 * 1000;
    this->ui.progressBar->setFormat(QStringLiteral("%1 / %2").arg(utils::formatSecondsQt(this->position, showHours), utils::formatSecondsQt(this->duration, showHours)));
}

 

bool MainWindow::InsertVideoFiles(QStringList files, bool update_state, QString currentdb, QString type) {
    for (QString &video : QStringList(files)) {
        QFileInfo fi(video);
        if (fi.exists()) {
            if (fi.isDir()) {
                QStringList newfiles = utils::getFilesQt(video, true);
                files.append(newfiles);
                files.removeAll(video);
            }
        }
        else {
            files.removeAll(video);
        }
    }

    const QString target_db = currentdb.isEmpty() ? this->App->currentDB : currentdb;
    const bool insertingIntoCurrentDb = (target_db == this->App->currentDB);

    QMimeDatabase db;
    QList<QPair<QString, int>> valid_files = QList<QPair<QString, int>>();
    int new_files_counter = 0;
    for (QString& file : files) {
        QMimeType guess_type = db.mimeTypeForFile(file);
        QString path = QDir::toNativeSeparators(file);
        if (guess_type.isValid() && guess_type.name().startsWith("video")) {
            int video_id_if_exists = this->App->db->getVideoId(path, target_db);
            valid_files.append({ path,video_id_if_exists });
            if (video_id_if_exists == -1)
                new_files_counter++;
        }
    }

    if (valid_files.isEmpty())
        return false;

    bool set_first_current = insertingIntoCurrentDb;
    if (set_first_current && this->videosModel) {
        for (int r = 0; r < this->videosModel->rowCount(); ++r) {
            const QPersistentModelIndex rowIdx(this->videosModel->index(r, 0));
            if (rowIdx.sibling(r, ListColumns["WATCHED_COLUMN"]).data(Qt::DisplayRole).toString() == "No") {
                set_first_current = false;
                break;
            }
        }
    }

    QString namedir_detected = "";
    QString author_detected = "";
    QString type_detected = "";
    QString name_ = "";
    QString namedir_ = "";
    QString author_ = "";
    QString type_ = "";

    InsertSettingsDialog dialog(this, this);
    dialog.ui.ResetWatchedCheckBox->setChecked(update_state);

    if (!type.isEmpty()) {
        type_detected = type;
        dialog.ui.typeComboBox->setCurrentText(type_detected);
    }
    dialog.setWindowState((dialog.windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
    dialog.ui.newfilesLabel->setText(dialog.ui.newfilesLabel->text() + QString::number(new_files_counter));

    QSet<QString> authors_names = QSet<QString>();

    for (QPair<QString,int>& path_pair : valid_files) {
        QStringList tmp = utils::getDirNames(path_pair.first);
        QSet<QString> authors_names_(tmp.begin(),tmp.end());
        authors_names += authors_names_;
        QTreeWidgetItem* item = new TreeWidgetItem({ path_pair.first,"","",""}, 0, nullptr);
        item->setFlags(item->flags() | Qt::ItemIsEditable);
        item->setDisabled(path_pair.second != -1);
        item->setData(0, CustomRoles::id, path_pair.second);
        item->setTextAlignment(3, Qt::AlignHCenter);
        dialog.ui.newFilesTreeWidget->addTopLevelItem(item);
        if (path_pair.second != -1 and not dialog.ui.showExistingCheckBox->isChecked())
            item->setHidden(true);
    }
    dialog.init_authors(QStringList(authors_names.begin(), authors_names.end()));
    dialog.init_namedir(QStringList(authors_names.begin(), authors_names.end()));
    dialog.init_types();
    dialog.update_treewidget();

    int result = dialog.exec();
    if (result == QDialog::Accepted)
    {
        namedir_detected = dialog.ui.nameDirComboBox->currentText();
        author_detected = dialog.ui.authorComboBox->currentText();
        type_detected = dialog.ui.typeComboBox->currentText();
        if (author_detected != "Auto")
            author_ = author_detected;
        if (type_detected != "Auto")
            type_ = type_detected;
        if (namedir_detected != "Auto")
            namedir_ = namedir_detected;
    }else if (result == QDialog::Rejected)
    {
        return false;
    }

    int batch_size = 100;
    int count = 0;
    bool transaction = false;
    bool updated = false;
    QStringList files_inserted = QStringList();

    QTreeWidgetItemIterator it(dialog.ui.newFilesTreeWidget);
    while (*it) {
        if (transaction == false) {
            transaction = true;
            this->App->db->db.transaction();
        }
        if ((*it)->isDisabled()) {
            if (dialog.ui.ResetWatchedCheckBox->isChecked()) {
                this->App->db->updateWatchedState((*it)->data(0, CustomRoles::id).toInt(), "No", false, false);
                updated = true;
            }
            ++it;
            continue;
        }
        this->App->db->insertVideo((*it)->text(0), target_db, (*it)->text(2), (*it)->text(1), (*it)->text(3));

        // Per-row tags are applied while the insert transaction is still open, so a
        // failed batch rolls back both the video row and its tag relations.
        const QVariantList tagIds = (*it)->data(4, InsertRoles::tagIds).toList();
        if (!tagIds.isEmpty()) {
            const int new_id = this->App->db->getVideoId((*it)->text(0), target_db);
            if (new_id != -1) {
                for (const QVariant& tagId : tagIds) {
                    this->App->db->insertTag(new_id, tagId.toInt());
                }
            }
        }

        count++;
        if (count == 100) {
            this->App->db->db.commit();
            transaction = false;
            count = 0;
        }
        files_inserted.append((*it)->text(0));
        
        if (this->thumbnailManager) {
            this->thumbnailManager->enqueue_work({ (*it)->text(0), false, false});
        }
        
        if (this->App->BpmManager) {
            QString type = (*it)->text(3);
            QString bpmTypesStr = this->App->config->get("bpm_calculation_types");
            if (!bpmTypesStr.isEmpty()) {
                QStringList types = bpmTypesStr.split(',', Qt::SkipEmptyParts);
                if (types.contains(type)) {
                    int new_id = this->App->db->getVideoId((*it)->text(0), target_db);
                    if (new_id != -1 && !this->App->BpmManager->is_id_active(new_id)) {
                        this->App->BpmManager->enqueue_work({ new_id, (*it)->text(0) });
                    }
                }
            }
        }
        
        ++it;
    }

    if (count > 0) {
        this->App->db->db.commit();
    }
    
    if (this->thumbnailManager) {
        this->thumbnailManager->start();
    }
    if (this->App->BpmManager) {
        this->App->BpmManager->start();
    }
    if (!files_inserted.isEmpty()) {
        if (insertingIntoCurrentDb) {
            this->refreshVideosWidget(false, false);
            this->updateTotalListLabel();
            QString first = files_inserted.first();
            this->ui.videosWidget->findAndScrollToDelayed(first, false);
            this->selectItemsDelayed(files_inserted);

            if (set_first_current) {
                QPersistentModelIndex src = this->modelIndexByPath(first);
                if (src.isValid()) {
                    const QPersistentModelIndex modelIdx(src);
                    const int row = modelIdx.row();
                    int id = modelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
                    QString name = modelIdx.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
                    QString author = modelIdx.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
                    QString tags = modelIdx.sibling(row, ListColumns["TAGS_COLUMN"]).data(Qt::DisplayRole).toString();
                    QString path = modelIdx.sibling(row, ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
                    this->setCurrentVideo(id, path, name, author, tags);
                    this->highlightCurrentItem(QPersistentModelIndex(), false);
                }
            }
        }
    }
    else if (updated && insertingIntoCurrentDb) {
        this->refreshVideosWidget(false, true);
    }
    return true;
}

void MainWindow::openEmptyVideoPlayer() {
    if (this->App->VW->mainPlayer == nullptr) {
        QSharedPointer<BasePlayer> l = this->App->VW->newPlayer("",-1);
        l->trackExternalVideo = this->App->config->get_bool("empty_player_tracking");
        this->App->VW->setMainPlayer(l);
        l->openPlayer(l->videoPath(), l->position);
        connect(l.data(), &BasePlayer::endOfVideoSignal, this, [this, l_weak = l.toWeakRef()]() {
            auto player = l_weak.toStrongRef();
            if (player) {
                this->showEndOfVideoDialog(player, finishDialog::PlayerContext::WatchExternal);
            }
        });
        this->VideoInfoNotification();
        qMainApp->logger->log(QStringLiteral("Opening empty Video Player."),"Video");
    }
    else {
        utils::bring_hwnd_to_foreground_uiautomation_method(this->App->VW->mainPlayer->player_hwnd, this->App->uiAutomation);
    }
}

void MainWindow::watchCurrent() {
    if (this->App->VW->mainPlayer == nullptr) {
        QSharedPointer<BasePlayer> l = this->App->VW->newPlayer(this->ui.currentVideo->path, this->ui.currentVideo->id);
        this->App->VW->setMainPlayer(l);
        double seconds = this->position;
        if (seconds < 0.001)
            seconds = 0.001;
        else if (seconds >= this->duration - 0.1) {
            seconds = this->duration - 0.1;
        }
        l->openPlayer(this->ui.currentVideo->path, seconds);
        l->setTrackedVideoPath(this->ui.currentVideo->path);
        l->startProgress = seconds;
        const QDateTime now = QDateTime::currentDateTime();
        l->setVideoStartWallClock(now);
        l->setLastCheckpointTime(now);
        watchhistory::RowState newRow;
        newRow.videoId = l->video_id;
        newRow.category = l->category();
        newRow.videoPath = l->videoPath();
        newRow.watchedStart = seconds;
        newRow.watchedEnd = seconds;
        watchhistory::flush(this->App->db, newRow, this->App->VW->currentSessionId());
        l->activeWatchHistoryRowId = newRow.rowId;
        connect(l.data(), &BasePlayer::endOfVideoSignal, this, [this]() {
            this->showEndOfVideoDialog();
        });
        this->VideoInfoNotification();
        qMainApp->logger->log(QStringLiteral("Playing Current Video \"%1\" from %2").arg(this->ui.currentVideo->path).arg(utils::formatSecondsCompactQt(seconds)), "Video", this->ui.currentVideo->path);
    }
    else {
        utils::bring_hwnd_to_foreground_uiautomation_method(this->App->VW->mainPlayer->player_hwnd, this->App->uiAutomation);
    }
}

void MainWindow::watchSelected(int video_id, QString path) {
    QSharedPointer<BasePlayer> l = this->App->VW->newPlayer(path, video_id);
    double seconds = this->App->db->getVideoProgress(video_id).toDouble();
    if (seconds < 0.001)
        seconds = 0.001;
    l->openPlayer(path, seconds);
    l->setTrackedVideoPath(path);
    l->startProgress = seconds;
    const QDateTime now = QDateTime::currentDateTime();
    l->setVideoStartWallClock(now);
    l->setLastCheckpointTime(now);
    watchhistory::RowState newRow;
    newRow.videoId = video_id;
    newRow.category = l->category();
    newRow.videoPath = path;
    newRow.watchedStart = seconds;
    newRow.watchedEnd = seconds;
    watchhistory::flush(this->App->db, newRow, this->App->VW->currentSessionId());
    l->activeWatchHistoryRowId = newRow.rowId;
    connect(l.data(), &BasePlayer::endOfVideoSignal, this, [this, l_weak = l.toWeakRef()]() {
        auto player = l_weak.toStrongRef();
        if (player) {
            this->showEndOfVideoDialog(player, finishDialog::PlayerContext::WatchSelected);
        }
    });
    qMainApp->logger->log(QStringLiteral("Playing Video \"%1\" from %2").arg(path).arg(utils::formatSecondsCompactQt(seconds)), "Video", path);
}

void MainWindow::updateSearchCompleter() {
    QStringList wordList;
    wordList << this->App->db->getAuthors(this->App->currentDB);
    wordList << this->App->db->getUniqueNames(this->App->currentDB);
    wordList << this->App->db->getUniqueTags(this->App->currentDB);
    wordList.removeDuplicates();
    static_cast<QStringListModel*>(this->search_completer->model())->setStringList(wordList);
}

void MainWindow::refreshVideosWidget(bool selectcurrent, bool remember_selected) {
    QStringList selected_items;
    if (remember_selected) {
        selected_items = this->selectedPaths();
    }
    this->videosModel->clear();
    this->populateList(selectcurrent);
    if (!selected_items.isEmpty())
        this->selectItemsDelayed(selected_items);
    this->updateSearchCompleter();
    bool scrollToCurrent = selectcurrent && (!remember_selected || selected_items.isEmpty());
    this->highlightCurrentItem(QPersistentModelIndex(), scrollToCurrent);
    this->syncCurrentVideoFromModel();
}

void MainWindow::switchCurrentDB(QString db) {
    this->App->VW->clearData(false);
    this->lastScrolls.clear();
    QSharedPointer<BasePlayer> player = nullptr;
    if (this->App->VW->mainPlayer) {
        player = this->App->VW->mainPlayer;
        if (player->position != -1)
            this->App->db->updateVideoProgress(player->video_id, player->position);
    }
    if (!db.isEmpty()) {
        this->App->currentDB = db;
    }
    else if(this->App->currentDB == "MINUS") {
        this->App->currentDB = "PLUS";
    }
    else if (this->App->currentDB == "PLUS") {
        this->App->currentDB = "MINUS";
    }
    qMainApp->logger->log(QStringLiteral("Switching Current DB to \"%1\"").arg(this->getCategoryName()), "Database");
    this->UpdateWindowTitle();
    this->init_icons();
    this->initListDetails();
    this->initNextButtonMode(this->ui.next_button);
    this->initRandomButtonMode(this->ui.random_button);
    connect(this->ui.update_watched_button, &QToolButton::toggled, this, &MainWindow::setCheckedUpdateWatchedToggleButton);
    this->initUpdateWatchedToggleButton();
    this->refreshVideosWidget();
    this->refreshHeadersVisibility();
    if (this->toggleDatesFlag)
        this->toggleDates(false);
    this->App->config->set("current_db", this->App->currentDB);
    this->App->config->save_config();
    this->filterSettings = FilterSettings(this->App->db->getFilterSettings(this->App->currentDB));
    if(player != nullptr){
        this->changePlayerVideo(player, this->ui.currentVideo->path, this->ui.currentVideo->id, this->position);
    }
    this->updateSearchCompleter();
    // The other category's pool is a different set of files: re-pick each layer unless that layer
    // opted out, so the old category's clips do not sit behind the new list until their timer.
    if (this->mascotController)
        this->mascotController->refreshMedia();
}

void MainWindow::initUpdateWatchedToggleButton() {
    QString config_key = this->getUpdateWatchedToggleButtonConfigKey();
    this->ui.update_watched_button->setChecked(this->App->config->get_bool(config_key));
}

void MainWindow::setCheckedUpdateWatchedToggleButton(bool checked) {
    QString config_key = this->getUpdateWatchedToggleButtonConfigKey();
    this->App->config->set(config_key, utils::bool_to_text_qt(checked));
    this->ui.update_watched_button->setChecked(checked);
    this->App->config->save_config();
}

QString MainWindow::getUpdateWatchedToggleButtonConfigKey() {
    if (this->App->currentDB == "PLUS") {
        return "plus_update_watched";
    }
    else if (this->App->currentDB == "MINUS") {
        return "minus_update_watched";
    }
    return "";
}

bool MainWindow::getCheckedUpdateWatchedToggleButton() {
    QString config_key = this->getUpdateWatchedToggleButtonConfigKey();
    return this->App->config->get_bool(config_key);
}

void MainWindow::highlightCurrentItem(const QPersistentModelIndex& sourceIndex, bool scrollAndSelectItem) {
    const QString currentPath = this->ui.currentVideo ? this->ui.currentVideo->path : QString();

    QPersistentModelIndex resolvedSource = sourceIndex;
    if (!resolvedSource.isValid() && !currentPath.isEmpty()) {
        resolvedSource = QPersistentModelIndex(this->modelIndexByPath(currentPath));
    }

    const QPersistentModelIndex resolvedModelIdx(resolvedSource);

    QString highlightPath;
    if (resolvedModelIdx.isValid()) {
        highlightPath = resolvedModelIdx.sibling(resolvedModelIdx.row(), ListColumns["PATH_COLUMN"]).data(Qt::DisplayRole).toString();
    }
    if (this->videosModel) {
        this->videosModel->setHighlightedPath(highlightPath);
    }

    if (!scrollAndSelectItem) return;
    if (!resolvedSource.isValid()) return;

    QPersistentModelIndex sortIdx = this->videosSortProxy ? QPersistentModelIndex(this->videosSortProxy->mapFromSource(resolvedModelIdx)) : QPersistentModelIndex();
    if (!sortIdx.isValid()) return;

    QPersistentModelIndex filterIdx = this->videosProxy ? QPersistentModelIndex(this->videosProxy->mapFromSource(sortIdx)) : QPersistentModelIndex();
    if (!filterIdx.isValid()) return;

    const QPersistentModelIndex persistentFilterIdx(filterIdx);
    QItemSelectionModel* sm = this->ui.videosWidget->selectionModel();
    if (sm) {
        sm->setCurrentIndex(persistentFilterIdx, QItemSelectionModel::Clear | QItemSelectionModel::Select | QItemSelectionModel::Rows);
    }
    this->ui.videosWidget->scrollToDelayed(persistentFilterIdx, QAbstractItemView::PositionAtCenter);
}

void MainWindow::addWatchedDialogButton() {
    addWatchedDialog dialog = addWatchedDialog(this);
    int value = dialog.exec();
    if (value == QDialog::Accepted) {
        this->App->db->db.transaction();
        this->incrementtimeWatchedIncrement(dialog.ui.HH->value() * 3600 + dialog.ui.MM->value() * 60 + dialog.ui.SS->value());
        this->checktimeWatchedIncrement();
        this->updateWatchedProgressBar();
        this->App->db->db.commit();
    }
    dialog.deleteLater();
}

void MainWindow::incrementtimeWatchedIncrement(double value) {
    if (value > 0)
        qMainApp->logger->log(QStringLiteral("Increasing time watched by %1").arg(utils::formatSecondsCompactQt(value)), "Stats");
    double time = this->App->db->getMainInfoValue("timeWatchedIncrement", "ALL", "0").toDouble();
    time += value;
    this->App->db->setMainInfoValue("timeWatchedIncrement", "ALL", QString::number(time));
}

void MainWindow::checktimeWatchedIncrement() {
    double time = this->App->db->getMainInfoValue("timeWatchedIncrement", "ALL", "0.0").toDouble();
    int count = time / this->time_watched_limit;
    if (count > 0) {
        this->incrementtimeWatchedIncrement(-(count * this->time_watched_limit));
        this->incrementCounterVar(count);
    }
}

void MainWindow::loadDailyProgressState()
{
    QDate today = QDate::currentDate();
    QString videoGoalDateStr = this->App->db->getMainInfoValue("last_video_goal_notified_date", "ALL");
    this->lastVideoGoalNotifiedDate = videoGoalDateStr.isEmpty() ? QDate() : QDate::fromString(videoGoalDateStr, "yyyy-MM-dd");
    QString timeGoalDateStr = this->App->db->getMainInfoValue("last_time_goal_notified_date", "ALL");
    this->lastTimeGoalNotifiedDate = timeGoalDateStr.isEmpty() ? QDate() : QDate::fromString(timeGoalDateStr, "yyyy-MM-dd");
    QString milestoneDateStr = this->App->db->getMainInfoValue("last_milestone_date", "ALL");
    this->lastMilestoneDate = milestoneDateStr.isEmpty() ? QDate() : QDate::fromString(milestoneDateStr, "yyyy-MM-dd");
    QString streakRiskDateStr = this->App->db->getMainInfoValue("last_streak_risk_notified_date", "ALL");
    this->lastStreakRiskNotifiedDate = streakRiskDateStr.isEmpty() ? QDate() : QDate::fromString(streakRiskDateStr, "yyyy-MM-dd");
    QString streakRiskTimeStr = this->App->db->getMainInfoValue("last_streak_risk_notified_time", "ALL");
    this->lastStreakRiskNotifiedTime = streakRiskTimeStr.isEmpty() ? QTime() : QTime::fromString(streakRiskTimeStr, "HH:mm");
    this->streakReconcileDate = QDate();
    this->lastStreakRiskWasFinalHour = false;

    // Cache the previous record as a baseline so checkPersonalBests can detect a new record
    // even when today is already the record holder (the query would otherwise return today's count)
    auto prevBestVideos = this->App->db->getMostVideosInDay();
    this->previousBestVideos = prevBestVideos.count;
    if (prevBestVideos.date.isValid())
        this->previousBestVideosDate = prevBestVideos.date;
    auto prevBestTime = this->App->db->getMostTimeInDay();
    this->previousBestTimeSec = prevBestTime.seconds;
    if (prevBestTime.date.isValid())
        this->previousBestTimeDate = prevBestTime.date;

    // Restore milestone counters if the stored date matches today
    if (this->lastMilestoneDate == today) {
        this->lastVideoMilestone = this->App->db->getMainInfoValue("last_video_milestone", "ALL", "0").toDouble();
        this->lastTimeMilestoneMinutes = this->App->db->getMainInfoValue("last_time_milestone", "ALL", "0").toInt();

        // Silently catch up to current progress so we don't re-fire on restart.
        double milestoneVideoStep = this->App->config->get("daily_milestone_video_step").toDouble();
        if (milestoneVideoStep > 0.0) {
            int videosToday = this->App->db->getVideosWatchedToday("ALL");
            double currentVideoMilestone = std::floor(videosToday / milestoneVideoStep) * milestoneVideoStep;
            if (currentVideoMilestone > this->lastVideoMilestone)
                this->lastVideoMilestone = currentVideoMilestone;
        }

        int milestoneTimeStepMin = this->App->config->get("daily_milestone_time_step_minutes").toInt();
        if (milestoneTimeStepMin > 0) {
            double watchedTodaySec = this->App->db->getTotalWatchedTimeToday();
            int watchedTodayMin = static_cast<int>(watchedTodaySec / 60.0);
            int currentTimeMilestone = (watchedTodayMin / milestoneTimeStepMin) * milestoneTimeStepMin;
            if (currentTimeMilestone > this->lastTimeMilestoneMinutes)
                this->lastTimeMilestoneMinutes = currentTimeMilestone;
        }
    } else {
        this->lastVideoMilestone = 0;
        this->lastTimeMilestoneMinutes = 0;
    }
}

void MainWindow::saveDailyProgressState()
{
    this->App->db->setMainInfoValue("last_video_goal_notified_date", "ALL",
        this->lastVideoGoalNotifiedDate.isValid() ? this->lastVideoGoalNotifiedDate.toString("yyyy-MM-dd") : "");
    this->App->db->setMainInfoValue("last_time_goal_notified_date", "ALL",
        this->lastTimeGoalNotifiedDate.isValid() ? this->lastTimeGoalNotifiedDate.toString("yyyy-MM-dd") : "");
    this->App->db->setMainInfoValue("last_milestone_date", "ALL",
        this->lastMilestoneDate.isValid() ? this->lastMilestoneDate.toString("yyyy-MM-dd") : "");
    this->App->db->setMainInfoValue("last_video_milestone", "ALL", QString::number(this->lastVideoMilestone));
    this->App->db->setMainInfoValue("last_time_milestone", "ALL", QString::number(this->lastTimeMilestoneMinutes));
    this->App->db->setMainInfoValue("last_streak_risk_notified_date", "ALL",
        this->lastStreakRiskNotifiedDate.isValid() ? this->lastStreakRiskNotifiedDate.toString("yyyy-MM-dd") : "");
    this->App->db->setMainInfoValue("last_streak_risk_notified_time", "ALL",
        this->lastStreakRiskNotifiedTime.isValid() ? this->lastStreakRiskNotifiedTime.toString("HH:mm") : "");
}

void MainWindow::checkDailyProgress()
{
    QDate today = QDate::currentDate();

    // Resolve missed days and apply/persist streak saves before any UI or at-risk check.
    this->reconcileStreakSaves();
    // A session that runs past midnight keeps growing yesterday's row after it was stamped.
    this->App->db->refreshStreakDayAggregates(today.addDays(-2), today.addDays(-1));

    // Reset milestone trackers on day change (uses its own date, independent of goals)
    if (this->lastMilestoneDate != today) {
        this->lastMilestoneDate = today;
        this->lastVideoMilestone = 0;
        this->lastTimeMilestoneMinutes = 0;
        // Clear persisted state for the old day too (milestone db keys will be updated on next milestone)
    }

    double dailyVideoGoal = this->App->config->get("daily_video_goal").toDouble();
    int dailyTimeGoalMin = this->App->config->get("daily_time_goal_minutes").toInt();
    double milestoneVideoStep = this->App->config->get("daily_milestone_video_step").toDouble();
    int milestoneTimeStepMin = this->App->config->get("daily_milestone_time_step_minutes").toInt();

    int videosToday = this->App->db->getVideosWatchedToday("ALL");
    double watchedTodaySec = this->App->db->getTotalWatchedTimeToday();
    int watchedTodayMin = static_cast<int>(watchedTodaySec / 60.0);

    // --- Milestones (fire at step intervals, independent of goals) ---
    if (milestoneVideoStep > 0.0) {
        double currentMilestone = std::floor(videosToday / milestoneVideoStep) * milestoneVideoStep;
        if (currentMilestone > this->lastVideoMilestone) {
            this->lastVideoMilestone = currentMilestone;
            this->MilestoneNotification(QString("%1 videos watched today").arg(videosToday));
        }
    }

    if (milestoneTimeStepMin > 0) {
        int currentMilestone = (watchedTodayMin / milestoneTimeStepMin) * milestoneTimeStepMin;
        if (currentMilestone > this->lastTimeMilestoneMinutes) {
            this->lastTimeMilestoneMinutes = currentMilestone;
            this->MilestoneNotification(QString("%1 watched today").arg(QString::fromStdString(utils::convert_time_to_text(watchedTodaySec))));
        }
    }

    // Streak-at-risk check (runs every invocation, independent of goal)
    this->checkStreakAtRisk(watchedTodaySec, videosToday);

    // Personal best checks (runs every invocation, independent of goal)
    this->checkPersonalBests(videosToday, watchedTodaySec);

    // --- Goal checks (each goal tracked independently, once per day per goal) ---

    // Helper to format a double without trailing zeros
    auto fmtDouble = [](double v) -> QString {
        QString s = QString::number(v, 'f', 1);
        while (s.endsWith('0') && s.contains('.'))
            s.chop(1);
        if (s.endsWith('.'))
            s.chop(1);
        return s;
    };

    // Helper: apply counter bonus and pick a random message if enabled
    auto applyCounterBonus = [this](QString& message) {
        if (!this->App->config->get_bool("goal_reached_counter_enabled"))
            return;
        int bonus = this->App->config->get("goal_reached_counter_amount").toInt();
        if (bonus <= 0)
            return;
        this->incrementCounterVar(bonus);
        QString msgSeed = this->App->config->get_bool("random_use_seed")
            ? this->App->config->get("random_seed") : "";
        QRandomGenerator msgRng;
        if (msgSeed.isEmpty()) {
            msgRng.seed(QRandomGenerator::global()->generate());
        } else {
            msgRng.seed(utils::stringToSeed(this->saltSeed(msgSeed)));
        }
        int idx = msgRng.bounded(counterBonusMessages.size());
        message += "\n" + counterBonusMessages[idx].arg(bonus);
    };

    // --- Video goal ---
    if (dailyVideoGoal > 0.0 && videosToday >= dailyVideoGoal
        && this->lastVideoGoalNotifiedDate != today) {
        QString goalMessage = QString("%1 / %2 videos (%3%)")
            .arg(videosToday).arg(fmtDouble(dailyVideoGoal))
            .arg(static_cast<int>(videosToday * 100.0 / dailyVideoGoal));
        applyCounterBonus(goalMessage);
        this->lastVideoGoalNotifiedDate = today;
        this->GoalMetNotification("Daily Video Goal Reached!", goalMessage);
    }

    // --- Time goal ---
    if (dailyTimeGoalMin > 0 && watchedTodayMin >= dailyTimeGoalMin
        && this->lastTimeGoalNotifiedDate != today) {
        QString goalMessage = QString("%1 / %2 min (%3%)")
            .arg(watchedTodayMin).arg(dailyTimeGoalMin)
            .arg(watchedTodayMin * 100 / dailyTimeGoalMin);
        applyCounterBonus(goalMessage);
        this->lastTimeGoalNotifiedDate = today;
        this->GoalMetNotification("Daily Time Goal Reached!", goalMessage);
    }

    // Persist all daily-progress state once per tick (was scattered across individual notifiers).
    // Must run last: the goal checks above set their notified-dates in this same tick, and
    // persisting earlier would let a restart re-fire a goal that already notified.
    this->saveDailyProgressState();
}

void MainWindow::GoalMetNotification(const QString& title, const QString& message)
{
    if (!this->App->config->get_bool("notification_goal_met_enabled"))
        return;
    this->notificationManager->showGoalMet(title, message);
}

void MainWindow::MilestoneNotification(const QString& description)
{
    this->notificationManager->showGeneralMessage("Daily Milestone", description);
}

int MainWindow::getNextStreakFreezePrice()
{
    Config* config = this->App->config;
    sqliteDB* db = this->App->db;
    const int basePrice = qMax(0, config->get("streak_freeze_base_price").toInt());
    const int increment = qMax(0, config->get("streak_freeze_price_increment").toInt());
    const int resetDays = qMax(0, config->get("streak_freeze_price_reset_days").toInt());
    int consecutive = qMax(0, db->getMainInfoValue("streak_freeze_consecutive", "ALL", "0").toInt());
    const QString lastStr = db->getMainInfoValue("streak_freeze_last_purchase_date", "ALL", "");
    const QDate last = lastStr.isEmpty() ? QDate() : QDate::fromString(lastStr, "yyyy-MM-dd");
    if (!last.isValid() || (resetDays > 0 && last.daysTo(QDate::currentDate()) > resetDays))
        consecutive = 0;
    return basePrice + increment * consecutive;
}

StreakRule MainWindow::streakRuleFromConfig(Config* config)
{
    StreakRule rule;
    rule.timeMode = config->get("streak_daily_time_target_minutes").toInt() > 0;
    rule.targetSeconds = rule.timeMode
        ? config->get("streak_daily_time_target_minutes").toInt() * 60.0
        : 0.0;
    rule.targetVideos = 1;
    return rule;
}

StreakRule MainWindow::currentStreakRule() const
{
    return MainWindow::streakRuleFromConfig(this->App->config);
}

StreakRepairReport MainWindow::repairStreakHistory(QString* summary)
{
    sqliteDB* db = this->App->db;
    StreakRepairReport report;

    // Repairing a log that could not be rebuilt would stamp the whole history with today's rule.
    if (!this->ensureStreakLog()) {
        report.ok = false;
        report.error = QStringLiteral("The streak log could not be rebuilt from the watch history.");
        const QString text = QStringLiteral("Streak repair failed: %1").arg(report.error);
        if (qMainApp && qMainApp->logger)
            qMainApp->logger->log(text, "Stats");
        if (summary)
            *summary = text;
        return report;
    }

    report = db->repairStreakDays(this->currentStreakRule());

    QString text;
    if (report.ok) {
        QString warning;
        db->checkStreakDaysDensity(&warning);
        text = QStringLiteral("Checked %1 day(s), corrected %2, filled %3 gap(s).")
            .arg(report.scanned)
            .arg(report.corrected)
            .arg(report.inserted);
        if (!warning.isEmpty())
            text += QStringLiteral(" ") + warning;
    } else {
        text = QStringLiteral("Streak repair failed: %1").arg(report.error);
    }
    if (qMainApp && qMainApp->logger)
        qMainApp->logger->log(text, "Stats");
    if (summary)
        *summary = text;
    return report;
}

bool MainWindow::ensureStreakLog()
{
    if (!this->App->db->backfillStreakDays(this->currentStreakRule()))
        return false;

    QString warning;
    this->App->db->checkStreakDaysDensity(&warning);
    if (!warning.isEmpty() && qMainApp && qMainApp->logger)
        qMainApp->logger->log(warning, "Stats");
    return true;
}

StreakProjection MainWindow::projectStreakMisses(const StreakProjectionInputs& inputs, int misses)
{
    StreakProjection projection;
    projection.timeMode = inputs.timeMode;

    sqliteDB* db = this->App->db;
    const QDate today = QDate::currentDate();

    int autoConsecutive = qMax(0, db->getMainInfoValue("streak_auto_save_consecutive", "ALL", "0").toInt());
    const int liveAutoConsecutive = autoConsecutive;
    const int liveFreezeStock = (!inputs.freezeEnabled || inputs.freezeMaxStock == 0)
        ? 0
        : qMax(0, db->getStreakFreezeStock());
    const StreakPendingDebt pending = db->getPendingStreakDebt(today);
    const double watchedToday = db->getWatchedSecondsOn(today);
    const int completedToday = db->getCompletedVideosOn(today);

    int freezeConsecutive = qMax(0, db->getMainInfoValue("streak_freeze_consecutive", "ALL", "0").toInt());
    const QString lastPurchase = db->getMainInfoValue("streak_freeze_last_purchase_date", "ALL", "");
    const QDate lastPurchaseDate = lastPurchase.isEmpty()
        ? QDate() : QDate::fromString(lastPurchase, QStringLiteral("yyyy-MM-dd"));
    if (!lastPurchaseDate.isValid()
        || (inputs.freezePriceResetDays > 0 && lastPurchaseDate.daysTo(today) > inputs.freezePriceResetDays)) {
        freezeConsecutive = 0;
    }
    const int freezePrice = inputs.freezeBasePrice + inputs.freezePriceIncrement * freezeConsecutive;
    const int counterPoints = this->getCounterVar();

    const QString todayText = inputs.timeMode
        ? utils::formatStreakAmount(watchedToday, QStringLiteral("seconds"))
        : utils::formatStreakAmount(completedToday, QStringLiteral("videos"));
    projection.stateSummary = QStringLiteral("Today %1 watched · chain %2/%3 · freezes %4/%5 · next freeze %6 pts")
        .arg(todayText)
        .arg(liveAutoConsecutive)
        .arg(inputs.maxConsecutive)
        .arg(liveFreezeStock)
        .arg(inputs.freezeMaxStock)
        .arg(freezePrice);

    const bool todayMet = inputs.timeMode
        ? (watchedToday >= inputs.baseSeconds)
        : (completedToday >= 1);

    QDate startDate = today;
    bool startsToday = true;
    bool hasPending = false;
    StreakPendingDebt virtualPending;
    if (pending.valid) {
        const double storedRequired = pending.baseAmount + pending.debtAmount;
        const bool storedMet = (pending.unit == QStringLiteral("videos"))
            ? (completedToday >= static_cast<int>(std::lround(storedRequired)))
            : (watchedToday >= storedRequired);
        if (!(storedMet && todayMet)) {
            // The borrowed day is still open, so the first simulated miss inherits it.
            virtualPending = pending;
            hasPending = true;
            startDate = today;
            startsToday = true;
        } else {
            startsToday = false;
            startDate = today.addDays(1);
            autoConsecutive = 0;
        }
    } else if (todayMet) {
        startsToday = false;
        startDate = today.addDays(1);
        autoConsecutive = 0;
    }
    projection.startsToday = startsToday;

    StreakChainSettings settings;
    settings.saveEnabled = inputs.saveEnabled;
    settings.autoEnabled = inputs.autoEnabled;
    settings.freezeEnabled = inputs.freezeEnabled;
    settings.timeMode = inputs.timeMode;
    settings.baseSeconds = inputs.baseSeconds;
    settings.multiplier = inputs.multiplier;
    settings.increment = inputs.increment;
    settings.maxConsecutive = inputs.maxConsecutive;
    settings.freezeMaxStock = inputs.freezeMaxStock;
    settings.freezeConsumeFirst = inputs.consumeFirst;
    settings.carryProgress = inputs.carryProgress;

    const double base = inputs.timeMode ? inputs.baseSeconds : 1.0;
    int stock = liveFreezeStock;
    int coveredDays = 0;
    bool stopped = false;

    for (int i = 1; i <= misses && !stopped; ++i) {
        const QDate day = startDate.addDays(i - 1);
        const bool openDebt = hasPending;
        const int daysToCover = 1 + (openDebt ? 1 : 0);
        const int slotsLeft = inputs.autoEnabled
            ? (inputs.maxConsecutive <= 0 ? daysToCover : qMax(0, inputs.maxConsecutive - autoConsecutive))
            : 0;
        const bool gapCoverable = daysToCover <= stock + slotsLeft;

        StreakDayDecisionInput input;
        input.baseMet = false;
        input.pendingDebt = openDebt;
        input.pendingDebtMet = false;
        if (openDebt) {
            input.pendingUnitVideos = virtualPending.unit == QStringLiteral("videos");
            input.pendingBase = virtualPending.baseAmount;
            input.pendingDebtAmount = virtualPending.debtAmount;
            input.pendingTarget = virtualPending.target;
        }
        input.gapCoverable = gapCoverable;
        input.autoConsecutive = autoConsecutive;
        input.freezeStock = stock;
        // Today's watch only banks against a day that is today; starting tomorrow means the
        // first simulated day has no watch of its own.
        input.watched = (i == 1 && startsToday) ? watchedToday : 0.0;
        input.completed = (i == 1 && startsToday) ? completedToday : 0;
        input.existingSave = false;

        const int stockBefore = stock;
        const int rowFreezePrice = (inputs.freezeEnabled && stock < inputs.freezeMaxStock
            && counterPoints >= freezePrice) ? freezePrice : -1;

        StreakDayDecision decision = decideStreakDay(settings, input);
        bool debtFreezeUsed = false;
        if (decision.action == StreakDayAction::FreezeForDebt) {
            // The freeze takes the borrowed day over; the same day still needs its own save.
            stock--;
            autoConsecutive = 0;
            hasPending = false;
            virtualPending = StreakPendingDebt{};
            debtFreezeUsed = true;
            input.pendingDebt = false;
            input.autoConsecutive = 0;
            input.freezeStock = stock;
            decision = decideStreakDay(settings, input);
        }

        StreakProjectionStep step;
        step.index = i;
        step.day = day;
        step.freezeStockBefore = stockBefore;
        step.freezePrice = rowFreezePrice;
        step.debtFreezeUsed = debtFreezeUsed;

        bool recorded = true;
        switch (decision.action) {
        case StreakDayAction::ChainAutoSave:
        case StreakDayAction::AutoSaveDay:
            step.action = StreakProjectionStep::Action::AutoSave;
            step.target = decision.target;
            step.required = decision.required;
            virtualPending = StreakPendingDebt{};
            virtualPending.valid = true;
            virtualPending.savedDate = day;
            virtualPending.unit = inputs.timeMode ? QStringLiteral("seconds") : QStringLiteral("videos");
            virtualPending.baseAmount = base;
            virtualPending.debtAmount = decision.required - base;
            virtualPending.target = decision.target;
            hasPending = true;
            autoConsecutive++;
            coveredDays++;
            break;
        case StreakDayAction::FreezeDay:
            stock--;
            autoConsecutive = 0;
            hasPending = false;
            virtualPending = StreakPendingDebt{};
            step.action = StreakProjectionStep::Action::Freeze;
            step.required = base;
            coveredDays++;
            break;
        case StreakDayAction::Break:
        case StreakDayAction::BreakDebt:
            step.action = StreakProjectionStep::Action::Break;
            stopped = true;
            break;
        case StreakDayAction::LapseDebt:
            // Saves are off: the borrowed day cannot be covered.
            step.action = StreakProjectionStep::Action::Break;
            autoConsecutive = 0;
            hasPending = false;
            virtualPending = StreakPendingDebt{};
            stopped = true;
            break;
        case StreakDayAction::DebtPaid:
            autoConsecutive = 0;
            hasPending = false;
            virtualPending = StreakPendingDebt{};
            recorded = false;
            break;
        case StreakDayAction::Lapse:
            // Saves are off, so a missed day cannot be covered.
            step.action = StreakProjectionStep::Action::Break;
            stopped = true;
            break;
        case StreakDayAction::None:
        case StreakDayAction::SkipExistingSave:
            recorded = false;
            stopped = true;
            break;
        }

        if (recorded)
            projection.steps.append(step);
    }

    if (stopped) {
        projection.resultSummary = QStringLiteral("Streak survives %1 missed day(s); miss %2 breaks it.")
            .arg(coveredDays)
            .arg(coveredDays + 1);
    } else {
        projection.resultSummary = QStringLiteral("All %1 simulated misses are covered.").arg(misses);
    }
    projection.ok = true;
    return projection;
}

StreakSaveInfo MainWindow::getStreakSaveInfo()
{
    StreakSaveInfo info;
    Config* config = this->App->config;
    sqliteDB* db = this->App->db;

    info.enabled = config->get_bool("streak_save_enabled");
    info.autoSaveEnabled = info.enabled && config->get_bool("streak_auto_save_enabled");
    info.freezeEnabled = info.enabled && config->get_bool("streak_freeze_enabled");
    info.timeMode = config->get("streak_daily_time_target_minutes").toInt() > 0;
    info.baseTargetSeconds = info.timeMode
        ? config->get("streak_daily_time_target_minutes").toInt() * 60.0
        : 0.0;
    info.baseTargetVideos = 1;
    info.freezeStock = db->getStreakFreezeStock();
    info.freezeMaxStock = qMax(0, config->get("streak_freeze_max_stock").toInt());
    info.freezeConsecutive = qMax(0, db->getMainInfoValue("streak_freeze_consecutive", "ALL", "0").toInt());
    info.freezePrice = this->getNextStreakFreezePrice();
    info.counterPoints = this->getCounterVar();
    info.autoSaveConsecutive = qMax(0, db->getMainInfoValue("streak_auto_save_consecutive", "ALL", "0").toInt());
    info.autoSaveMaxConsecutive = qMax(0, config->get("streak_auto_save_max_consecutive").toInt());
    info.canBuyFreeze = info.freezeEnabled
        && info.freezeMaxStock > 0
        && info.freezeStock < info.freezeMaxStock
        && info.counterPoints >= info.freezePrice;

    const QDate today = QDate::currentDate();
    const StreakPendingDebt pending = db->getPendingStreakDebt(today);
    if (pending.valid) {
        info.debtUnit = pending.unit;
        info.debtBaseAmount = pending.baseAmount;
        info.debtAmount = pending.debtAmount;
        info.storedRequired = pending.baseAmount + pending.debtAmount;
        info.debtFromDate = pending.savedDate;
    }

    // The stored requirement is what is left of the debt; a carried debt keeps its
    // target, so the difference is the credit already banked. Rows written before
    // debt_target existed fall back to the target the chain would have reached.
    const bool sameUnit = pending.valid
        && ((pending.unit == QStringLiteral("videos")) == !info.timeMode);
    if (pending.valid && sameUnit && config->get_bool("streak_debt_carry_progress")) {
        double target = pending.target;
        if (target <= 0.0) {
            const double mult = std::max(1.0, config->get_double("streak_auto_save_target_multiplier"));
            const double inc = std::max(0.0, config->get_double("streak_auto_save_target_multiplier_increment"));
            const double base = info.timeMode ? info.baseTargetSeconds : 1.0;
            const double chainSteps = std::max(0, info.autoSaveConsecutive - 1);
            target = info.timeMode
                ? base * (mult + inc * chainSteps)
                : std::ceil(base * (mult + inc * chainSteps));
        }
        info.debtTarget = std::max(info.storedRequired, target);
        info.debtCredited = (info.debtTarget - info.storedRequired > 0.5)
            ? info.debtTarget - info.storedRequired
            : 0.0;
    }

    // Effective target = current base plus the stored requirement. When the mode was
    // changed mid-debt the stored unit and the current base are both enforced.
    if (info.timeMode) {
        info.effectiveTargetSeconds = info.baseTargetSeconds;
        info.effectiveTargetVideos = 0;
        if (pending.valid) {
            if (pending.unit == QStringLiteral("videos"))
                info.effectiveTargetVideos = std::max(1, static_cast<int>(std::lround(info.storedRequired)));
            else
                info.effectiveTargetSeconds = std::max(info.baseTargetSeconds, info.storedRequired);
        }
    } else {
        info.effectiveTargetVideos = 1;
        info.effectiveTargetSeconds = 0.0;
        if (pending.valid) {
            if (pending.unit == QStringLiteral("videos"))
                info.effectiveTargetVideos = std::max(1, static_cast<int>(std::lround(info.storedRequired)));
            else
                info.effectiveTargetSeconds = std::max(0.0, info.storedRequired);
        }
    }

    if (pending.valid) {
        const double watchedToday = db->getWatchedSecondsOn(today);
        const int videosToday = db->getCompletedVideosOn(today);
        const bool meetsStored = (pending.unit == QStringLiteral("videos"))
            ? (videosToday >= static_cast<int>(std::lround(info.storedRequired)))
            : (watchedToday >= info.storedRequired);
        const bool meetsBase = info.timeMode
            ? (watchedToday >= info.baseTargetSeconds)
            : (videosToday >= 1);
        info.debtPaidToday = meetsStored && meetsBase;
    }

    return info;
}

bool MainWindow::buyStreakFreeze(QString* errorMessage)
{
    auto fail = [errorMessage](const QString& message) {
        if (errorMessage) *errorMessage = message;
        return false;
    };

    if (!this->App->config->get_bool("streak_save_enabled"))
        return fail(QStringLiteral("Streak saves are disabled."));
    if (!this->App->config->get_bool("streak_freeze_enabled"))
        return fail(QStringLiteral("Streak freezes are disabled."));

    const int maxStock = qMax(0, this->App->config->get("streak_freeze_max_stock").toInt());
    if (maxStock <= 0)
        return fail(QStringLiteral("Freeze stock is disabled."));

    const int stock = this->App->db->getStreakFreezeStock();
    if (stock >= maxStock)
        return fail(QStringLiteral("Freeze stock is full."));

    const int price = this->getNextStreakFreezePrice();
    if (this->getCounterVar() < price)
        return fail(QStringLiteral("Not enough points (need %1).").arg(price));

    const QDate today = QDate::currentDate();
    const int resetDays = qMax(0, this->App->config->get("streak_freeze_price_reset_days").toInt());
    const QString lastStr = this->App->db->getMainInfoValue("streak_freeze_last_purchase_date", "ALL", "");
    const QDate last = lastStr.isEmpty() ? QDate() : QDate::fromString(lastStr, "yyyy-MM-dd");
    int consecutive = qMax(0, this->App->db->getMainInfoValue("streak_freeze_consecutive", "ALL", "0").toInt());
    if (!last.isValid() || (resetDays > 0 && last.daysTo(today) > resetDays))
        consecutive = 0;

    this->App->db->db.transaction();
    if (!this->App->db->insertStreakFreezeStock(price)) {
        this->App->db->db.rollback();
        return fail(QStringLiteral("Could not store the freeze."));
    }
    // A debt is only looked at once the day after it ends, which is already past its
    // deadline, so a freeze bought while the debt is open pays it here and now.
    const StreakPendingDebt openDebt = this->App->db->getPendingStreakDebt(today);
    const bool paidDebt = openDebt.valid && this->App->db->consumeStreakFreeze(openDebt.savedDate);
    this->incrementCounterVar(-price);
    this->App->db->setMainInfoValue("streak_freeze_consecutive", "ALL", QString::number(consecutive + 1));
    this->App->db->setMainInfoValue("streak_freeze_last_purchase_date", "ALL", today.toString("yyyy-MM-dd"));
    this->App->db->db.commit();

    if (qMainApp && qMainApp->logger) {
        qMainApp->logger->log(
            paidDebt
                ? QStringLiteral("Bought streak freeze for %1 points; it covers the debt for %2")
                    .arg(price).arg(openDebt.savedDate.toString(QStringLiteral("yyyy-MM-dd")))
                : QStringLiteral("Bought streak freeze for %1 points (stock %2/%3)").arg(price).arg(stock + 1).arg(maxStock),
            "Stats");
    }
    return true;
}

void MainWindow::reconcileStreakSaves()
{
    const QDate today = QDate::currentDate();
    const QDate yesterday = today.addDays(-1);
    if (this->streakReconcileDate == today)
        return;

    Config* config = this->App->config;
    sqliteDB* db = this->App->db;
    const bool saveEnabled = config->get_bool("streak_save_enabled");
    const bool autoEnabled = saveEnabled && config->get_bool("streak_auto_save_enabled");
    const bool freezeEnabled = saveEnabled && config->get_bool("streak_freeze_enabled");
    const StreakRule rule = this->currentStreakRule();
    const double multiplier = std::max(1.0, config->get_double("streak_auto_save_target_multiplier"));
    const double increment = std::max(0.0, config->get_double("streak_auto_save_target_multiplier_increment"));
    const int maxConsecutive = qMax(0, config->get("streak_auto_save_max_consecutive").toInt());
    const bool carryProgress = config->get_bool("streak_debt_carry_progress");
    const int maxStock = qMax(0, config->get("streak_freeze_max_stock").toInt());
    const bool freezeFirst = config->get_bool("streak_freeze_consume_first");
    const StreakChainSettings chainSettings{
        saveEnabled, autoEnabled, freezeEnabled, rule.timeMode,
        rule.targetSeconds, multiplier, increment, maxConsecutive, maxStock, freezeFirst,
        carryProgress
    };

    const QString watermarkStr = db->getMainInfoValue("streak_last_processed_date", "ALL", "");
    const QDate watermark = watermarkStr.isEmpty() ? QDate() : QDate::fromString(watermarkStr, "yyyy-MM-dd");

    // Forward-only: never backfill days that predate the feature.
    if (!watermark.isValid()) {
        db->setMainInfoValue("streak_last_processed_date", "ALL", yesterday.toString("yyyy-MM-dd"));
        this->streakReconcileDate = today;
        return;
    }
    if (watermark >= yesterday) {
        this->streakReconcileDate = today;
        return;
    }

    int autoConsecutive = qMax(0, db->getMainInfoValue("streak_auto_save_consecutive", "ALL", "0").toInt());
    int freezeConsecutive = qMax(0, db->getMainInfoValue("streak_freeze_consecutive", "ALL", "0").toInt());
    int freezesUsed = 0;
    int freezeDays = 0;
    int autoDays = 0;
    int debtsPaid = 0;
    int chainAtEnd = autoConsecutive;
    int lostDays = 0;
    bool failure = false;
    bool streakBroken = false;
    QDate failedDebtDate;
    QString failedDebtUnit;
    double failedRequired = 0.0;

    // A gap is only worth spending resources on when every day in it can be covered.
    const bool openDebt = db->getPendingStreakDebt(watermark.addDays(1)).valid;
    const int daysToCover = watermark.daysTo(yesterday) + (openDebt ? 1 : 0);
    const int freezeStockAtStart = (freezeEnabled && maxStock > 0) ? db->getStreakFreezeStock() : 0;
    const int slotsLeft = autoEnabled
        ? ((maxConsecutive <= 0) ? daysToCover : qMax(0, maxConsecutive - autoConsecutive))
        : 0;
    const int daysCoverable = freezeStockAtStart + slotsLeft;
    const bool gapCoverable = daysToCover <= daysCoverable;

    int freezeStock = freezeStockAtStart;
    const bool freezeForDebtEligible = freezeFirst && freezeEnabled && maxStock > 0 && freezeStock > 0;

    enum class DayCycle { Next, Break, Abort };

    // One day can be decided more than once: a freeze that takes the borrowed day over, a
    // chain write that was rolled back, and a failed save all hand the day to the next
    // branch of the order decideStreakDay names.
    auto runDay = [&](const QDate& day) -> DayCycle {
        const double watched = db->getWatchedSecondsOn(day);
        const int completed = db->getCompletedVideosOn(day);
        const bool baseMet = rule.timeMode ? (watched >= rule.targetSeconds) : (completed >= 1);
        const StreakPendingDebt pending = db->getPendingStreakDebt(day);
        const QPair<QString, QString> existingSave = db->getStreakSaveKindStatus(day);

        StreakDayDecisionInput input;
        input.baseMet = baseMet;
        input.pendingDebt = pending.valid;
        if (pending.valid) {
            const double storedRequired = pending.baseAmount + pending.debtAmount;
            const bool storedMet = (pending.unit == QStringLiteral("videos"))
                ? (completed >= static_cast<int>(std::lround(storedRequired)))
                : (watched >= storedRequired);
            input.pendingDebtMet = storedMet && baseMet;
            input.pendingUnitVideos = pending.unit == QStringLiteral("videos");
            input.pendingBase = pending.baseAmount;
            input.pendingDebtAmount = pending.debtAmount;
            input.pendingTarget = pending.target;
        }
        input.gapCoverable = gapCoverable;
        input.autoConsecutive = autoConsecutive;
        input.freezeStock = freezeStock;
        input.watched = watched;
        input.completed = completed;
        input.existingSave = !existingSave.first.isEmpty();

        auto failDebt = [&]() -> DayCycle {
            chainAtEnd = autoConsecutive;
            // The walked range is stamped before the run is measured and the save is resolved
            // after it: the borrowed day only counts while its save is still pending, and the
            // days the loop passed need rows to lengthen the run.
            if (!db->stampStreakDays(watermark.addDays(1), day, rule))
                return DayCycle::Abort;
            lostDays = db->getStreakRunEndingAt(day, rule);
            if (lostDays == 0)
                lostDays = db->getStreakRunEndingAt(day.addDays(-1), rule);
            db->resolveStreakAutoSave(pending.savedDate, false);
            autoConsecutive = 0;
            failure = true;
            failedDebtDate = pending.savedDate;
            failedDebtUnit = pending.unit;
            failedRequired = pending.baseAmount + pending.debtAmount;
            return DayCycle::Break;
        };
        auto failBreak = [&]() -> DayCycle {
            chainAtEnd = autoConsecutive;
            if (!db->stampStreakDays(watermark.addDays(1), day, rule))
                return DayCycle::Abort;
            lostDays = db->getStreakRunEndingAt(day.addDays(-1), rule);
            autoConsecutive = 0;
            streakBroken = true;
            return DayCycle::Break;
        };
        auto insertAutoSave = [&](const StreakDayDecision& decision) {
            if (rule.timeMode) {
                return db->insertStreakAutoSave(day, QStringLiteral("seconds"), rule.targetSeconds,
                    std::max(0.0, decision.required - rule.targetSeconds), decision.target);
            }
            return db->insertStreakAutoSave(day, QStringLiteral("videos"), 1.0,
                decision.required - 1.0, decision.target);
        };

        // A failed database step narrows the remaining save options so re-deciding lands on
        // the branch the original chain would try next.
        StreakChainSettings active = chainSettings;
        for (;;) {
            const bool freezeForDebt = active.freezeConsumeFirst && active.freezeEnabled
                && active.freezeMaxStock > 0 && input.freezeStock > 0;
            const StreakDayDecision decision = decideStreakDay(active, input);
            switch (decision.action) {
            case StreakDayAction::DebtPaid:
                db->resolveStreakAutoSave(pending.savedDate, true);
                debtsPaid++;
                autoConsecutive = 0;
                return DayCycle::Next;
            case StreakDayAction::LapseDebt:
                db->resolveStreakAutoSave(pending.savedDate, false);
                autoConsecutive = 0;
                return DayCycle::Next;
            case StreakDayAction::FreezeForDebt:
                if (db->consumeStreakFreeze(pending.savedDate)) {
                    freezesUsed++;
                    freezeStock--;
                    autoConsecutive = 0;
                    // The freeze took the borrowed day over; this day still needs its own save.
                    input.pendingDebt = false;
                    input.autoConsecutive = 0;
                    input.freezeStock = freezeStock;
                    continue;
                }
                if (!freezeForDebt)
                    return failDebt();
                // The first-choice freeze could not be spent; the chain, else the break.
                input.freezeStock = 0;
                input.autoConsecutive = autoConsecutive;
                continue;
            case StreakDayAction::ChainAutoSave: {
                if (!db->db.transaction()) {
                    if (freezeForDebtEligible)
                        return failDebt();
                    if (gapCoverable && freezeStock > 0 && db->consumeStreakFreeze(pending.savedDate)) {
                        freezesUsed++;
                        freezeStock--;
                        autoConsecutive = 0;
                        input.pendingDebt = false;
                        input.autoConsecutive = 0;
                        input.freezeStock = freezeStock;
                        continue;
                    }
                    return failDebt();
                }
                const bool wrote = insertAutoSave(decision);
                const bool saved = wrote || db->isStreakDaySaved(day);
                const bool applied = saved && db->applyStreakAutoSave(pending.savedDate);
                if (applied && db->db.commit()) {
                    autoDays++;
                    autoConsecutive++;
                    return DayCycle::Next;
                }
                // A commit that failed must not advance the chain; roll back and let the
                // day's own save decision take over.
                db->db.rollback();
                if (qMainApp && qMainApp->logger) {
                    qMainApp->logger->log(
                        QStringLiteral("Streak chain write rolled back for %1")
                            .arg(day.toString(QStringLiteral("yyyy-MM-dd"))),
                        "Stats");
                }
                input.pendingDebt = false;
                input.autoConsecutive = autoConsecutive;
                input.freezeStock = freezeStock;
                active = chainSettings;
                continue;
            }
            case StreakDayAction::None:
            case StreakDayAction::Lapse:
                autoConsecutive = 0;
                return DayCycle::Next;
            case StreakDayAction::SkipExistingSave:
                if (existingSave.first == QStringLiteral("auto")) {
                    if (existingSave.second == QStringLiteral("paid"))
                        autoConsecutive = 0;
                    else
                        autoConsecutive++;
                } else {
                    autoConsecutive = 0;
                }
                return DayCycle::Next;
            case StreakDayAction::FreezeDay:
                if (db->consumeStreakFreeze(day)) {
                    freezesUsed++;
                    freezeDays++;
                    freezeStock--;
                    autoConsecutive = 0;
                    return DayCycle::Next;
                }
                if (freezeForDebt) {
                    // The freeze-first slot failed; the auto slot is next, then a plain freeze.
                    active.freezeConsumeFirst = false;
                    input.freezeStock = freezeStock;
                    input.autoConsecutive = autoConsecutive;
                    continue;
                }
                return failBreak();
            case StreakDayAction::AutoSaveDay:
                if (insertAutoSave(decision)) {
                    autoDays++;
                    autoConsecutive++;
                    return DayCycle::Next;
                }
                // Only the freeze fallback is left once the auto save write failed.
                active.autoEnabled = false;
                active.freezeConsumeFirst = false;
                input.freezeStock = freezeStock;
                input.autoConsecutive = autoConsecutive;
                continue;
            case StreakDayAction::BreakDebt:
                return failDebt();
            case StreakDayAction::Break:
                return failBreak();
            }
        }
    };

    for (QDate day = watermark.addDays(1); day <= yesterday; day = day.addDays(1)) {
        const DayCycle outcome = runDay(day);
        if (outcome == DayCycle::Abort)
            return;
        if (outcome == DayCycle::Break)
            break;
    }

    // The loop stops at a break, so the days it never reached are logged here.
    if (!db->stampStreakDays(watermark.addDays(1), yesterday, rule))
        return;

    // One atomic end-of-run state: a crash between the watermark and the chain counter
    // would either suppress the replay or leave the chain one slot too generous.
    const bool endStateTransaction = db->db.transaction();
    db->setMainInfoValue("streak_last_processed_date", "ALL", yesterday.toString("yyyy-MM-dd"));
    db->setMainInfoValue("streak_auto_save_consecutive", "ALL", QString::number(autoConsecutive));
    db->setMainInfoValue("streak_freeze_consecutive", "ALL", QString::number(freezeConsecutive));
    if (endStateTransaction && !db->db.commit())
        db->db.rollback();
    this->streakReconcileDate = today;

    const int daysCovered = freezeDays + autoDays;
    if ((daysCovered > 0 || freezesUsed > 0 || debtsPaid > 0 || failure || streakBroken)
        && config->get_bool("notification_streak_saved_enabled")) {
        const WatchStreak streak = db->getWatchStreak(rule);
        const StreakSaveInfo info = this->getStreakSaveInfo();
        const int streakDays = streak.currentStreak;
        // A broken chain is already reset in the database, so report where it stopped.
        const int chainUsed = qMax(1, info.autoSaveConsecutive > 0 ? info.autoSaveConsecutive : chainAtEnd);
        const int chainMax = info.autoSaveMaxConsecutive;
        const int chainShown = chainMax > 0 ? qMin(chainUsed, chainMax) : chainUsed;
        const QString chainLine = (chainMax > 0)
            ? QStringLiteral("%1 of %2 consecutive auto saves used.").arg(chainShown).arg(chainMax)
            : QStringLiteral("%1 consecutive auto saves used.").arg(chainShown);
        auto pluralCount = [](int n, const QString& singular, const QString& many) {
            return n == 1 ? singular : many.arg(n);
        };

        const int endedDays = lostDays > 0 ? lostDays : streakDays;

        if (failure) {
            QString body = QStringLiteral(
                "Your %1-day streak ended.\nThe %2 debt from %3 wasn't met.")
                .arg(endedDays)
                .arg(utils::formatStreakAmount(failedRequired, failedDebtUnit))
                .arg(failedDebtDate.toString(QStringLiteral("d MMM")));
            body += QStringLiteral("\n") + ((chainMax > 0 && chainUsed >= chainMax)
                ? QStringLiteral("All %1 consecutive auto saves were used.").arg(chainMax)
                : QStringLiteral("No auto save or freeze was left to cover it."));
            this->notificationManager->showStreakSaved(QStringLiteral("STREAK ENDED"), body, true);
        } else if (streakBroken) {
            QString body = QStringLiteral("Your %1-day streak ended.\nA missed or short day couldn't be saved.").arg(endedDays);
            if (daysCovered > 0)
                body += QStringLiteral("\n%1 day(s) earlier in the gap were covered.").arg(daysCovered);
            if (!saveEnabled)
                body += QStringLiteral("\nStreak saves were off.");
            else if (!gapCoverable)
                body += QStringLiteral("\nThe gap needed %1 day(s) of saves; only %2 were available "
                    "(%3 auto save slot(s), %4 freeze(s)).")
                    .arg(daysToCover).arg(daysCoverable).arg(slotsLeft).arg(freezeStockAtStart);
            else if (chainMax > 0 && chainUsed >= chainMax)
                body += QStringLiteral("\nAll %1 consecutive auto saves were used.").arg(chainMax);
            else
                body += QStringLiteral("\nNo freezes were left.");
            this->notificationManager->showStreakSaved(QStringLiteral("STREAK ENDED"), body, true);
        } else if (!info.debtUnit.isEmpty() && info.debtAmount > 0.0) {
            const QString requirement = info.debtCredited > 0.0
                ? QStringLiteral("%1 (%2)")
                    .arg(utils::formatStreakAmount(info.storedRequired, info.debtUnit))
                    .arg(utils::formatStreakProgress(info.debtCredited, info.debtTarget, info.debtUnit))
                : utils::formatStreakRequirement(info.debtBaseAmount, info.debtAmount, info.debtUnit);
            QString body = QStringLiteral(
                "You fell short on %1.\nYour %2-day streak is on borrowed time.\nToday needs %3.\n%4")
                .arg(pluralCount(chainUsed, QStringLiteral("1 day"), QStringLiteral("%1 days")))
                .arg(streakDays)
                .arg(requirement)
                .arg(chainLine);
            if (chainMax > 0) {
                const int left = qMax(0, chainMax - chainUsed);
                const bool freezeLeft = info.freezeEnabled && info.freezeStock > 0;
                if (left > 0)
                    body += QStringLiteral("\n%1 left before a miss ends it.")
                        .arg(pluralCount(left, QStringLiteral("1 auto save"), QStringLiteral("%1 auto saves")));
                else if (freezeLeft)
                    body += QStringLiteral("\nNo auto saves left — the next miss needs a freeze.");
                else
                    body += QStringLiteral("\nNo auto saves left — a miss now ends it.");
            }
            this->notificationManager->showStreakSaved(QStringLiteral("STREAK IN DEBT"), body, true);
        } else if (daysCovered > 0) {
            QString how;
            if (freezeDays > 0 && autoDays > 0)
                how = QStringLiteral("%1 and %2")
                    .arg(pluralCount(freezeDays, QStringLiteral("a freeze"), QStringLiteral("%1 freezes")))
                    .arg(pluralCount(autoDays, QStringLiteral("an auto save"), QStringLiteral("%1 auto saves")));
            else if (freezeDays > 0)
                how = pluralCount(freezeDays, QStringLiteral("a freeze"), QStringLiteral("%1 freezes"));
            else
                how = pluralCount(autoDays, QStringLiteral("an auto save"), QStringLiteral("%1 auto saves"));
            QString body = QStringLiteral("Saved %1 with %2.\n%3-day streak kept.")
                .arg(pluralCount(daysCovered, QStringLiteral("a day"), QStringLiteral("%1 days")))
                .arg(how)
                .arg(streakDays);
            if (freezesUsed > freezeDays)
                body += QStringLiteral("\n%1 freeze(s) also cleared a carried debt.").arg(freezesUsed - freezeDays);
            if (debtsPaid > 0)
                body += QStringLiteral("\nA carried debt was paid too.");
            this->notificationManager->showStreakSaved(QStringLiteral("Streak Saved"), body, false);
        } else if (freezesUsed > 0) {
            this->notificationManager->showStreakSaved(
                QStringLiteral("Streak Saved"),
                QStringLiteral("A freeze cleared the debt from your saved day.\n%1-day streak kept.\nFreezes left: %2.")
                    .arg(streakDays)
                    .arg(info.freezeStock),
                false);
        } else {
            this->notificationManager->showStreakSaved(
                QStringLiteral("Streak Saved"),
                QStringLiteral("The debt from your saved day was paid.\n%1-day streak kept.").arg(streakDays),
                false);
        }
    }
}

void MainWindow::checkStreakAtRisk(double watchedTodaySec, int videosToday)
{
    const QDate today = QDate::currentDate();
    const QTime now = QTime::currentTime();

    // A new day resets the final-hour transition flag.
    if (this->lastStreakRiskNotifiedDate != today)
        this->lastStreakRiskWasFinalHour = false;

    const StreakSaveInfo info = this->getStreakSaveInfo();
    const bool debtPending = !info.debtUnit.isEmpty() && info.debtAmount > 0.0;

    const bool baseQualifies = info.timeMode
        ? (watchedTodaySec >= info.effectiveTargetSeconds)
        : (videosToday >= info.effectiveTargetVideos);
    bool storedQualifies = true;
    if (debtPending) {
        storedQualifies = (info.debtUnit == QStringLiteral("videos"))
            ? (videosToday >= static_cast<int>(std::lround(info.storedRequired)))
            : (watchedTodaySec >= info.storedRequired);
    }
    if (baseQualifies && storedQualifies)
        return;

    const int cutoffHour = this->App->config->get("streak_at_risk_cutoff_hour").toInt();
    if (now.hour() < cutoffHour)
        return; // not late enough yet

    const int finalHour = std::max(cutoffHour, this->App->config->get("streak_debt_final_hour").toInt());
    const bool isFinalHour = debtPending && now.hour() >= finalHour;

    // Already notified today — apply the debt-day re-fire or the once-per-day rule.
    if (this->lastStreakRiskNotifiedDate == today) {
        const bool enteringFinalHour = isFinalHour && !this->lastStreakRiskWasFinalHour;
        if (!enteringFinalHour) {
            int refireMin = debtPending
                ? this->App->config->get("streak_debt_refire_minutes").toInt()
                : this->App->config->get("streak_at_risk_refire_minutes").toInt();
            if (debtPending && refireMin <= 0)
                refireMin = this->App->config->get("streak_at_risk_refire_minutes").toInt();
            if (refireMin <= 0 || !this->lastStreakRiskNotifiedTime.isValid())
                return;
            const int elapsedMin = this->lastStreakRiskNotifiedTime.secsTo(now) / 60;
            if (elapsedMin < refireMin)
                return;
        }
    }

    const WatchStreak streak = this->App->db->getWatchStreak(this->currentStreakRule());
    const int minDays = this->App->config->get("streak_at_risk_min_days").toInt();
    if (streak.currentStreak < minDays)
        return;

    this->lastStreakRiskNotifiedDate = today;
    this->lastStreakRiskNotifiedTime = now;
    this->lastStreakRiskWasFinalHour = isFinalHour;

    if (debtPending) {
        const double baseAtSave = info.storedRequired - info.debtAmount;
        const QString requirement = info.debtCredited > 0.0
            ? QStringLiteral("%1 (%2)")
                .arg(utils::formatStreakAmount(info.storedRequired, info.debtUnit))
                .arg(utils::formatStreakProgress(info.debtCredited, info.debtTarget, info.debtUnit))
            : utils::formatStreakRequirement(baseAtSave, info.debtAmount, info.debtUnit);
        const double remainingAmount = (info.debtUnit == QStringLiteral("videos"))
            ? std::max(0.0, static_cast<double>(static_cast<int>(std::lround(info.storedRequired)) - videosToday))
            : std::max(0.0, info.storedRequired - watchedTodaySec);
        const QString remaining = utils::formatStreakAmount(remainingAmount, info.debtUnit);
        const int chainDaysRaw = qMax(1, info.autoSaveConsecutive);
        const int chainDays = info.autoSaveMaxConsecutive > 0
            ? qMin(chainDaysRaw, info.autoSaveMaxConsecutive)
            : chainDaysRaw;
        const bool chainExhausted = info.autoSaveMaxConsecutive > 0
            && chainDays >= info.autoSaveMaxConsecutive;
        const bool savesLeft = (info.autoSaveEnabled && !chainExhausted)
            || (info.freezeEnabled && info.freezeStock > 0);
        QString chainLine;
        if (info.autoSaveMaxConsecutive > 0) {
            const int left = qMax(0, info.autoSaveMaxConsecutive - chainDays);
            chainLine = (left > 0)
                ? QStringLiteral("Day %1 of %2 on auto save — %3 left.")
                    .arg(chainDays).arg(info.autoSaveMaxConsecutive).arg(left)
                : QStringLiteral("Day %1 of %2 on auto save — no auto saves left.")
                    .arg(chainDays).arg(info.autoSaveMaxConsecutive);
        } else {
            chainLine = QStringLiteral("Day %1 on auto save.").arg(chainDays);
        }
        const QString deadline = (savesLeft
            ? QStringLiteral("Your %1-day streak is on borrowed time.")
            : QStringLiteral("Your %1-day streak ends at midnight."))
            .arg(streak.currentStreak);
        const QString consequence = savesLeft
            ? QStringLiteral("Missing it uses a save instead of ending the streak.")
            : QStringLiteral("Nothing is left to save it.");

        QString message;
        QString title;
        if (isFinalHour) {
            const qint64 secondsLeft = QDateTime::currentDateTime().secsTo(
                QDateTime(today.addDays(1), QTime(0, 0)));
            const int minutesLeft = static_cast<int>(std::max<qint64>(0, secondsLeft) / 60);
            title = savesLeft
                ? QStringLiteral("LAST CHANCE — DEBT DUE AT MIDNIGHT")
                : QStringLiteral("LAST CHANCE — STREAK ENDS AT MIDNIGHT");
            message = QStringLiteral("%1\nYou still need %2 (%3).\n%4\n%5 minutes left.\n%6")
                .arg(deadline)
                .arg(remaining)
                .arg(requirement)
                .arg(chainLine)
                .arg(minutesLeft)
                .arg(consequence);
        } else {
            title = QStringLiteral("STREAK DEBT DUE");
            message = QStringLiteral("%1\nToday needs %2.\nYou still need %3.\n%4\n%5")
                .arg(deadline)
                .arg(requirement)
                .arg(remaining)
                .arg(chainLine)
                .arg(consequence);
        }
        this->notificationManager->showStreakAtRisk(title, message, true);
        return;
    }

    QString message;
    if (info.timeMode) {
        message = QStringLiteral("Your %1-day watch streak is at risk today!\nWatch for at least %2 to keep it alive.")
            .arg(streak.currentStreak)
            .arg(utils::formatDurationHuman(info.baseTargetSeconds));
    } else {
        message = QStringLiteral("Your %1-day watch streak is at risk today!\nComplete a video to keep it alive.")
            .arg(streak.currentStreak);
    }
    this->notificationManager->showStreakAtRisk(QStringLiteral("Streak At Risk!"), message, false);
}


void MainWindow::checkPersonalBests(int videosToday, double watchedTodaySec)
{
    // Personal Best: Videos
    int videoStep = qMax(1, this->App->config->get("pb_videos_step").toInt());
    int videoMinThreshold = qMax(1, this->App->config->get("pb_videos_min_threshold").toInt());

    // Always keep the cache up to date — step only controls notification frequency
    if (videosToday > this->previousBestVideos) {
        if (this->previousBestVideos >= videoMinThreshold) {
            int nextMilestone = ((this->previousBestVideos / videoStep) + 1) * videoStep;
            if (videosToday >= nextMilestone) {
                int oldBest = this->previousBestVideos;
                QDate oldDate = this->previousBestVideosDate;
                this->previousBestVideos = videosToday;
                this->previousBestVideosDate = QDate::currentDate();
                QString oldDateStr = oldDate.isValid() ? oldDate.toString("d MMM yyyy") : QStringLiteral("N/A");
                this->notificationManager->showPersonalBest(
                    QString("New Personal Best: Videos!"),
                    QString("You completed %1 videos today — a new record! (Previous best: %2 on %3)")
                        .arg(videosToday)
                        .arg(oldBest)
                        .arg(oldDateStr));
                // No return — continue to check time personal best as well
            }
        }
        this->previousBestVideos = videosToday;
        this->previousBestVideosDate = QDate::currentDate();
    }

    // Personal Best: Time
    int timeStepMin = qMax(1, this->App->config->get("pb_time_step_minutes").toInt());
    int timeMinThresholdMin = qMax(1, this->App->config->get("pb_time_min_threshold_minutes").toInt());
    const int timeMinThresholdSec = timeMinThresholdMin * 60;

    if (watchedTodaySec > this->previousBestTimeSec) {
        if (this->previousBestTimeSec >= timeMinThresholdSec) {
            int stepSec = timeStepMin * 60;
            int nextMilestone = ((static_cast<int>(this->previousBestTimeSec) / stepSec) + 1) * stepSec;
            if (static_cast<int>(watchedTodaySec) >= nextMilestone) {
                double oldBest = this->previousBestTimeSec;
                QDate oldDate = this->previousBestTimeDate;
                this->previousBestTimeSec = watchedTodaySec;
                this->previousBestTimeDate = QDate::currentDate();
                unsigned long todaySecUL = static_cast<unsigned long>(watchedTodaySec);
                QString oldDateStr = oldDate.isValid() ? oldDate.toString("d MMM yyyy") : QStringLiteral("N/A");
                this->notificationManager->showPersonalBest(
                    QString("New Personal Best: Watch Time!"),
                    QString("You watched %1 today — a new record! (Previous best: %2 on %3)")
                        .arg(QString::fromStdString(utils::convert_time_to_text(todaySecUL)))
                        .arg(QString::fromStdString(utils::convert_time_to_text(static_cast<unsigned long>(oldBest))))
                        .arg(oldDateStr));
                return;
            }
        }
        this->previousBestTimeSec = watchedTodaySec;
        this->previousBestTimeDate = QDate::currentDate();
    }
}

void MainWindow::startDailyProgressTimer()
{
    int intervalSec = this->App->config->get("daily_progress_check_interval_seconds").toInt();
    if (intervalSec <= 0) {
        if (this->dailyProgressTimer)
            this->dailyProgressTimer->stop();
        return;
    }

    if (!this->dailyProgressTimer) {
        this->dailyProgressTimer = new QTimer(this);
        connect(this->dailyProgressTimer, &QTimer::timeout, this, &MainWindow::checkDailyProgress);
    }

    this->dailyProgressTimer->start(intervalSec * 1000);
}

void MainWindow::incrementCounterVar(int value) {
    if (value >= 0)
        qMainApp->logger->log(QStringLiteral("Increasing Counter by %1").arg(value), "Stats");
    else
        qMainApp->logger->log(QStringLiteral("Decreasing Counter by %1").arg(value), "Stats");
    int oldval = this->ui.counterLabel->text().toInt();
    this->setCounterVar(oldval + value);
}

void MainWindow::setCounterVar(int value) {
    this->App->db->setMainInfoValue("counterVar", "ALL", QString::number(value));
    this->ui.counterLabel->setText(QString::number(value));
}

int MainWindow::getCounterVar() {
    return this->App->db->getMainInfoValue("counterVar", "ALL", "0").toInt();
}

void MainWindow::initNextButtonMode(customQPushButton* nextbutton) {
    NextVideoModes::Mode mode = this->getNextVideoMode();
    switch (mode) {
        case NextVideoModes::Sequential:
            nextbutton->setText("Next");
            break;
        case NextVideoModes::Random:
            nextbutton->setText("Next (R)");
            break;
        case NextVideoModes::SeriesRandom:
            nextbutton->setText("Next (SR)");
            break;
        default:
            // Default to Sequential if an unexpected value is encountered
            nextbutton->setText("Next");
            break;
    }
}

bool MainWindow::isNextButtonRandom() {
    if (this->App->currentDB == "PLUS") {
        return this->App->config->get_bool("plus_random_next");
    }
    else if (this->App->currentDB == "MINUS") {
        return this->App->config->get_bool("minus_random_next");
    }
    return true;
}

NextVideoModes::Mode MainWindow::getNextVideoMode() {
    // Get the raw string value from config
    QString config_value = this->App->config->get(this->getNextButtonConfigKey());
    
    // Try to convert to integer first to check if it's already using the new system
    bool ok;
    int mode_value = config_value.toInt(&ok);
    
    if (ok && mode_value >= NextVideoModes::Sequential && mode_value <= NextVideoModes::SeriesRandom) {
        // It's already using the new system
        return static_cast<NextVideoModes::Mode>(mode_value);
    } else {
        // It's still using the old boolean system, convert it
        bool is_random = utils::text_to_bool(config_value.toStdString());
        if (is_random) {
            return NextVideoModes::Random;
        } else {
            return NextVideoModes::Sequential;
        }
    }
}

QString MainWindow::getNextButtonConfigKey() {
    if (this->App->currentDB == "PLUS") {
        return "plus_random_next";
    }
    else if (this->App->currentDB == "MINUS") {
        return "minus_random_next";
    }
    return "";
}

void MainWindow::switchNextButtonMode(customQPushButton* nextbutton) {
    QString config_key = this->getNextButtonConfigKey();
    NextVideoModes::Mode current_mode = this->getNextVideoMode();
    
    // Cycle through the modes: Sequential -> Random -> SeriesRandom -> Sequential -> ...
    NextVideoModes::Mode next_mode;
    switch (current_mode) {
        case NextVideoModes::Sequential:
            next_mode = NextVideoModes::Random;
            break;
        case NextVideoModes::Random:
            next_mode = NextVideoModes::SeriesRandom;
            break;
        case NextVideoModes::SeriesRandom:
            next_mode = NextVideoModes::Sequential;
            break;
        default:
            // In case of any unexpected value, default to Sequential
            next_mode = NextVideoModes::Sequential;
            break;
    }
    
    this->App->config->set(config_key, QString::number(static_cast<int>(next_mode)));
    if (nextbutton != this->ui.next_button)
        this->initNextButtonMode(this->ui.next_button);
    this->initNextButtonMode(nextbutton);
    this->App->config->save_config();
    this->updateVideoListRandomProbabilitiesIfVisible();
}

QString MainWindow::getRandomButtonConfigKey() {
    // All - doesnt care about default settings
    // Normal - ignores filter settings but cares about default settings
    // Filtered - uses filter settings
    if (this->App->currentDB == "PLUS") {
        return "plus_get_random_mode";
    }
    else if (this->App->currentDB == "MINUS") {
        return "minus_get_random_mode";
    }
    return "";
}

void MainWindow::initRandomButtonMode(customQPushButton* randombutton) {
    QString config_key = this->getRandomButtonConfigKey();
    if (this->App->config->get(config_key).toInt() == RandomModes::All) {
        randombutton->setText("Get Random (All)");
    }
    else if (this->App->config->get(config_key).toInt() == RandomModes::Filtered) {
        randombutton->setText("Get Random (F)");
    }
    else {
        randombutton->setText("Get Random");
    }
}

void MainWindow::switchRandomButtonMode(customQPushButton* randombutton) {
    QString config_key = this->getRandomButtonConfigKey();
    int mode = this->App->config->get(config_key).toInt();
    if (mode == RandomModes::Normal)
        mode = RandomModes::Filtered;
    else if (mode == RandomModes::Filtered)
        mode = RandomModes::All;
    else
        mode = RandomModes::Normal;
    this->App->config->set(config_key, QString::number(mode));
    if (randombutton != this->ui.random_button) {
        this->initRandomButtonMode(this->ui.random_button);
    }
    this->initRandomButtonMode(randombutton);
    this->App->config->save_config();
}

void MainWindow::updateSortConfig() {
    this->App->config->set("sort_column", ListColumns_reversed[this->ui.videosWidget->header()->sortIndicatorSection()]);
    this->App->config->set("sort_order", sortingDict_reversed[this->ui.videosWidget->header()->sortIndicatorOrder()]);
    this->App->config->save_config();
}



void MainWindow::populateList(bool selectcurrent) {
    Q_UNUSED(selectcurrent);
    QVector<VideoData> rows = this->App->db->getVideosData(this->App->currentDB);
    this->queueBpmCalculation(rows);
    this->videosModel->setRows(std::move(rows));

    QString settings_str = (this->App->currentDB == "PLUS") ? this->App->config->get("headers_plus_visible") : this->App->config->get("headers_minus_visible");
    QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    bool watched_yes = settings_list.contains("watched_yes");
    bool watched_no = settings_list.contains("watched_no");
    bool watched_mixed = settings_list.contains("watched_mixed");
    QString option = this->getWatchedVisibilityOption(watched_yes, watched_no, watched_mixed, this->ui.searchBar->isVisible(), this->ui.visibleOnlyCheckBox->isChecked());
    this->videosProxy->setWatchedOption(option);
    const QString search_text = this->ui.searchBar->isVisible() ? this->old_search : "";
    this->videosProxy->setSearchText(search_text);
    this->updateTotalListLabel();
    this->updateVideoListRandomProbabilitiesIfVisible();
}

void MainWindow::videosWidgetHeaderContextMenu(QPoint point) {
    QString settings_str = QString();
    if (this->App->currentDB == "PLUS")
        settings_str = this->App->config->get("headers_plus_visible");
    else if (this->App->currentDB == "MINUS")
        settings_str = this->App->config->get("headers_minus_visible");
    QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);

    QMenu menu = QMenu(this);
    menu.setAttribute(Qt::WA_DeleteOnClose);
    QAction* author = new QAction("Author", &menu);
    author->setCheckable(true);
    if (settings_list.contains("author"))
        author->setChecked(true);
    menu.addAction(author);
    QAction* name = new QAction("Name", &menu);
    name->setCheckable(true);
    if (settings_list.contains("name"))
        name->setChecked(true);
    menu.addAction(name);
    QAction *path = new QAction("Path", &menu);
    path->setCheckable(true);
    if (settings_list.contains("path"))
        path->setChecked(true);
    menu.addAction(path);
    QAction* bpm = new QAction("BPM", &menu);
    bpm->setCheckable(true);
    if (settings_list.contains("bpm"))
        bpm->setChecked(true);
    menu.addAction(bpm);
    QAction* tags = new QAction("Tags", &menu);
    tags->setCheckable(true);
    if (settings_list.contains("tags"))
        tags->setChecked(true);
    menu.addAction(tags);
    QAction* vid_type = new QAction("Type", &menu);
    vid_type->setCheckable(true);
    if (settings_list.contains("type"))
        vid_type->setChecked(true);
    menu.addAction(vid_type);
    QMenu* watched = new QMenu("Watched", &menu);
    QAction* watched_yes = new QAction("Yes", watched);
    watched_yes->setCheckable(true);
    if (settings_list.contains("watched_yes"))
        watched_yes->setChecked(true);
    QAction* watched_no = new QAction("No", watched);
    watched_no->setCheckable(true);
    if (settings_list.contains("watched_no"))
        watched_no->setChecked(true);
    QAction* watched_mixed = new QAction("Mixed", watched);
    watched_mixed->setCheckable(true);
    if (settings_list.contains("watched_mixed"))
        watched_mixed->setChecked(true);
    watched->addAction(watched_yes);
    watched->addAction(watched_no);
    watched->addAction(watched_mixed);
    menu.addMenu(watched);
    QAction* views = new QAction("Views", &menu);
    views->setCheckable(true);
    if (settings_list.contains("views"))
        views->setChecked(true);
    menu.addAction(views);
    QAction* rating = new QAction("Rating", &menu);
    rating->setCheckable(true);
    if (settings_list.contains("rating"))
        rating->setChecked(true);
    menu.addAction(rating);
    QAction* random_chance = new QAction("Random %", &menu);
    random_chance->setCheckable(true);
    if (settings_list.contains("random%"))
        random_chance->setChecked(true);
    menu.addAction(random_chance);
    QAction* date_created = new QAction("Date Created", &menu);
    date_created->setCheckable(true);
    if (settings_list.contains("date_created"))
        date_created->setChecked(true);
    menu.addAction(date_created);
    QAction* last_watched = new QAction("Last Watched", &menu);
    last_watched->setCheckable(true);
    if (settings_list.contains("last_watched"))
        last_watched->setChecked(true);
    menu.addAction(last_watched);
    QAction *menu_click = menu.exec(this->ui.videosWidget->header()->viewport()->mapToGlobal(point));

    if (menu_click == author) {
        if (utils::hiddenCheck(settings_list) && !author->isChecked())
            settings_list.removeAll("author");
        else
            settings_list.append("author");
    }
    if (menu_click == name) {
        if (utils::hiddenCheck(settings_list) && !name->isChecked())
            settings_list.removeAll("name");
        else
            settings_list.append("name");
    }
    if (menu_click == path) {
        if (utils::hiddenCheck(settings_list) && !path->isChecked())
            settings_list.removeAll("path");
        else
            settings_list.append("path");
    }
    else if (menu_click == bpm) {
        if (utils::hiddenCheck(settings_list) && !bpm->isChecked())
            settings_list.removeAll("bpm");
        else
            settings_list.append("bpm");
    }
    else if (menu_click == tags) {
        if (utils::hiddenCheck(settings_list) && !tags->isChecked())
            settings_list.removeAll("tags");
        else
            settings_list.append("tags");
    }
    else if (menu_click == vid_type) {
        if (utils::hiddenCheck(settings_list) && !vid_type->isChecked())
            settings_list.removeAll("type");
        else
            settings_list.append("type");
    }
    else if (menu_click == watched_yes) {
        if (utils::hiddenCheck(settings_list) && !watched_yes->isChecked())
            settings_list.removeAll("watched_yes");
        else {
            settings_list.removeAll("watched_mixed");
            settings_list.append("watched_yes");
        }
    }
    else if (menu_click == watched_no) {
        if (utils::hiddenCheck(settings_list) && !watched_no->isChecked())
            settings_list.removeAll("watched_no");
        else {
            settings_list.removeAll("watched_mixed");
            settings_list.append("watched_no");
        }
    }
    else if (menu_click == watched_mixed) {
        if (!watched_mixed->isChecked()) {
            settings_list.removeAll("watched_mixed");
            settings_list.append("watched_yes");
            settings_list.append("watched_no");
        }
        else {
            settings_list.removeAll("watched_yes");
            settings_list.removeAll("watched_no");
            settings_list.append("watched_mixed");
        }
    }
    else if (menu_click == views) {
        if (utils::hiddenCheck(settings_list) && !views->isChecked())
            settings_list.removeAll("views");
        else
            settings_list.append("views");
    }
    else if (menu_click == rating) {
        if (utils::hiddenCheck(settings_list) && !rating->isChecked())
            settings_list.removeAll("rating");
        else
            settings_list.append("rating");
    }
    else if (menu_click == random_chance) {
        if (utils::hiddenCheck(settings_list) && !random_chance->isChecked())
            settings_list.removeAll("random%");
        else
            settings_list.append("random%");
    }
    else if (menu_click == date_created) {
        if (utils::hiddenCheck(settings_list) && !date_created->isChecked())
            settings_list.removeAll("date_created");
        else
            settings_list.append("date_created");
    }
    else if (menu_click == last_watched) {
        if (utils::hiddenCheck(settings_list) && !last_watched->isChecked())
            settings_list.removeAll("last_watched");
        else
            settings_list.append("last_watched");
    }
    if (menu_click) {
        this->updateHeaderSettings(settings_list);
    }
}

void MainWindow::updateHeaderSettings(QStringList settings) {
    settings.removeDuplicates();
    if (this->App->currentDB == "PLUS")
        this->App->config->set("headers_plus_visible", settings.join(" "));
    else if (this->App->currentDB == "MINUS")
        this->App->config->set("headers_minus_visible", settings.join(" "));
    this->refreshHeadersVisibility();
    this->refreshVisibility();
    if (this->toggleDatesFlag)
        this->toggleDates(false);
    this->App->config->save_config();
}

void MainWindow::videosWidgetContextMenu(QPoint point) {
    const QPersistentModelIndex proxyIndex(this->ui.videosWidget->indexAt(point));
    if (!proxyIndex.isValid()) return;

    const QPersistentModelIndex sourceIndex = this->modelIndexFromFilterIndex(QModelIndex(proxyIndex));
    if (!sourceIndex.isValid()) return;
    const int row = sourceIndex.row();
    const QPersistentModelIndex pathIdx = sourceIndex.sibling(row, ListColumns["PATH_COLUMN"]);
    const int id = pathIdx.data(CustomRoles::id).toInt();
    const QString path = pathIdx.data(Qt::DisplayRole).toString();

    QList<int> selIds = this->selectedIds();

    QMenu menu = QMenu(this);
    QAction* play_video = new QAction("Play", &menu);
    QAction* sync_items = new QAction("Sync Items", &menu);
    menu.addAction(play_video);
    if (selIds.size() > 1) {
        menu.addAction(sync_items);
    }
    QAction* generate_author = new QAction("Generate Author", &menu);
    menu.addAction(generate_author);
    QAction* generate_name = new QAction("Generate Name", &menu);
    menu.addAction(generate_name);
    QAction* generate_thumbnails = new QAction("Generate Thumbnails", &menu);
    menu.addAction(generate_thumbnails);
    QMenu* set_menu = new QMenu("Set", &menu);
    QAction* set_current = new QAction("Set as current", set_menu);
    set_menu->addAction(set_current);
    QAction* author_edit = new QAction("Edit Author", set_menu);
    set_menu->addAction(author_edit);
    QAction* name_edit = new QAction("Edit Name", set_menu);
    set_menu->addAction(name_edit);
    QAction* update_path = new QAction("Update Path", set_menu);
    set_menu->addAction(update_path);
    QAction* tags_edit = new QAction("Edit Tags", set_menu);
    set_menu->addAction(tags_edit);
    QMenu* watched_menu = new QMenu("Set Watched as", &menu);
    QAction* watched_yes = new QAction("Yes", watched_menu);
    QAction* watched_no = new QAction("No", watched_menu);
    watched_menu->addActions({ watched_yes, watched_no });
    set_menu->addMenu(watched_menu);
    QMenu* category_menu = new QMenu("Set Type as", &menu);
    for (QString& type : videoTypes) {
        QAction* new_type = new QAction(type, category_menu);
        category_menu->addAction(new_type);
    }
    set_menu->addMenu(category_menu);
    QMenu* views_menu = new QMenu("Views", &menu);
    QAction* views_edit = new QAction("Edit", views_menu);
    QAction* views_plus = new QAction("Increase by 1", views_menu);
    QAction* views_minus = new QAction("Decrease by 1", views_menu);
    views_menu->addActions({views_edit, views_plus, views_minus });
    set_menu->addMenu(views_menu);
    QMenu* bpm_menu = new QMenu("BPM", &menu);
    QAction* bpm_edit = new QAction("Edit", bpm_menu);
    QAction* bpm_reset = new QAction("Reset", bpm_menu);
    bpm_menu->addActions({ bpm_edit, bpm_reset });
    set_menu->addMenu(bpm_menu);
    menu.addMenu(set_menu);
    QAction* open_location = new QAction("Open file location", &menu);
    menu.addAction(open_location);
    QAction* delete_video = new QAction("Delete", &menu);
    menu.addAction(delete_video);
    if (!selIds.isEmpty()) {
        QMenu* actionsMenu = new QMenu("Actions", &menu);
        actionsMenu->addAction("Calculate BPM", [this, selIds] {
            if (!this->App->BpmManager) return;
            for (int id : selIds) {
                QString path = this->pathById(id);
                if (!path.isEmpty()) {
                    this->App->BpmManager->enqueue_work_front({ id, path });
                }
            }
            this->App->BpmManager->start();
        });
        actionsMenu->addAction("Calculate BPM (Missing)", [this, selIds] {
            if (!this->App->BpmManager) return;
            for (int id : selIds) {
                QPersistentModelIndex idx = this->modelIndexById(id);
                if (idx.isValid()) {
                    double bpm = idx.sibling(idx.row(), ListColumns["BPM_COLUMN"]).data(CustomRoles::bpm).toDouble();
                    if (bpm <= 0) {
                        QString path = this->pathById(id);
                        if (!path.isEmpty()) {
                            this->App->BpmManager->enqueue_work_front({ id, path });
                        }
                    }
                }
            }
            this->App->BpmManager->start();
        });
        menu.addMenu(actionsMenu);
    }

    QAction* menu_click = menu.exec(this->ui.videosWidget->viewport()->mapToGlobal(point));

    if (!menu_click)
        return;

    if (menu_click == play_video)
        this->watchSelected(id, path);
    else if (menu_click == set_current) {
        const QPersistentModelIndex nameIdx = sourceIndex.sibling(row, ListColumns["NAME_COLUMN"]);
        const QPersistentModelIndex authorIdx = sourceIndex.sibling(row, ListColumns["AUTHOR_COLUMN"]);
        const QPersistentModelIndex tagsIdx = sourceIndex.sibling(row, ListColumns["TAGS_COLUMN"]);
        const QString name = nameIdx.data(Qt::DisplayRole).toString();
        const QString author = authorIdx.data(Qt::DisplayRole).toString();
        const QString tags = tagsIdx.data(Qt::DisplayRole).toString();
        this->setCurrentVideo(id, path, name, author, tags);
        this->highlightCurrentItem();
        if (this->App->VW->mainPlayer) {
            this->changePlayerVideo(this->App->VW->mainPlayer, this->ui.currentVideo->path, this->ui.currentVideo->id, this->position);
        }
    }
    else if (menu_click == open_location) {
        utils::openFileExplorer(path);
    }
    else if (menu_click == delete_video)
        this->DeleteDialogButton(selIds);
    else if (menu_click == watched_yes)
        this->setWatched("Yes", selIds);
    else if (menu_click == watched_no)
        this->setWatched("No", selIds);
    else if (menu_click == views_edit) {
        bool ok;
        int old_value = sourceIndex.sibling(row, ListColumns["VIEWS_COLUMN"]).data(Qt::DisplayRole).toInt();
        int i = QInputDialog::getInt(this, "Edit Views",
            "Views", old_value, 0, 2147483647, 1, &ok);
        if (ok)
            this->setViews(i, selIds);
    }
    else if (menu_click == views_plus)
        this->incrementViews(1, selIds);
    else if (menu_click == views_minus)
        this->incrementViews(-1, selIds);
    else if (menu_click == bpm_edit) {
        bool ok;
        double old_value = -1.0;
        QPersistentModelIndex bpmIdx = sourceIndex.sibling(row, ListColumns["BPM_COLUMN"]);
        if (bpmIdx.isValid()) {
             old_value = bpmIdx.data(CustomRoles::bpm).toDouble();
        }
        if (old_value < 0) old_value = 0;
        double i = QInputDialog::getDouble(this, "Edit BPM",
            "BPM", old_value, 0, 10000, 2, &ok);
        if (ok)
            this->setBpm(i, selIds);
    }
    else if (menu_click == bpm_reset) {
        this->setBpm(-1.0, selIds);
    }
    else if (menu_click == generate_author) {
        this->updateAuthors(selIds);
    }
    else if (menu_click == generate_name) {
        this->updateNames(selIds);
    }
    else if (menu_click == generate_thumbnails) {
        for (int sid : selIds) {
            this->thumbnailManager->enqueue_work({ pathById(sid), true, false });
            this->thumbnailManager->start();
        }
    }
    else if (menu_click == author_edit) {
        bool ok;
        QString old_value = sourceIndex.sibling(row, ListColumns["AUTHOR_COLUMN"]).data(Qt::DisplayRole).toString();
        QString a = QInputDialog::getText(this, "Edit Author",
            "Author", QLineEdit::Normal, old_value, &ok);
        if (ok) {
            this->updateAuthors(a, selIds);
        }
    }
    else if (menu_click == name_edit) {
        bool ok;
        QString old_value = sourceIndex.sibling(row, ListColumns["NAME_COLUMN"]).data(Qt::DisplayRole).toString();
        QString a = QInputDialog::getText(this, "Edit Name",
            "Name", QLineEdit::Normal, old_value, &ok);
        if (ok) {
            this->updateNames(a, selIds);
        }
    }
    else if (menu_click == update_path) {
        if (!selIds.isEmpty()) {
            UpdatePathsDialog* dialog = new UpdatePathsDialog(this, this);
            QList<QPair<int, QString>> pairs;
            for (int sid : selIds) pairs.append({ sid, pathById(sid) });
            dialog->addItems(pairs);
            dialog->exec();
            dialog->deleteLater();
        }
    }
    else if (menu_click == tags_edit) {
        this->editTags(selIds, this);
    }
    else if (menu_click == sync_items) {
        QMessageBox msgBox;
        msgBox.setWindowTitle("Sync Items?");
        msgBox.setText("Sync Items?");
        msgBox.setStandardButtons(QMessageBox::Yes);
        msgBox.addButton(QMessageBox::No);
        msgBox.setDefaultButton(QMessageBox::Yes);
        if (msgBox.exec() == QMessageBox::Yes) {
            QList<int> others = selIds;
            others.removeAll(id);
            // Read main values from model
            const QPersistentModelIndex rowIdx(this->videosModel->index(row, 0));
            QString watched = rowIdx.sibling(row, ListColumns["WATCHED_COLUMN"]).data(Qt::DisplayRole).toString();
            QString views = rowIdx.sibling(row, ListColumns["VIEWS_COLUMN"]).data(Qt::DisplayRole).toString();
            double rating = rowIdx.sibling(row, ListColumns["RATING_COLUMN"]).data(CustomRoles::rating).toDouble();
            this->App->db->db.transaction();
            for (int oid : others) {
                this->App->db->updateItem(oid, "", "", "", "", "", "", watched, views, QString::number(rating));
            }
            this->App->db->db.commit();
            this->refreshVideosWidget(false, true);
        }
    }
    else if (menu_click->parent() == category_menu)
        this->setType(menu_click->text(), selIds);
}

VideosTagsDialog* MainWindow::editTags(const QList<int>& ids, QWidget* parent) {
    if (ids.isEmpty())
        return nullptr;
    VideosTagsDialog* dialog = new VideosTagsDialog(ids, this, parent);
    dialog->open();
    connect(dialog, &VideosTagsDialog::finished, this, [this, dialog](int result) {
        if (result == QDialog::Accepted) {
            this->App->db->db.transaction();
            for (const auto& video : dialog->items) {
                const int videoId = video.first;
                QSet<int> tagsIds;
                for (int i = 0; i < dialog->ui.listWidgetAdded->count(); ++i) {
                    const QListWidgetItem* item = dialog->ui.listWidgetAdded->item(i);
                    tagsIds.insert(item->data(Qt::UserRole).value<Tag>().id);
                }
                this->App->db->deleteExtraTags(videoId, tagsIds);
                for (int tagId : tagsIds) {
                    this->App->db->insertTag(videoId, tagId);
                }
            }
            this->App->db->db.commit();
            this->refreshVideosWidget(false, true);
            this->refreshCurrentVideo();
        }
        dialog->deleteLater();
    });
    return dialog;
}

 

 

 

void MainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->accept();
    }
    else {
        e->ignore();
    }
}
void MainWindow::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->setDropAction(Qt::CopyAction);
        e->accept();
    }
    else {
        e->ignore();
    }
}
void MainWindow::dropEvent(QDropEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->setDropAction(Qt::CopyAction);
        e->accept();
        QStringList pathList;
        QWidget* widget = this->childAt(e->pos());
        foreach(const QUrl & url, e->mimeData()->urls()) {
            QString fileName = QDir::toNativeSeparators(url.toLocalFile());
            pathList.append(fileName);
        }
        if (!pathList.isEmpty()) {
            emit fileDropped(pathList,widget);
        }
    }
    else {
        e->ignore();
    }
}

bool MainWindow::event(QEvent* e)
{
    if (e->type() == QEvent::WindowStateChange && this->isMinimized()) {
        // The preview is a separate top-level window; do not leave it floating over the
        // desktop when the main window is minimized.
        this->closePreviewTooltip();
    }
    if (e->type() == QEvent::WindowActivate && this->isActiveWindow()) {
        if (this->intro_played) {
            this->playSpecialSoundEffect();
        }
    }
    if (e->type() == QEvent::Show) {
        // The controller sizes its sheet from its own host on every resize; what this event still
        // does is re-apply the pane order after the first layout pass.
        this->stackMascotPanes();
    }
    if (e->type() == QEvent::Resize) {
        //scale mascots
        QResizeEvent* resizeEvent = static_cast<QResizeEvent*>(e);
        int windowWidth = resizeEvent->size().width();
        int windowHeight = resizeEvent->size().height();
        this->applyMascotWidth(windowWidth, this->App->config->get_double("mascots_width_percent"));
        this->updateBackgroundScrim();
    }
    return QMainWindow::event(e);
}

void MainWindow::applyMascotWidth(int windowWidth, double percent) {
    int width = static_cast<int>(windowWidth * percent / 100.0);
    this->ui.mascotLeftHost->setMinimumWidth(width);
    this->ui.mascotLeftHost->setMaximumWidth(width);
    this->ui.mascotRightHost->setMinimumWidth(width);
    this->ui.mascotRightHost->setMaximumWidth(width);
    // The host only reaches its new width after the layout runs, so the controller is told now;
    // the surface's own resize event settles the final rectangle.
    if (this->mascotController)
        this->mascotController->updateLayout();
}

void MainWindow::playSpecialSoundEffect(bool force_play) {
    if (this->App->config->get_bool("sound_effects_special_on")) {
        if(force_play or not this->special_effects_player->isPlaying())
            this->App->soundPlayer->playSpecialSoundEffect(this->special_effects_player);
    }
}

 

 

void MainWindow::selectItems(QStringList items, bool clear_selection) {
    if (items.isEmpty()) return;
    if (clear_selection && this->ui.videosWidget->selectionModel())
        this->ui.videosWidget->selectionModel()->clearSelection();
    for (const QString& path : items) {
        const QPersistentModelIndex pidx = this->filterProxyIndexByPath(path);
        if (pidx.isValid()) {
            this->ui.videosWidget->selectionModel()->select(pidx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
        }
    }
}

void MainWindow::selectItemsDelayed(QStringList items, bool clear_selection) {
    if (items.isEmpty())
        return;
    QTimer::singleShot(0, [this, items,clear_selection] {
        this->selectItems(items, clear_selection);
    });
}

void MainWindow::setCurrentVideo(int id, QString path, QString name, QString author, QString tags, bool reset_progress) {
    this->ui.currentVideo->setValues(id, path, name, author, tags);
    if (this->videosModel) this->videosModel->setHighlightedPath(path);
    if (reset_progress) {
        if (id >= 0) {
            this->App->db->updateVideoProgress(id, 0.0);
        }
        this->updateProgressBar("0", utils::getVideoDuration(this->ui.currentVideo->path));
    }
    else
        this->updateProgressBar(this->App->db->getVideoProgress(this->ui.currentVideo->id), utils::getVideoDuration(this->ui.currentVideo->path));
    this->App->db->setMainInfoValue("current", this->App->currentDB, path);
    qMainApp->logger->log(QStringLiteral("Setting current Video to \"%1\"").arg(path), "Video",path);
    // One of the pinned mascot sources is the current video, so a new current video is a new source.
    if (this->mascotController)
        this->mascotController->onPinnedSourceChanged();
}

QString MainWindow::getWatchedVisibilityOption(bool watched_yes, bool watched_no, bool watched_mixed, bool search_bar_visible, bool visible_only_checkbox) {
    QString option = "";
    if (search_bar_visible and not visible_only_checkbox)
        option = "All";
    else if (watched_mixed == true)
        option = "Mixed";
    else if ((watched_yes == true) && (watched_no == true))
        option = "All";
    else if (watched_yes == true)
        option = "Yes";
    else if (watched_no == true)
        option = "No";
    else
        option = "All";
    return option;
}

void MainWindow::refreshHeadersVisibility() {
    QString settings_str = QString();
    if(this->App->currentDB == "PLUS")
        settings_str = this->App->config->get("headers_plus_visible");
    else if (this->App->currentDB == "MINUS")
        settings_str = this->App->config->get("headers_minus_visible");
    QStringList settings_list = settings_str.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
    bool watched_yes = settings_list.contains("watched_yes");
    bool watched_no = settings_list.contains("watched_no");
    bool watched_mixed = settings_list.contains("watched_mixed");

    QHeaderView *header = this->ui.videosWidget->header();
    if (settings_list.contains("author"))
        header->setSectionHidden(ListColumns["AUTHOR_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["AUTHOR_COLUMN"], true);
    if (settings_list.contains("name"))
        header->setSectionHidden(ListColumns["NAME_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["NAME_COLUMN"], true);
    if (settings_list.contains("path"))
        header->setSectionHidden(ListColumns["PATH_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["PATH_COLUMN"], true);
    if (settings_list.contains("bpm"))
        header->setSectionHidden(ListColumns["BPM_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["BPM_COLUMN"], true);
    if (settings_list.contains("tags"))
        header->setSectionHidden(ListColumns["TAGS_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["TAGS_COLUMN"], true);
    if (settings_list.contains("type"))
        header->setSectionHidden(ListColumns["TYPE_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["TYPE_COLUMN"], true);
    if (settings_list.contains("views"))
        header->setSectionHidden(ListColumns["VIEWS_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["VIEWS_COLUMN"], true);
    if (settings_list.contains("rating"))
        header->setSectionHidden(ListColumns["RATING_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["RATING_COLUMN"], true);
    if (settings_list.contains("random%")) {
        header->setSectionHidden(ListColumns["RANDOM%_COLUMN"], false);
        this->updateVideoListRandomProbabilitiesIfVisible();
    }
    else
        header->setSectionHidden(ListColumns["RANDOM%_COLUMN"], true);
    if (settings_list.contains("date_created"))
        header->setSectionHidden(ListColumns["DATE_CREATED_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["DATE_CREATED_COLUMN"], true);
    if (settings_list.contains("last_watched"))
        header->setSectionHidden(ListColumns["LAST_WATCHED_COLUMN"], false);
    else
        header->setSectionHidden(ListColumns["LAST_WATCHED_COLUMN"], true);
    if ((watched_yes == false) && (watched_no == false) && (watched_mixed == false))
        header->setSectionHidden(ListColumns["WATCHED_COLUMN"], true);
    else if (watched_yes == true || watched_no == true || watched_mixed == true)
        header->setSectionHidden(ListColumns["WATCHED_COLUMN"], false);
}

void MainWindow::updateTotalListLabel(bool force_update) {
    Q_UNUSED(force_update);
    int all = this->videosModel ? this->videosModel->rowCount() : 0;
    int no = 0;
    if (this->videosModel) {
        for (int r = 0; r < this->videosModel->rowCount(); ++r) {
            const QPersistentModelIndex rowIdx(this->videosModel->index(r, 0));
            if (rowIdx.sibling(r, ListColumns["WATCHED_COLUMN"]).data(Qt::DisplayRole).toString() == "No")
                ++no;
        }
    }
    std::map<std::string, int> values = { {"Yes", all - no }, {"No", no}, {"All", all} };
    this->ui.totalListLabel->setText(QString::number(values["No"]));
    bool updated = false;
    if (this->ui.totalListLabel->progress() != values["No"]) {
        this->ui.totalListLabel->setProgress(values["No"],false);
        updated = true;
    }
    if (this->ui.totalListLabel->maximum() != values["All"]) {
        this->ui.totalListLabel->setMinMax(0, values["All"],false);
        updated = true;
    }
    if (updated)
        this->ui.totalListLabel->update();
}

void MainWindow::changePlayerVideo(QSharedPointer<BasePlayer> player, QString path, int video_id, double position) {
    if (player && watchhistory::isTrackedVideo(player) && player->videoPath() != path && player->activeWatchHistoryRowId > 0) {
        watchhistory::flushPlayer(this->App->db, *player, this->App->VW->currentSessionId(), false, true);
    }
    player->video_id = video_id;
    player->setCategory(this->App->currentDB);
    player->setVideoType(this->App->db->getVideoType(video_id));
    player->setTrackedVideoPath(path);
    player->activeWatchHistoryRowId = -1;
    player->startProgress = this->App->db->getVideoProgress(video_id, "0").toDouble();
    player->changeVideo(path, video_id, position);
    player->resetVideoTiming();
    if (this->finish_dialog) {
        this->finish_dialog->close();
        this->finish_dialog = nullptr;
    }
    this->VideoInfoNotification();
    qMainApp->logger->log(QStringLiteral("Changing Video to \"%1\"").arg(path), "Video", path);
}

void MainWindow::updateVideoListRandomProbabilities() {
    NextVideoSettings next_video_settings = this->getNextVideoSettings();
    QJsonObject random_settings = this->getRandomSettings(next_video_settings.random_mode, next_video_settings.ignore_filters_and_defaults,
        next_video_settings.vid_type_include, next_video_settings.vid_type_exclude);
    NextVideoModes::Mode current_mode = this->getNextVideoMode();
    const QPersistentModelIndex currentSourceIdx = this->modelIndexByPath(this->ui.currentVideo->path);
    QMap<int, long double> probabilities;
    int deterministic_id = -1;
    long double deterministic_value = 0.0L;

    switch (current_mode) {
            case NextVideoModes::Sequential:
                if (this->videosModel) {
                    const int pathCol = ListColumns["PATH_COLUMN"];
                    const int nextRow = this->nextSequentialRow(currentSourceIdx);
                    if (nextRow >= 0) {
                        const QPersistentModelIndex rowIdx(this->videosModel->index(nextRow, 0));
                        deterministic_id = rowIdx.sibling(nextRow, pathCol).data(CustomRoles::id).toInt();
                        deterministic_value = 100.0;
                    }
                }
            break;
        case NextVideoModes::SeriesRandom:
            {
                QString deterministic_path;
                QString current_author;

                if (currentSourceIdx.isValid() && this->videosModel) {
                    const int authorCol = ListColumns["AUTHOR_COLUMN"];
                    const int pathCol = ListColumns["PATH_COLUMN"];

                    const QPersistentModelIndex currentModelIdx(currentSourceIdx);
                    current_author = currentModelIdx.sibling(currentModelIdx.row(), authorCol).data(Qt::DisplayRole).toString();
                    QString current_path = currentModelIdx.sibling(currentModelIdx.row(), pathCol).data(Qt::DisplayRole).toString();
                    if (current_author.isEmpty()) current_author = current_path;

                    QVector<int> author_source_rows = this->authorUnwatchedSourceRows(current_author);
                    int currentSourceRow = currentSourceIdx.row();
                    int nextSourceRow = this->nextAuthorRow(author_source_rows, currentSourceRow);

                    if (nextSourceRow >= 0) {
                        const QPersistentModelIndex rowIdx(this->videosModel->index(nextSourceRow, 0));
                        deterministic_path = rowIdx.sibling(nextSourceRow, pathCol).data(Qt::DisplayRole).toString();
                    }
                }

                if (!deterministic_path.isEmpty()) {
                    QPersistentModelIndex src = this->modelIndexByPath(deterministic_path);
                    if (src.isValid()) {
                        deterministic_id = src.sibling(src.row(), ListColumns["PATH_COLUMN"]).data(CustomRoles::id).toInt();
                        deterministic_value = 100.0;
                    }
                }
                else {
                    QList<VideoWeightedData> items = this->App->db->getVideos(this->App->currentDB, random_settings);
                    QString exclude_author = currentSourceIdx.isValid() ? current_author : "";
                    QMap<QString, AuthorVideoModelData> author_map = this->buildAuthorVideoMap(exclude_author, items);
                    WeightedBiasSettings bias_settings = this->getWeightedBiasSettings();
                    if (!bias_settings.weighted_random_enabled) {
                        bias_settings.bias_general = 0;
                        bias_settings.bias_staleness = 0;
                    }
                    QList<VideoWeightedData> author_weighted_data = this->calculateAuthorWeights(author_map, bias_settings.bias_staleness, bias_settings.staleness_skip_weight);
                    if (!author_weighted_data.isEmpty()) {
                        probabilities = utils::calculateProbabilities(author_weighted_data, bias_settings.bias_views, bias_settings.bias_rating,
                            bias_settings.bias_tags, bias_settings.bias_bpm, bias_settings.bias_general, bias_settings.bias_staleness,
                            bias_settings.no_views_weight, bias_settings.no_rating_weight,
                            bias_settings.no_tags_weight, bias_settings.staleness_skip_weight);
                    }
                }
            }
            break;
        case NextVideoModes::Random:
        default:
            {
                QList<VideoWeightedData> items = this->App->db->getVideos(this->App->currentDB, random_settings);
                WeightedBiasSettings bias_settings = this->getWeightedBiasSettings();
                if (!bias_settings.weighted_random_enabled) {
                    bias_settings.bias_general = 0;
                    bias_settings.bias_staleness = 0;
                }
                probabilities = utils::calculateProbabilities(items, bias_settings.bias_views, bias_settings.bias_rating,
                    bias_settings.bias_tags, bias_settings.bias_bpm, bias_settings.bias_general, bias_settings.bias_staleness,
                    bias_settings.no_views_weight, bias_settings.no_rating_weight,
                    bias_settings.no_tags_weight, bias_settings.staleness_skip_weight);
            }
            break;
    }

    if (!this->videosModel) return;

    if (deterministic_id >= 0) {
        probabilities[deterministic_id] = deterministic_value;
    }

    this->videosModel->setRandomPercentColumn(probabilities);
}

void MainWindow::updateVideoListRandomProbabilitiesIfVisible() {
    if (this->randomProbabilitiesUpdateTimer.isActive()) {
        this->randomProbabilitiesUpdateTimer.stop();
    }
    if (not this->ui.videosWidget->header()->isSectionHidden(ListColumns["RANDOM%_COLUMN"])) {
        this->updateVideoListRandomProbabilities();
    }
}

void MainWindow::scheduleRandomProbabilitiesUpdate() {
    if (this->randomProbabilitiesUpdateTimer.isActive())
        return;
    this->randomProbabilitiesUpdateTimer.start(0);
}

QMap<QString, MainWindow::AuthorVideoModelData> MainWindow::buildAuthorVideoMap(const QString& exclude_author, const QList<VideoWeightedData>& all_videos) const {
    QMap<QString, AuthorVideoModelData> author_map;
    if (!this->videosModel) return author_map;

    // Cache column indices
    const int watchedCol = ListColumns["WATCHED_COLUMN"];
    const int authorCol = ListColumns["AUTHOR_COLUMN"];
    const int pathCol = ListColumns["PATH_COLUMN"];

    // First pass: build author map from all_videos
    for (const VideoWeightedData& video : all_videos) {
        int row = this->videosModel->rowByPath(video.path);
        if (row < 0) continue;

        // Cache the indices to avoid repeated index() calls
        const QPersistentModelIndex watchedIdx(this->videosModel->index(row, watchedCol));
        if (watchedIdx.data(Qt::DisplayRole).toString() != "No") continue;

        const QPersistentModelIndex authorIdx(this->videosModel->index(row, authorCol));
        const QPersistentModelIndex pathIdx(this->videosModel->index(row, pathCol));

        QString author = authorIdx.data(Qt::DisplayRole).toString();
        QString path = pathIdx.data(Qt::DisplayRole).toString();

        if (author.isEmpty()) author = path;
        if (!exclude_author.isEmpty() && author == exclude_author) continue;

        AuthorVideoModelData& data = author_map[author];
        data.author = author;
        data.videos.append(video);
        if (data.firstSourceRow == -1 || row < data.firstSourceRow) {
            data.firstSourceRow = row;
        }
    }

    // Second pass: find first proxy index for each author
    if (this->videosProxy) {
        const int proxyRowCount = this->videosProxy->rowCount();

        for (int proxyRow = 0; proxyRow < proxyRowCount; ++proxyRow) {
            const QPersistentModelIndex watchedIdx(this->videosProxy->index(proxyRow, watchedCol));
            if (watchedIdx.data(Qt::DisplayRole).toString() != "No") continue;

            const QPersistentModelIndex authorIdx(this->videosProxy->index(proxyRow, authorCol));
            const QPersistentModelIndex pathIdx(this->videosProxy->index(proxyRow, pathCol));

            QString author = authorIdx.data(Qt::DisplayRole).toString();
            QString path = pathIdx.data(Qt::DisplayRole).toString();

            if (author.isEmpty()) author = path;

            auto it = author_map.find(author);
            if (it != author_map.end() && !it->firstProxyIndex.isValid()) {
                it->firstProxyIndex = QPersistentModelIndex(this->videosProxy->index(proxyRow, 0));
            }
        }
    }

    // Third pass: set fallback proxy indices
    if (this->videosModel) {
        for (auto it = author_map.begin(); it != author_map.end(); ++it) {
            if (!it->firstProxyIndex.isValid() && it->firstSourceRow >= 0) {
                it->firstProxyIndex = QPersistentModelIndex(this->videosModel->index(it->firstSourceRow, 0));
            }
        }
    }

    return author_map;
}

QList<VideoWeightedData> MainWindow::calculateAuthorWeights(const QMap<QString, AuthorVideoModelData>& author_map, double biasStaleness, double stalenessSkipWeight) const {
    QList<VideoWeightedData> author_weighted_data;
    if (!this->videosModel) return author_weighted_data;

    author_weighted_data.reserve(author_map.size());
    const int pathCol = ListColumns["PATH_COLUMN"];

    // Each video is scored against the pool the authors were built from, then the author takes
    // the mean of his videos' scores. Averaging the final score (skip penalty included) keeps
    // him comparable with the other averaged stats; aggregating one date first would make one
    // recent video or skip speak for the whole back catalogue.
    qint64 minWatch = -1, maxWatch = -1, minSkip = -1, maxSkip = -1;
    for (auto it = author_map.constBegin(); it != author_map.constEnd(); ++it) {
        for (const VideoWeightedData& v : it.value().videos) {
            if (v.lastWatched >= 0) {
                if (minWatch < 0 || v.lastWatched < minWatch) minWatch = v.lastWatched;
                if (maxWatch < 0 || v.lastWatched > maxWatch) maxWatch = v.lastWatched;
            }
            if (v.lastSkipped >= 0) {
                if (minSkip < 0 || v.lastSkipped < minSkip) minSkip = v.lastSkipped;
                if (maxSkip < 0 || v.lastSkipped > maxSkip) maxSkip = v.lastSkipped;
            }
        }
    }

    for (auto it = author_map.constBegin(); it != author_map.constEnd(); ++it) {
        const AuthorVideoModelData& data = it.value();
        if (data.videos.isEmpty()) continue;

        QPersistentModelIndex idx = modelIndexFromAny(data.firstProxyIndex);
        if ((!idx.isValid() || idx.model() != this->videosModel) && data.firstSourceRow >= 0) {
            idx = QPersistentModelIndex(this->videosModel->index(data.firstSourceRow, 0));
        }
        if (!idx.isValid() || idx.model() != this->videosModel) continue;

        // Aggregate stats in single pass
        double total_views = 0, total_rating = 0, total_tags = 0, total_bpm = 0;
        long double total_staleness = 0.0L;
        const int count = data.videos.size();

        for (const VideoWeightedData& v : data.videos) {
            total_views += v.views;
            total_rating += v.rating;
            total_tags += v.tagsWeight;
            total_bpm += v.bpm;
            total_staleness += utils::stalenessScore(v.lastWatched, v.lastSkipped,
                                                    minWatch, maxWatch, minSkip, maxSkip,
                                                    stalenessSkipWeight, biasStaleness);
        }

        // Build result with cached pathIdx
        const QPersistentModelIndex pathIdx = idx.sibling(idx.row(), pathCol);

        VideoWeightedData author_data;
        author_data.id = pathIdx.data(CustomRoles::id).toInt();
        author_data.path = pathIdx.data(Qt::DisplayRole).toString();
        author_data.views = count ? total_views / count : 0.0;
        author_data.rating = count ? total_rating / count : 0.0;
        author_data.tagsWeight = count ? total_tags / count : 0.0;
        author_data.bpm = count ? total_bpm / count : 0.0;
        author_data.stalenessScore = count ? static_cast<double>(total_staleness / count) : 0.0;

        author_weighted_data.append(author_data);
    }

    return author_weighted_data;
}

QVector<int> MainWindow::authorUnwatchedRows(const QString& authorOrPath) const {
    QVector<int> rows;
    if (!this->videosProxy) return rows;

    // Cache column indices
    const int watchedCol = ListColumns["WATCHED_COLUMN"];
    const int authorCol = ListColumns["AUTHOR_COLUMN"];
    const int pathCol = ListColumns["PATH_COLUMN"];
    const int rowCount = this->videosProxy->rowCount();

    // Pre-allocate reasonable capacity
    rows.reserve(rowCount / 10); // Estimate 10% might match

    for (int r = 0; r < rowCount; ++r) {
        const QPersistentModelIndex watchedIdx(this->videosProxy->index(r, watchedCol));
        if (watchedIdx.data(Qt::DisplayRole).toString() != "No")
            continue;

        const QPersistentModelIndex authorIdx(this->videosProxy->index(r, authorCol));
        const QPersistentModelIndex pathIdx(this->videosProxy->index(r, pathCol));

        QString author = authorIdx.data(Qt::DisplayRole).toString();
        QString path = pathIdx.data(Qt::DisplayRole).toString();

        if (author.isEmpty()) author = path;
        if (author == authorOrPath) {
            rows.append(r);
        }
    }

    return rows;
}

QVector<int> MainWindow::authorUnwatchedSourceRows(const QString& authorOrPath) const {
    QVector<int> source_rows;
    if (!this->videosModel) return source_rows;

    const int watchedCol = ListColumns["WATCHED_COLUMN"];
    const int authorCol = ListColumns["AUTHOR_COLUMN"];
    const int pathCol = ListColumns["PATH_COLUMN"];

    if (this->videosSortProxy) {
        const int proxyRowCount = this->videosSortProxy->rowCount();
        source_rows.reserve(proxyRowCount / 10);
        for (int proxyRow = 0; proxyRow < proxyRowCount; ++proxyRow) {
            const QPersistentModelIndex sortIdx(this->videosSortProxy->index(proxyRow, 0));
            const QPersistentModelIndex srcIdx = modelIndexFromSortIndex(sortIdx);
            if (!srcIdx.isValid()) continue;

            const int row = srcIdx.row();
            const QPersistentModelIndex watchedIdx = srcIdx.sibling(row, watchedCol);
            if (watchedIdx.data(Qt::DisplayRole).toString() != "No") continue;

            const QPersistentModelIndex authorIdx = srcIdx.sibling(row, authorCol);
            const QPersistentModelIndex pathIdx = srcIdx.sibling(row, pathCol);

            QString author = authorIdx.data(Qt::DisplayRole).toString();
            const QString path = pathIdx.data(Qt::DisplayRole).toString();
            if (author.isEmpty()) author = path;
            if (author == authorOrPath) {
                source_rows.append(srcIdx.row());
            }
        }
        return source_rows;
    }

    const int sourceRowCount = this->videosModel->rowCount();
    source_rows.reserve(sourceRowCount / 10);
    for (int r = 0; r < sourceRowCount; ++r) {
        const QPersistentModelIndex watchedIdx(this->videosModel->index(r, watchedCol));
        if (watchedIdx.data(Qt::DisplayRole).toString() != "No") continue;

        const QPersistentModelIndex authorIdx(this->videosModel->index(r, authorCol));
        const QPersistentModelIndex pathIdx(this->videosModel->index(r, pathCol));
        QString author = authorIdx.data(Qt::DisplayRole).toString();
        const QString path = pathIdx.data(Qt::DisplayRole).toString();
        if (author.isEmpty()) author = path;
        if (author == authorOrPath) {
            source_rows.append(r);
        }
    }

    return source_rows;
}

int MainWindow::nextAuthorRow(const QVector<int>& rows, int currentRow) const {
    if (rows.isEmpty()) return -1;

    int idx = rows.indexOf(currentRow);

    if (idx == -1) {
        // Current row not in list (possibly filtered out)
        // Find the first row that comes AFTER currentRow
        for (int i = 0; i < rows.size(); ++i) {
            if (rows[i] > currentRow) {
                return rows[i];
            }
        }
        // If no row after current, wrap to first
        return rows.first();
    }

    // Current row is in list, get next one
    if (idx + 1 < rows.size()) return rows[idx + 1];
    if (rows.size() > 1) return rows.first();
    return -1;
}

MainWindow::~MainWindow()
{
    if (this->dailyProgressTimer)
        this->dailyProgressTimer->stop();
    this->animatedIcon->running = false;
    this->animatedIcon->quit();
    this->animatedIcon->deleteLater();
    this->search_completer->deleteLater();
    this->thumbnailManager->deleteLater();
    delete this->notificationManager;
    delete this->active;
    delete this->inactive;
    delete this->halfactive;
}
