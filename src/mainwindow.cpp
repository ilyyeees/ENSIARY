#include "mainwindow.h"
#include "services/library_manager.h"
#include "services/persistence_service.h"
#include "models/resource.h"
#include "models/book.h"
#include "models/article.h"
#include "models/user.h"
#include "models/loan.h"
#include "models/reservation.h"
#include "dialogs/resource_dialog.h"
#include "dialogs/user_dialog.h"
#include "dialogs/user_loans_dialog.h"
#include "dialogs/reservation_management_dialog.h"
#include <QApplication>
#include <QCoreApplication>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QSplitter>
#include <QHeaderView>
#include <QMessageBox>
#include <QInputDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDateEdit>
#include <QSpinBox>
#include <QCheckBox>
#include <QAction>
#include <QCloseEvent>
#include <QDateTime>
#include <QSignalBlocker>
#include <QDebug>
#include <algorithm>
MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent),
      m_selectedResourceId(""),
      m_selectedUserId(""),
      m_selectedLoanId(""),
      m_isDirty(false),
      m_isLoading(false) {
    m_libraryManager = std::make_unique<LibraryManager>(this);
    m_persistenceService = std::make_unique<PersistenceService>();
    setupUI();
    setupConnections();
    setupTimer();
    loadData();
    setWindowTitle("ENSIARY - Library Management System[*]");
    setWindowIcon(QIcon(":/icon.png"));
    resize(1200, 800);
}
MainWindow::~MainWindow() {
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if (!m_isDirty) {
        event->accept();
        return;
    }

    QMessageBox dialog(QMessageBox::Question,
                       tr("Unsaved Changes"),
                       tr("ENSIARY has unsaved changes. What would you like to do?"),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                       this);
    dialog.setDefaultButton(QMessageBox::Save);
    dialog.setEscapeButton(QMessageBox::Cancel);
    const auto choice = static_cast<QMessageBox::StandardButton>(dialog.exec());
    if (choice == QMessageBox::Save) {
        if (saveData()) {
            event->accept();
        } else {
            event->ignore();
        }
    } else if (choice == QMessageBox::Discard) {
        event->accept();
    } else {
        event->ignore();
    }
}
void MainWindow::setupUI() {
    QString styleSheet = R"(
        QMainWindow {
            background-color: #f1f5f9;
            color: #0f172a;
        }
        QTabWidget::pane {
            border: 1px solid #cbd5e1;
            background-color: #ffffff;
            border-radius: 8px;
        }
        QTabBar::tab {
            background-color: #e2e8f0;
            color: #334155;
            padding: 12px 20px;
            margin: 2px;
            border-radius: 6px;
            font-weight: bold;
            min-width: 120px;
        }
        QTabBar::tab:selected {
            background-color: #0f766e;
            color: #ffffff;
            font-weight: bold;
        }
        QTabBar::tab:hover:!selected {
            background-color: #ccfbf1;
            color: #115e59;
        }
        QTableWidget {
            background-color: #ffffff;
            alternate-background-color: #f8fafc;
            selection-background-color: #0f766e;
            selection-color: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 8px;
            gridline-color: #d1d5db;
            font-size: 12px;
            color: #0f172a;
        }
        QTableWidget::item {
            color: #0f172a;
            padding: 8px;
        }
        QTableWidget::item:selected {
            background-color: #0f766e;
            color: #ffffff;
        }
        QTableWidget::item:alternate {
            background-color: #f8fafc;
            color: #0f172a;
        }
        QHeaderView::section {
            background-color: #16324f;
            color: #ffffff;
            padding: 10px;
            border: 1px solid #254b6e;
            font-weight: bold;
            font-size: 13px;
        }
        QPushButton {
            background-color: #0f766e;
            color: #ffffff;
            border: none;
            padding: 10px 20px;
            border-radius: 6px;
            font-weight: bold;
            font-size: 12px;
            min-height: 30px;
        }
        QPushButton:hover {
            background-color: #115e59;
        }
        QPushButton:pressed {
            background-color: #134e4a;
        }
        QPushButton:disabled {
            background-color: #e2e8f0;
            color: #64748b;
        }
        QPushButton#destructiveButton {
            background-color: #b91c1c;
        }
        QPushButton#destructiveButton:hover {
            background-color: #991b1b;
        }
        QPushButton#destructiveButton:disabled {
            background-color: #e2e8f0;
            color: #64748b;
        }
        QGroupBox {
            font-weight: bold;
            font-size: 14px;
            color: #16324f;
            border: 1px solid #cbd5e1;
            border-radius: 8px;
            margin-top: 10px;
            padding-top: 10px;
            background-color: #fefefe;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 10px;
            padding: 0 10px 0 10px;
            color: #16324f;
            background-color: #f1f5f9;
            border-radius: 4px;
        }
        QLabel {
            color: #334155;
            font-size: 12px;
        }
        QLineEdit, QSpinBox, QDateEdit, QComboBox {
            background-color: #ffffff;
            border: 2px solid #d1d5db;
            border-radius: 4px;
            padding: 8px;
            font-size: 12px;
            color: #0f172a;
        }
        QLineEdit:focus, QSpinBox:focus, QDateEdit:focus, QComboBox:focus {
            border-color: #0f766e;
            outline: none;
        }
        QComboBox::drop-down {
            border-left: 1px solid #d1d5db;
            background-color: #0f766e;
        }
        QComboBox::down-arrow {
            image: none;
            border-left: 5px solid transparent;
            border-right: 5px solid transparent;
            border-top: 5px solid #ffffff;
        }
        QComboBox QAbstractItemView {
            background-color: #ffffff;
            color: #0f172a;
            selection-background-color: #0f766e;
            selection-color: #ffffff;
            border: 1px solid #cbd5e1;
        }
        QToolBar {
            background-color: #16324f;
            border-bottom: 1px solid #254b6e;
            spacing: 5px;
            padding: 5px;
        }
        QToolButton {
            background-color: #0f766e;
            color: #ffffff;
            border: none;
            border-radius: 4px;
            padding: 8px;
            margin: 2px;
            font-weight: bold;
        }
        QToolButton:hover {
            background-color: #115e59;
        }
        QMenuBar {
            background-color: #16324f;
            color: #ffffff;
            font-weight: bold;
        }
        QMenuBar::item {
            background-color: transparent;
            padding: 8px 16px;
        }
        QMenuBar::item:selected {
            background-color: #0f766e;
            border-radius: 4px;
        }
        QMenu {
            background-color: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            color: #0f172a;
        }
        QMenu::item {
            padding: 8px 16px;
        }
        QMenu::item:selected {
            background-color: #ccfbf1;
        }
        QStatusBar {
            background-color: #16324f;
            color: #ffffff;
            font-weight: bold;
        }
        QScrollBar:vertical {
            background-color: #e5e7eb;
            width: 12px;
            border-radius: 6px;
        }
        QScrollBar::handle:vertical {
            background-color: #64748b;
            border-radius: 6px;
            min-height: 20px;
        }
        QScrollBar::handle:vertical:hover {
            background-color: #475569;
        }
        QDialog {
            background-color: #ffffff;
            color: #0f172a;
        }
        QMessageBox {
            background-color: #ffffff;
            color: #0f172a;
        }
        QMessageBox QPushButton {
            min-width: 80px;
        }
        QListWidget {
            background-color: #ffffff;
            alternate-background-color: #f8fafc;
            selection-background-color: #0f766e;
            selection-color: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 8px;
            font-size: 12px;
            color: #0f172a;
        }
        QListWidget::item {
            color: #0f172a;
            padding: 8px;
            border-bottom: 1px solid #e5e7eb;
        }
        QListWidget::item:selected {
            background-color: #0f766e;
            color: #ffffff;
        }
        QListWidget::item:hover {
            background-color: #ccfbf1;
            color: #115e59;
        }
    )";
    this->setStyleSheet(styleSheet);
    setWindowTitle("ENSIARY - Library Management System[*]");
    setMinimumSize(800, 600);
    resize(1200, 800);
    QWidget* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);
    QVBoxLayout* mainLayout = new QVBoxLayout(centralWidget);
    m_tabWidget = new QTabWidget(this);
    mainLayout->addWidget(m_tabWidget);
    setupResourceTab();
    setupUserTab();
    setupLoanTab();
    setupInfoTab();
    setupMenuBar();
    setupToolBar();
    setupStatusBar();
}
void MainWindow::setupMenuBar() {
    m_menuBar = menuBar();
    QMenu* fileMenu = m_menuBar->addMenu("&File");
    QAction* saveAction = fileMenu->addAction("&Save Data");
    saveAction->setShortcut(QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, &MainWindow::saveData);
    QAction* loadAction = fileMenu->addAction("&Load Data");
    loadAction->setShortcut(QKeySequence::Open);
    connect(loadAction, &QAction::triggered, this, &MainWindow::loadData);
    fileMenu->addSeparator();
    QAction* exitAction = fileMenu->addAction("E&xit");
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);
    QMenu* viewMenu = m_menuBar->addMenu("&View");
    QAction* refreshAction = viewMenu->addAction("&Refresh All");
    refreshAction->setShortcut(QKeySequence::Refresh);
    connect(refreshAction, &QAction::triggered, this, &MainWindow::refreshAllData);    
    QMenu* helpMenu = m_menuBar->addMenu("&Help");
    QAction* aboutAction = helpMenu->addAction("&About");
    connect(aboutAction, &QAction::triggered, [this]() {
        QMessageBox::about(this, "About ENSIARY",
                          QString("ENSIARY Library Management System\n"
                                  "Version %1\n\n"
                                  "A library management desktop application\n"
                                  "built with Qt and modern C++.")
                              .arg(QCoreApplication::applicationVersion()));
    });
}
void MainWindow::setupToolBar() {
    m_toolBar = addToolBar("Main Toolbar");
    QAction* saveToolAction = m_toolBar->addAction("Save");
    connect(saveToolAction, &QAction::triggered, this, &MainWindow::saveData);
    QAction* refreshToolAction = m_toolBar->addAction("Refresh");
    connect(refreshToolAction, &QAction::triggered, this, &MainWindow::refreshAllData);
    m_toolBar->addSeparator();
    QAction* addResourceToolAction = m_toolBar->addAction("Add Resource");
    connect(addResourceToolAction, &QAction::triggered, this, &MainWindow::onAddResourceClicked);
    QAction* addUserToolAction = m_toolBar->addAction("Add User");
    connect(addUserToolAction, &QAction::triggered, this, &MainWindow::onAddUserClicked);
}
void MainWindow::setupStatusBar() {
    m_statusBar = statusBar();
    m_statusBar->showMessage("Ready");
}
void MainWindow::setupResourceTab() {
    m_resourceTab = new QWidget();
    m_tabWidget->addTab(m_resourceTab, "Resource Management");
    QVBoxLayout* layout = new QVBoxLayout(m_resourceTab);
    QGroupBox* searchGroup = new QGroupBox("Search and Filter");
    QHBoxLayout* searchLayout = new QHBoxLayout(searchGroup);
    searchLayout->addWidget(new QLabel("Search:"));
    m_resourceSearchEdit = new QLineEdit();
    m_resourceSearchEdit->setPlaceholderText("Enter title, author, or keywords...");
    m_resourceSearchEdit->setClearButtonEnabled(true);
    searchLayout->addWidget(m_resourceSearchEdit);
    searchLayout->addWidget(new QLabel("Category:"));
    m_resourceCategoryFilter = new QComboBox();
    m_resourceCategoryFilter->addItem("All Categories", -1);
    m_resourceCategoryFilter->addItem("Book", static_cast<int>(Resource::Category::Book));
    m_resourceCategoryFilter->addItem("Article", static_cast<int>(Resource::Category::Article));
    m_resourceCategoryFilter->addItem("Thesis", static_cast<int>(Resource::Category::Thesis));
    m_resourceCategoryFilter->addItem("Digital Content", static_cast<int>(Resource::Category::DigitalContent));
    m_resourceCategoryFilter->addItem("Other", static_cast<int>(Resource::Category::Other));
    searchLayout->addWidget(m_resourceCategoryFilter);
    searchLayout->addWidget(new QLabel("Status:"));
    m_resourceStatusFilter = new QComboBox();
    m_resourceStatusFilter->addItem("All Status", -1);
    m_resourceStatusFilter->addItem("Available", static_cast<int>(Resource::Status::Available));
    m_resourceStatusFilter->addItem("Borrowed", static_cast<int>(Resource::Status::Borrowed));
    m_resourceStatusFilter->addItem("Reserved", static_cast<int>(Resource::Status::Reserved));
    m_resourceStatusFilter->addItem("Maintenance", static_cast<int>(Resource::Status::Maintenance));
    m_resourceStatusFilter->addItem("Lost", static_cast<int>(Resource::Status::Lost));
    searchLayout->addWidget(m_resourceStatusFilter);
    layout->addWidget(searchGroup);
    m_resourceTable = new QTableWidget(m_resourceTab);
    m_resourceTable->setColumnCount(6);
    QStringList headers = {"ID", "Title", "Author", "Year", "Category", "Status"};
    m_resourceTable->setHorizontalHeaderLabels(headers);
    m_resourceTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_resourceTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_resourceTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_resourceTable->setAlternatingRowColors(true);
    m_resourceTable->setSortingEnabled(true);
    m_resourceTable->verticalHeader()->setVisible(false);
    m_resourceTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_resourceTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    layout->addWidget(m_resourceTable);
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    m_addResourceBtn = new QPushButton("Add Resource");
    m_editResourceBtn = new QPushButton("Edit Resource");
    m_removeResourceBtn = new QPushButton("Remove Resource");
    m_removeResourceBtn->setObjectName("destructiveButton");
    m_borrowResourceBtn = new QPushButton("Borrow Resource");
    m_reserveResourceBtn = new QPushButton("Reserve Resource");
    m_refreshResourcesBtn = new QPushButton("Refresh");
    buttonLayout->addWidget(m_addResourceBtn);
    buttonLayout->addWidget(m_editResourceBtn);
    buttonLayout->addWidget(m_removeResourceBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_borrowResourceBtn);
    buttonLayout->addWidget(m_reserveResourceBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_refreshResourcesBtn);
    layout->addLayout(buttonLayout);
    m_editResourceBtn->setEnabled(false);
    m_removeResourceBtn->setEnabled(false);
    m_borrowResourceBtn->setEnabled(false);
    m_reserveResourceBtn->setEnabled(false);
}
void MainWindow::setupUserTab() {
    m_userTab = new QWidget();
    m_tabWidget->addTab(m_userTab, "User Management");
    QVBoxLayout* layout = new QVBoxLayout(m_userTab);
    QGroupBox* searchGroup = new QGroupBox("Search and Filter");
    QHBoxLayout* searchLayout = new QHBoxLayout(searchGroup);
    searchLayout->addWidget(new QLabel("Search:"));
    m_userSearchEdit = new QLineEdit();
    m_userSearchEdit->setPlaceholderText("Enter name, email, or user ID...");
    m_userSearchEdit->setClearButtonEnabled(true);
    searchLayout->addWidget(m_userSearchEdit);
    searchLayout->addWidget(new QLabel("Type:"));
    m_userTypeFilter = new QComboBox();
    m_userTypeFilter->addItem("All Types", -1);
    m_userTypeFilter->addItem("Student", static_cast<int>(User::UserType::Student));    m_userTypeFilter->addItem("Teacher", static_cast<int>(User::UserType::Teacher));
    m_userTypeFilter->addItem("Staff", static_cast<int>(User::UserType::Staff));
    m_userTypeFilter->addItem("Administrator", static_cast<int>(User::UserType::Administrator));
    m_userTypeFilter->addItem("Guest", static_cast<int>(User::UserType::Guest));
    searchLayout->addWidget(m_userTypeFilter);
    searchLayout->addWidget(new QLabel("Status:"));
    m_userStatusFilter = new QComboBox();
    m_userStatusFilter->addItem("All Status", -1);
    m_userStatusFilter->addItem("Active", static_cast<int>(User::Status::Active));
    m_userStatusFilter->addItem("Inactive", static_cast<int>(User::Status::Inactive));
    m_userStatusFilter->addItem("Suspended", static_cast<int>(User::Status::Suspended));
    m_userStatusFilter->addItem("Expired", static_cast<int>(User::Status::Expired));
    searchLayout->addWidget(m_userStatusFilter);
    layout->addWidget(searchGroup);
    m_userTable = new QTableWidget(m_userTab);
    m_userTable->setColumnCount(6);
    QStringList headers = {"ID", "Name", "Email", "Type", "Status", "Loans"};
    m_userTable->setHorizontalHeaderLabels(headers);
    m_userTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_userTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_userTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_userTable->setAlternatingRowColors(true);
    m_userTable->setSortingEnabled(true);
    m_userTable->verticalHeader()->setVisible(false);
    m_userTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_userTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    layout->addWidget(m_userTable);
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    m_addUserBtn = new QPushButton("Add User");
    m_editUserBtn = new QPushButton("Edit User");
    m_removeUserBtn = new QPushButton("Remove User");
    m_removeUserBtn->setObjectName("destructiveButton");
    m_viewUserLoansBtn = new QPushButton("View Loans");
    m_manageReservationsBtn = new QPushButton("Manage Reservations");
    m_refreshUsersBtn = new QPushButton("Refresh");
    buttonLayout->addWidget(m_addUserBtn);
    buttonLayout->addWidget(m_editUserBtn);
    buttonLayout->addWidget(m_removeUserBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_viewUserLoansBtn);
    buttonLayout->addWidget(m_manageReservationsBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_refreshUsersBtn);
    layout->addLayout(buttonLayout);
    m_editUserBtn->setEnabled(false);
    m_removeUserBtn->setEnabled(false);
    m_viewUserLoansBtn->setEnabled(false);
}
void MainWindow::setupLoanTab() {
    m_loanTab = new QWidget();
    m_tabWidget->addTab(m_loanTab, "Loan Management");
    QVBoxLayout* layout = new QVBoxLayout(m_loanTab);
    QSplitter* splitter = new QSplitter(Qt::Vertical);
    QWidget* activeLoansWidget = new QWidget();
    QVBoxLayout* activeLayout = new QVBoxLayout(activeLoansWidget);
    activeLayout->addWidget(new QLabel("Active Loans"));
      m_activeLoanTable = new QTableWidget(activeLoansWidget);
    m_activeLoanTable->setColumnCount(6);
    QStringList activeHeaders = {"Loan ID", "User", "Resource", "Borrow Date", "Due Date", "Status"};
    m_activeLoanTable->setHorizontalHeaderLabels(activeHeaders);
    m_activeLoanTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_activeLoanTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_activeLoanTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_activeLoanTable->setAlternatingRowColors(true);
    m_activeLoanTable->setSortingEnabled(true);
    m_activeLoanTable->verticalHeader()->setVisible(false);
    m_activeLoanTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_activeLoanTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    activeLayout->addWidget(m_activeLoanTable);
    splitter->addWidget(activeLoansWidget);
    QWidget* overdueLoansWidget = new QWidget();
    QVBoxLayout* overdueLayout = new QVBoxLayout(overdueLoansWidget);
    overdueLayout->addWidget(new QLabel("Overdue Loans"));
    m_overdueLoanTable = new QTableWidget(overdueLoansWidget);
    m_overdueLoanTable->setColumnCount(6);
    QStringList overdueHeaders = {"Loan ID", "User", "Resource", "Due Date", "Days Overdue", "Status"};
    m_overdueLoanTable->setHorizontalHeaderLabels(overdueHeaders);
    m_overdueLoanTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_overdueLoanTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_overdueLoanTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_overdueLoanTable->setAlternatingRowColors(true);
    m_overdueLoanTable->setSortingEnabled(true);
    m_overdueLoanTable->verticalHeader()->setVisible(false);
    m_overdueLoanTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_overdueLoanTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    overdueLayout->addWidget(m_overdueLoanTable);
    splitter->addWidget(overdueLoansWidget);
    layout->addWidget(splitter);
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    m_returnBookBtn = new QPushButton("Return Resource");
    m_renewLoanBtn = new QPushButton("Renew Loan");
    m_refreshLoansBtn = new QPushButton("Refresh");
    buttonLayout->addWidget(m_returnBookBtn);
    buttonLayout->addWidget(m_renewLoanBtn);
    buttonLayout->addStretch();
    buttonLayout->addWidget(m_refreshLoansBtn);
    layout->addLayout(buttonLayout);
    m_returnBookBtn->setEnabled(false);
    m_renewLoanBtn->setEnabled(false);
}
void MainWindow::setupInfoTab() {
    m_infoTab = new QWidget();
    m_tabWidget->addTab(m_infoTab, "Library Information");
    QHBoxLayout* mainLayout = new QHBoxLayout(m_infoTab);
    QVBoxLayout* leftLayout = new QVBoxLayout();
    QGroupBox* infoGroup = new QGroupBox("Library Information");
    QVBoxLayout* infoLayout = new QVBoxLayout(infoGroup);
    m_libraryNameLabel = new QLabel();
    m_libraryNameLabel->setStyleSheet("font-size: 16px; font-weight: bold;");
    infoLayout->addWidget(m_libraryNameLabel);
    m_operatingHoursLabel = new QLabel();
    infoLayout->addWidget(m_operatingHoursLabel);
    leftLayout->addWidget(infoGroup);
    QGroupBox* eventsGroup = new QGroupBox("Upcoming Events");
    QVBoxLayout* eventsLayout = new QVBoxLayout(eventsGroup);
    m_upcomingEventsList = new QListWidget();
    eventsLayout->addWidget(m_upcomingEventsList);
    QHBoxLayout* eventButtonLayout = new QHBoxLayout();
    m_addEventBtn = new QPushButton("Add Event");
    m_removeEventBtn = new QPushButton("Remove Event");
    m_removeEventBtn->setObjectName("destructiveButton");
    m_removeEventBtn->setEnabled(false);
    eventButtonLayout->addWidget(m_addEventBtn);
    eventButtonLayout->addWidget(m_removeEventBtn);
    eventButtonLayout->addStretch();
    eventsLayout->addLayout(eventButtonLayout);
    leftLayout->addWidget(eventsGroup);
    mainLayout->addLayout(leftLayout);
    QVBoxLayout* rightLayout = new QVBoxLayout();
    QGroupBox* statsGroup = new QGroupBox("Library Statistics");
    QVBoxLayout* statsLayout = new QVBoxLayout(statsGroup);
    m_statisticsText = new QTextEdit();
    m_statisticsText->setReadOnly(true);
    statsLayout->addWidget(m_statisticsText);
    m_refreshStatsBtn = new QPushButton("Refresh Statistics");
    statsLayout->addWidget(m_refreshStatsBtn);
    rightLayout->addWidget(statsGroup);
    mainLayout->addLayout(rightLayout);
    mainLayout->setStretch(0, 1);
    mainLayout->setStretch(1, 1);
}
void MainWindow::setupConnections() {
    connect(m_resourceSearchEdit, &QLineEdit::textChanged, this, &MainWindow::onResourceSearchChanged);
    connect(m_resourceCategoryFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onResourceFilterChanged);
    connect(m_resourceStatusFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onResourceFilterChanged);
    connect(m_resourceTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onResourceSelectionChanged);
    connect(m_addResourceBtn, &QPushButton::clicked, this, &MainWindow::onAddResourceClicked);
    connect(m_editResourceBtn, &QPushButton::clicked, this, &MainWindow::onEditResourceClicked);
    connect(m_removeResourceBtn, &QPushButton::clicked, this, &MainWindow::onRemoveResourceClicked);
    connect(m_borrowResourceBtn, &QPushButton::clicked, this, &MainWindow::onBorrowResourceClicked);
    connect(m_reserveResourceBtn, &QPushButton::clicked, this, &MainWindow::onReserveResourceClicked);
    connect(m_refreshResourcesBtn, &QPushButton::clicked, this, &MainWindow::onRefreshResourcesClicked);
    connect(m_userSearchEdit, &QLineEdit::textChanged, this, &MainWindow::onUserSearchChanged);
    connect(m_userTypeFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onUserFilterChanged);
    connect(m_userStatusFilter, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &MainWindow::onUserFilterChanged);
    connect(m_userTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onUserSelectionChanged);
    connect(m_addUserBtn, &QPushButton::clicked, this, &MainWindow::onAddUserClicked);
    connect(m_editUserBtn, &QPushButton::clicked, this, &MainWindow::onEditUserClicked);
    connect(m_removeUserBtn, &QPushButton::clicked, this, &MainWindow::onRemoveUserClicked);    connect(m_viewUserLoansBtn, &QPushButton::clicked, this, &MainWindow::onViewUserLoansClicked);
    connect(m_manageReservationsBtn, &QPushButton::clicked, this, &MainWindow::onManageReservationsClicked);
    connect(m_refreshUsersBtn, &QPushButton::clicked, this, &MainWindow::onRefreshUsersClicked);
    connect(m_activeLoanTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onLoanSelectionChanged);
    connect(m_overdueLoanTable, &QTableWidget::itemSelectionChanged, this, &MainWindow::onLoanSelectionChanged);
    connect(m_returnBookBtn, &QPushButton::clicked, this, &MainWindow::onReturnBookClicked);
    connect(m_renewLoanBtn, &QPushButton::clicked, this, &MainWindow::onRenewLoanClicked);
    connect(m_refreshLoansBtn, &QPushButton::clicked, this, &MainWindow::onRefreshLoansClicked);
    connect(m_addEventBtn, &QPushButton::clicked, this, &MainWindow::onAddEventClicked);
    connect(m_removeEventBtn, &QPushButton::clicked, this, &MainWindow::onRemoveEventClicked);
    connect(m_upcomingEventsList, &QListWidget::itemSelectionChanged, this, [this]() {
        m_removeEventBtn->setEnabled(m_upcomingEventsList->currentItem() != nullptr);
    });
    connect(m_refreshStatsBtn, &QPushButton::clicked, this, &MainWindow::onRefreshStatsClicked);
    connect(m_libraryManager.get(), &LibraryManager::resourceAdded, this, &MainWindow::onResourceAdded);
    connect(m_libraryManager.get(), &LibraryManager::resourceRemoved, this, &MainWindow::onResourceRemoved);
    connect(m_libraryManager.get(), &LibraryManager::userAdded, this, &MainWindow::onUserAdded);
    connect(m_libraryManager.get(), &LibraryManager::userRemoved, this, &MainWindow::onUserRemoved);
    connect(m_libraryManager.get(), &LibraryManager::resourceBorrowed, this, &MainWindow::onResourceBorrowed);
    connect(m_libraryManager.get(), &LibraryManager::resourceReturned, this, &MainWindow::onResourceReturned);
    connect(m_libraryManager.get(), &LibraryManager::loanRenewed, this, &MainWindow::onLoanRenewed);    connect(m_libraryManager.get(), &LibraryManager::itemOverdue, this, &MainWindow::onItemOverdue);
    connect(m_libraryManager.get(), &LibraryManager::resourceReserved, this, &MainWindow::onResourceReserved);
    connect(m_libraryManager.get(), &LibraryManager::reservationCancelled, this, &MainWindow::onReservationCancelled);
    connect(m_libraryManager.get(), &LibraryManager::reservationExpired, this, &MainWindow::onReservationExpired);
    connect(m_libraryManager.get(), &LibraryManager::reservedResourceAvailable, this, &MainWindow::onReservedResourceAvailable);
}
void MainWindow::setupTimer() {
    m_refreshTimer = new QTimer(this);
    connect(m_refreshTimer, &QTimer::timeout, this, &MainWindow::onAutoRefresh);
    m_refreshTimer->start(60000); 
}
void MainWindow::onResourceSearchChanged() {
    updateResourceTable();
}
void MainWindow::onResourceFilterChanged() {
    updateResourceTable();
}
void MainWindow::onResourceSelectionChanged() {
    const QModelIndexList selectedRows = m_resourceTable->selectionModel()->selectedRows();
    const bool hasSelection = !selectedRows.isEmpty();
    m_editResourceBtn->setEnabled(hasSelection);
    m_removeResourceBtn->setEnabled(hasSelection);
    if (hasSelection) {
        const int currentRow = selectedRows.first().row();
        QTableWidgetItem* idItem = m_resourceTable->item(currentRow, 0);
        m_selectedResourceId = idItem ? idItem->data(Qt::UserRole).toString() : "";
        if (m_selectedResourceId.isEmpty() && idItem) {
            m_selectedResourceId = idItem->text();
        }
        const Resource* resource = m_libraryManager->findResourceById(m_selectedResourceId);
        const bool canBorrow = resource &&
            (resource->isAvailable() || resource->getStatus() == Resource::Status::Reserved);
        const bool canReserve = resource &&
            (resource->getStatus() == Resource::Status::Borrowed ||
             resource->getStatus() == Resource::Status::Reserved);
        m_borrowResourceBtn->setEnabled(canBorrow);
        m_reserveResourceBtn->setEnabled(canReserve);
    } else {
        m_selectedResourceId.clear();
        m_borrowResourceBtn->setEnabled(false);
        m_reserveResourceBtn->setEnabled(false);
    }
}
void MainWindow::onAddResourceClicked() {
    showAddResourceDialog();
}
void MainWindow::onEditResourceClicked() {
    if (!validateResourceSelection()) return;
    Resource* resource = m_libraryManager->findResourceById(m_selectedResourceId);
    if (resource) {
        showEditResourceDialog(resource);
    }
}
void MainWindow::onRemoveResourceClicked() {
    if (!validateResourceSelection()) return;
    if (confirmAction("Are you sure you want to remove this resource?")) {
        try {
            if (m_libraryManager->removeResource(m_selectedResourceId)) {
                showSuccess("Resource removed successfully!");
                updateResourceTable();
            } else {
                showError("Failed to remove resource.");
            }
        } catch (const std::exception& e) {
            showError(QString("Error removing resource: %1").arg(e.what()));
        }
    }
}
void MainWindow::onBorrowResourceClicked() {
    if (!validateResourceSelection()) return;
    const Resource* resource = m_libraryManager->findResourceById(m_selectedResourceId);
    const QString userId = selectEligibleUser(
        tr("Borrow Resource"),
        resource ? tr("Select the user borrowing '%1':").arg(resource->getTitle())
                 : tr("Select a user:"),
        resource && resource->getStatus() == Resource::Status::Reserved
            ? m_selectedResourceId
            : QString());
    if (!userId.isEmpty()) {
        try {
            QString loanId = m_libraryManager->borrowResource(userId, m_selectedResourceId);
            showSuccess(QString("Resource borrowed successfully! Loan ID: %1").arg(loanId));
            updateResourceTable();
            updateLoanTables();
        } catch (const std::exception& e) {
            showError(QString("Error borrowing resource: %1").arg(e.what()));
        }
    }
}
void MainWindow::onReserveResourceClicked() {
    if (!validateResourceSelection()) {
        return;
    }

    const Resource* resource = m_libraryManager->findResourceById(m_selectedResourceId);
    if (!resource) {
        showError("Selected resource was not found.");
        return;
    }

    if (resource->isAvailable()) {
        QMessageBox::information(this, "Resource Available", 
                                QString("'%1' is currently available for borrowing.\n\n"
                                       "Use 'Borrow Resource' instead of 'Reserve Resource' "
                                       "when the item is available.").arg(resource->getTitle()));
        return;
    }

    const QString userId = selectEligibleUser(
        tr("Reserve Resource"),
        tr("Select the user reserving '%1':").arg(resource->getTitle()));
    if (userId.isEmpty()) {
        return;
    }

    try {
        const QString reservationId = m_libraryManager->reserveResource(userId, m_selectedResourceId);
        if (!reservationId.isEmpty()) {
            showMessage(QString("Reservation created successfully. Reservation ID: %1").arg(reservationId));
            refreshAllData();
        } else {
            QMessageBox::warning(this, "Reservation Failed", "Failed to create reservation.");
        }
    } catch (const LibraryManagerException& e) {
        QMessageBox::information(this, "Reservation Info", e.getMessage());
    } catch (const ReservationException& e) {
        QMessageBox::warning(this, "Reservation Failed", e.getMessage());
    } catch (const std::exception& e) {
        QMessageBox::warning(this, "Error", QString("An error occurred: %1").arg(e.what()));
    }
}
void MainWindow::onRefreshResourcesClicked() {
    updateResourceTable();
    showMessage("Resource list refreshed.");
}
void MainWindow::loadData() {
    if (m_isLoading) {
        return;
    }

    if (m_isDirty) {
        QMessageBox prompt(QMessageBox::Warning,
                           tr("Load Saved Data"),
                           tr("Loading will replace the current unsaved view. Save your changes first?"),
                           QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                           this);
        prompt.setDefaultButton(QMessageBox::Save);
        const auto choice = static_cast<QMessageBox::StandardButton>(prompt.exec());
        if (choice == QMessageBox::Cancel) {
            return;
        }
        if (choice == QMessageBox::Save && !saveData()) {
            return;
        }
    }

    m_isLoading = true;
    const QSignalBlocker managerSignalBlocker(m_libraryManager.get());
    const bool loaded = m_persistenceService->loadLibraryData(*m_libraryManager);
    m_isLoading = false;
    if (loaded) {
        int userCount = m_libraryManager->getTotalUserCount();
        int resourceCount = m_libraryManager->getTotalResourceCount();
        showMessage(QString("Data loaded successfully. Users: %1, Resources: %2").arg(userCount).arg(resourceCount));
        refreshAllData();
        setDirty(false);
        const QString loadWarning = m_persistenceService->getLastWarning();
        if (!loadWarning.isEmpty()) {
            showMessage(tr("Data loaded with a warning: %1").arg(loadWarning), 10000);
        }
    } else {
        const QString detail = m_persistenceService->getLastError();
        showError(detail.isEmpty() ? tr("Saved data could not be loaded.")
                                   : tr("Saved data could not be loaded: %1").arg(detail));
    }
}
bool MainWindow::saveData() {
    if (m_persistenceService->saveLibraryData(*m_libraryManager)) {
        setDirty(false);
        showMessage("Data saved successfully.");
        return true;
    } else {
        showError("Failed to save data: " + m_persistenceService->getLastError());
        return false;
    }
}
void MainWindow::refreshAllData() {
    loadResourceData();
    loadUserData();
    loadLoanData();
    loadLibraryInfo();
    updateStatistics();
}
void MainWindow::loadResourceData() {
    auto resources = m_libraryManager->getAllResources();
    populateResourceTable(resources);
}
void MainWindow::populateResourceTable(const std::vector<Resource*>& resources) {
    const QSignalBlocker blocker(m_resourceTable);
    m_resourceTable->setSortingEnabled(false);
    clearResourceSelection();
    m_resourceTable->setRowCount(static_cast<int>(resources.size()));
    for (size_t i = 0; i < resources.size(); ++i) {
        const Resource* resource = resources[i];
        auto* idItem = new QTableWidgetItem(resource->getId());
        idItem->setData(Qt::UserRole, resource->getId());
        m_resourceTable->setItem(static_cast<int>(i), 0, idItem);
        m_resourceTable->setItem(i, 1, new QTableWidgetItem(resource->getTitle()));
        m_resourceTable->setItem(i, 2, new QTableWidgetItem(resource->getAuthor()));
        m_resourceTable->setItem(i, 3, new QTableWidgetItem(QString::number(resource->getPublicationYear())));
        m_resourceTable->setItem(i, 4, new QTableWidgetItem(Resource::categoryToString(resource->getCategory())));
        m_resourceTable->setItem(i, 5, new QTableWidgetItem(Resource::statusToString(resource->getStatus())));
    }
    m_resourceTable->setSortingEnabled(true);
}
void MainWindow::updateResourceTable() {
    QString searchText = m_resourceSearchEdit->text();
    auto allResources = m_libraryManager->getAllResources();
    std::vector<Resource*> filteredResources;
    for (Resource* resource : allResources) {
        bool matchesSearch = searchText.isEmpty() || 
                           resource->getTitle().contains(searchText, Qt::CaseInsensitive) ||
                           resource->getAuthor().contains(searchText, Qt::CaseInsensitive) ||
                           resource->getDescription().contains(searchText, Qt::CaseInsensitive) ||
                           resource->getDetails().contains(searchText, Qt::CaseInsensitive);
        bool matchesCategory = m_resourceCategoryFilter->currentData().toInt() == -1 ||
                              static_cast<int>(resource->getCategory()) == m_resourceCategoryFilter->currentData().toInt();
        bool matchesStatus = m_resourceStatusFilter->currentData().toInt() == -1 ||
                            static_cast<int>(resource->getStatus()) == m_resourceStatusFilter->currentData().toInt();
        if (matchesSearch && matchesCategory && matchesStatus) {
            filteredResources.push_back(resource);
        }
    }
    populateResourceTable(filteredResources);
}
void MainWindow::loadUserData() {
    auto allUsers = m_libraryManager->getAllUsers();
    std::vector<User*> filteredUsers;
    QString searchText = m_userSearchEdit->text().toLower();
    int userTypeFilter = m_userTypeFilter->currentData().toInt();
    int statusFilter = m_userStatusFilter->currentData().toInt();
    for (User* user : allUsers) {
        bool matchesSearch = true;
        bool matchesTypeFilter = true;
        bool matchesStatusFilter = true;
        if (!searchText.isEmpty()) {
            QString userName = user->getName().toLower();
            QString userEmail = user->getEmail().toLower();
            QString userId = user->getId().toLower();
            matchesSearch = userName.contains(searchText) || 
                           userEmail.contains(searchText) || 
                           userId.contains(searchText);
        }
        if (userTypeFilter != -1) {
            matchesTypeFilter = static_cast<int>(user->getUserType()) == userTypeFilter;
        }
        if (statusFilter != -1) {
            matchesStatusFilter = static_cast<int>(user->getStatus()) == statusFilter;
        }
        if (matchesSearch && matchesTypeFilter && matchesStatusFilter) {
            filteredUsers.push_back(user);
        }
    }
    populateUserTable(filteredUsers);
}
void MainWindow::populateUserTable(const std::vector<User*>& users) {
    const QSignalBlocker blocker(m_userTable);
    m_userTable->setSortingEnabled(false);
    clearUserSelection();
    m_userTable->setRowCount(static_cast<int>(users.size()));
    for (size_t i = 0; i < users.size(); ++i) {
        const User* user = users[i];
        auto* idItem = new QTableWidgetItem(user->getId());
        idItem->setData(Qt::UserRole, user->getId());
        m_userTable->setItem(static_cast<int>(i), 0, idItem);
        m_userTable->setItem(i, 1, new QTableWidgetItem(user->getName()));
        m_userTable->setItem(i, 2, new QTableWidgetItem(user->getEmail()));        m_userTable->setItem(i, 3, new QTableWidgetItem(User::userTypeToString(user->getUserType())));
        m_userTable->setItem(i, 4, new QTableWidgetItem(User::statusToString(user->getStatus())));
        m_userTable->setItem(i, 5, new QTableWidgetItem(QString::number(user->getCurrentLoanCount())));
    }
    m_userTable->setSortingEnabled(true);
}
void MainWindow::loadLoanData() {
    const auto allActiveLoans = m_libraryManager->getActiveLoans();
    std::vector<Loan*> activeLoans;
    activeLoans.reserve(allActiveLoans.size());
    for (Loan* loan : allActiveLoans) {
        if (loan && !loan->isOverdue()) {
            activeLoans.push_back(loan);
        }
    }
    auto overdueLoans = m_libraryManager->getOverdueLoans();
    populateActiveLoanTable(activeLoans);
    populateOverdueLoanTable(overdueLoans);
}
void MainWindow::populateActiveLoanTable(const std::vector<Loan*>& loans) {
    const QSignalBlocker blocker(m_activeLoanTable);
    m_activeLoanTable->setSortingEnabled(false);
    m_activeLoanTable->clearSelection();
    m_activeLoanTable->setRowCount(static_cast<int>(loans.size()));
    for (size_t i = 0; i < loans.size(); ++i) {
        const Loan* loan = loans[i];
        auto* idItem = new QTableWidgetItem(loan->getLoanId());
        idItem->setData(Qt::UserRole, loan->getLoanId());
        m_activeLoanTable->setItem(static_cast<int>(i), 0, idItem);
        m_activeLoanTable->setItem(i, 1, new QTableWidgetItem(loan->getUserId()));
        m_activeLoanTable->setItem(i, 2, new QTableWidgetItem(loan->getResourceTitle()));
        m_activeLoanTable->setItem(i, 3, new QTableWidgetItem(loan->getBorrowDate().toString("yyyy-MM-dd")));
        m_activeLoanTable->setItem(i, 4, new QTableWidgetItem(loan->getDueDate().toString("yyyy-MM-dd")));
        m_activeLoanTable->setItem(i, 5, new QTableWidgetItem(loan->getStatusString()));
    }
    m_activeLoanTable->setSortingEnabled(true);
}
void MainWindow::populateOverdueLoanTable(const std::vector<Loan*>& loans) {
    const QSignalBlocker blocker(m_overdueLoanTable);
    m_overdueLoanTable->setSortingEnabled(false);
    m_overdueLoanTable->clearSelection();
    m_overdueLoanTable->setRowCount(static_cast<int>(loans.size()));
    for (size_t i = 0; i < loans.size(); ++i) {
        const Loan* loan = loans[i];
        auto* idItem = new QTableWidgetItem(loan->getLoanId());
        idItem->setData(Qt::UserRole, loan->getLoanId());
        m_overdueLoanTable->setItem(static_cast<int>(i), 0, idItem);
        m_overdueLoanTable->setItem(i, 1, new QTableWidgetItem(loan->getUserId()));
        m_overdueLoanTable->setItem(i, 2, new QTableWidgetItem(loan->getResourceTitle()));
        m_overdueLoanTable->setItem(i, 3, new QTableWidgetItem(loan->getDueDate().toString("yyyy-MM-dd")));
        m_overdueLoanTable->setItem(i, 4, new QTableWidgetItem(QString::number(loan->getDaysOverdue())));
        m_overdueLoanTable->setItem(i, 5, new QTableWidgetItem("Overdue"));
    }
    m_overdueLoanTable->setSortingEnabled(true);
    clearLoanSelection();
}
void MainWindow::loadLibraryInfo() {
    m_libraryNameLabel->setText(m_libraryManager->getLibraryName());
    m_operatingHoursLabel->setText(m_libraryManager->getOperatingHours());
    m_upcomingEventsList->clear();
    for (const QString& event : m_libraryManager->getUpcomingEvents()) {
        m_upcomingEventsList->addItem(event);
    }
    m_removeEventBtn->setEnabled(false);
}
void MainWindow::updateStatistics() {
    QString stats;
    stats += QString("Total Resources: %1\n").arg(m_libraryManager->getTotalResourceCount());
    stats += QString("Available Resources: %1\n").arg(m_libraryManager->getAvailableResourceCount());
    stats += QString("Total Users: %1\n").arg(m_libraryManager->getTotalUserCount());
    stats += QString("Active Users: %1\n").arg(m_libraryManager->getActiveUserCount());
    stats += QString("Active Loans: %1\n").arg(m_libraryManager->getTotalActiveLoans());
    stats += QString("Overdue Loans: %1\n").arg(m_libraryManager->getTotalOverdueLoans());
    m_statisticsText->setText(stats);
}
void MainWindow::onUserSearchChanged() { 
    updateUserTable();
}
void MainWindow::onUserFilterChanged() { 
    updateUserTable();
}
void MainWindow::onUserSelectionChanged() { 
    QModelIndexList selectedIndexes = m_userTable->selectionModel()->selectedRows();
    bool hasSelection = !selectedIndexes.isEmpty();
    m_editUserBtn->setEnabled(hasSelection);
    m_removeUserBtn->setEnabled(hasSelection);
    m_viewUserLoansBtn->setEnabled(hasSelection);
    if (hasSelection) {
        int row = selectedIndexes.first().row();
        QTableWidgetItem* idItem = m_userTable->item(row, 0);
        m_selectedUserId = idItem ? idItem->data(Qt::UserRole).toString() : QString();
        if (m_selectedUserId.isEmpty() && idItem) {
            m_selectedUserId = idItem->text();
        }
    } else {
        m_selectedUserId.clear();
    }
}
void MainWindow::onAddUserClicked() {
    showAddUserDialog();
}
void MainWindow::onEditUserClicked() {
    if (!validateUserSelection()) return;
    User* user = m_libraryManager->findUserById(m_selectedUserId);
    if (!user) {
        showError("Selected user not found.");
        return;
    }
    UserDialog dialog(user, this);
    if (dialog.exec() == QDialog::Accepted) {
        try {
            std::unique_ptr<User> updatedUser = dialog.getUser();
            if (!updatedUser) {
                showError("The updated user data could not be created.");
                return;
            }
            if (!m_libraryManager->updateUser(*updatedUser)) {
                showError("The selected user no longer exists.");
                return;
            }
            setDirty();
            updateUserTable();
            showSuccess("User updated successfully.");
        } catch (const std::exception& e) {
            showError(QString("Unable to update user: %1").arg(e.what()));
        }
    }
}
void MainWindow::onRemoveUserClicked() {
    if (!validateUserSelection()) return;
    User* user = m_libraryManager->findUserById(m_selectedUserId);
    if (!user) {
        showError("Selected user not found.");
        return;
    }
    const QString userName = user->getName();
    int ret = QMessageBox::question(this, "Remove User", 
                                  QString("Are you sure you want to remove user '%1'?").arg(userName),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        try {
            if (m_libraryManager->removeUser(m_selectedUserId)) {
                updateUserTable();
                showSuccess("User removed successfully.");
            } else {
                showError("The selected user no longer exists.");
            }
        } catch (const std::exception& e) {
            showError(QString("Unable to remove user: %1").arg(e.what()));
        }
    }
}
void MainWindow::onViewUserLoansClicked() {
    if (!validateUserSelection()) return;
    User* user = m_libraryManager->findUserById(m_selectedUserId);
    if (!user) {
        showError("Selected user not found.");
        return;
    }
    UserLoansDialog dialog(user, m_libraryManager.get(), this);
    dialog.exec();
}
void MainWindow::onManageReservationsClicked() {
    ReservationManagementDialog dialog(m_libraryManager.get(), this);
    dialog.exec();
    refreshAllData();
}
void MainWindow::onRefreshUsersClicked() { loadUserData(); }
void MainWindow::onLoanSelectionChanged() { 
    QTableWidget* sourceTable = qobject_cast<QTableWidget*>(sender());
    if (sourceTable == m_activeLoanTable && m_activeLoanTable->selectionModel()->hasSelection()) {
        const QSignalBlocker blocker(m_overdueLoanTable);
        m_overdueLoanTable->clearSelection();
        m_overdueLoanTable->setCurrentCell(-1, -1);
    } else if (sourceTable == m_overdueLoanTable && m_overdueLoanTable->selectionModel()->hasSelection()) {
        const QSignalBlocker blocker(m_activeLoanTable);
        m_activeLoanTable->clearSelection();
        m_activeLoanTable->setCurrentCell(-1, -1);
    }

    const bool hasActiveLoanSelection = m_activeLoanTable->selectionModel()->hasSelection();
    const bool hasOverdueLoanSelection = m_overdueLoanTable->selectionModel()->hasSelection();
    bool hasAnySelection = hasActiveLoanSelection || hasOverdueLoanSelection;
    m_returnBookBtn->setEnabled(hasAnySelection);
    m_renewLoanBtn->setEnabled(false);
    if (hasActiveLoanSelection) {
        QModelIndexList selectedIndexes = m_activeLoanTable->selectionModel()->selectedRows();
        if (!selectedIndexes.isEmpty()) {
            int row = selectedIndexes.first().row();
            QTableWidgetItem* idItem = m_activeLoanTable->item(row, 0);
            m_selectedLoanId = idItem ? idItem->data(Qt::UserRole).toString() : QString();
            for (Loan* loan : m_libraryManager->getActiveLoans()) {
                if (loan && loan->getLoanId() == m_selectedLoanId) {
                    m_renewLoanBtn->setEnabled(loan->canBeRenewed());
                    break;
                }
            }
        }
    } else if (hasOverdueLoanSelection) {
        QModelIndexList selectedIndexes = m_overdueLoanTable->selectionModel()->selectedRows();
        if (!selectedIndexes.isEmpty()) {
            int row = selectedIndexes.first().row();
            QTableWidgetItem* idItem = m_overdueLoanTable->item(row, 0);
            m_selectedLoanId = idItem ? idItem->data(Qt::UserRole).toString() : QString();
        }
    } else {
        m_selectedLoanId.clear();
    }
}
void MainWindow::onReturnBookClicked() {
    if (!validateLoanSelection()) {
        return;
    }

    Loan* selectedLoan = nullptr;
    for (Loan* loan : m_libraryManager->getActiveLoans()) {
        if (loan->getLoanId() == m_selectedLoanId) {
            selectedLoan = loan;
            break;
        }
    }

    if (!selectedLoan) {
        showError("Please select a loan to return.");
        return;
    }

    int ret = QMessageBox::question(this, "Return Resource", 
                                  QString("Return '%1'?").arg(selectedLoan->getResourceTitle()),
                                  QMessageBox::Yes | QMessageBox::No,
                                  QMessageBox::No);
    if (ret == QMessageBox::Yes) {
        try {
            if (m_libraryManager->returnResource(m_selectedLoanId)) {
                updateLoanTables();
                updateResourceTable();
                updateUserTable();
                showSuccess("Resource returned successfully.");
            } else {
                showError("The selected loan is no longer active.");
            }
        } catch (const std::exception& e) {
            showError(QString("Unable to return resource: %1").arg(e.what()));
        }
    }
}
void MainWindow::onRenewLoanClicked() {
    if (!validateLoanSelection()) {
        return;
    }

    Loan* selectedLoan = nullptr;
    for (Loan* loan : m_libraryManager->getActiveLoans()) {
        if (loan->getLoanId() == m_selectedLoanId) {
            selectedLoan = loan;
            break;
        }
    }

    if (!selectedLoan) {
        showError("Please select a loan to renew.");
        return;
    }

    bool ok;
    int days = QInputDialog::getInt(this, "Renew Loan", 
                                  QString("Renew '%1' for how many days?").arg(selectedLoan->getResourceTitle()),
                                  14, 1, 30, 1, &ok);
    if (ok) {
        try {
            QDateTime newDueDate = m_libraryManager->renewLoan(m_selectedLoanId, days);
            if (!newDueDate.isNull()) {
                updateLoanTables();
                showSuccess(QString("Loan renewed until %1").arg(newDueDate.toString("yyyy-MM-dd")));
            } else {
                showError("The selected loan is no longer active.");
            }
        } catch (const std::exception& e) {
            showError(QString("Unable to renew loan: %1").arg(e.what()));
        }
    }
}
void MainWindow::onRefreshLoansClicked() { loadLoanData(); }
void MainWindow::onAddEventClicked() {
    bool ok;
    QString event = QInputDialog::getText(this, "Add Event", 
                                        "Enter event description:", 
                                        QLineEdit::Normal, "", &ok);
    if (ok && !event.trimmed().isEmpty()) {
        const QString normalizedEvent = event.trimmed();
        const auto existingEvents = m_libraryManager->getUpcomingEvents();
        const bool duplicate = std::any_of(
            existingEvents.cbegin(), existingEvents.cend(),
            [&normalizedEvent](const QString& existing) {
                return existing.compare(normalizedEvent, Qt::CaseInsensitive) == 0;
            });
        if (duplicate) {
            showError("That event is already in the list.");
            return;
        }
        m_libraryManager->addUpcomingEvent(normalizedEvent);
        setDirty();
        loadLibraryInfo();
        showSuccess("Event added successfully.");
    }
}
void MainWindow::onRemoveEventClicked() {
    QListWidgetItem* selectedItem = m_upcomingEventsList->currentItem();
    if (!selectedItem) {
        showError("Select an event to remove.");
        return;
    }
    const QString selectedEvent = selectedItem->text();
    if (confirmAction(QString("Remove the event '%1'?").arg(selectedEvent))) {
        m_libraryManager->removeUpcomingEvent(selectedEvent);
        setDirty();
        loadLibraryInfo();
        showSuccess("Event removed successfully.");
    }
}
void MainWindow::onRefreshStatsClicked() { updateStatistics(); }
void MainWindow::onAutoRefresh() { 
    m_libraryManager->performDailyMaintenance();
    updateLoanTables();
    updateStatistics();
}
void MainWindow::onResourceAdded(const QString& resourceId) { 
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
}
void MainWindow::onResourceRemoved(const QString& resourceId) { 
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
}
void MainWindow::onUserAdded(const QString& userId) { 
    Q_UNUSED(userId);
    if (!m_isLoading) setDirty();
    loadUserData();
}
void MainWindow::onUserRemoved(const QString& userId) { 
    Q_UNUSED(userId);
    if (!m_isLoading) setDirty();
    loadUserData();
}
void MainWindow::onResourceBorrowed(const QString& loanId, const QString& userId, const QString& resourceId) { 
    Q_UNUSED(loanId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
    updateLoanTables();
    updateUserTable();
}
void MainWindow::onResourceReturned(const QString& loanId, const QString& userId, const QString& resourceId) { 
    Q_UNUSED(loanId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
    updateLoanTables();
    updateUserTable();
}
void MainWindow::onLoanRenewed(const QString& loanId, const QDateTime& newDueDate) { 
    Q_UNUSED(loanId);
    Q_UNUSED(newDueDate);
    if (!m_isLoading) setDirty();
    updateLoanTables();
}
void MainWindow::onItemOverdue(const QString& loanId, const QString& userId, const QString& resourceId) { 
    Q_UNUSED(loanId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
}
void MainWindow::onResourceReserved(const QString& reservationId, const QString& userId, const QString& resourceId) {
    Q_UNUSED(reservationId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable(); 
}
void MainWindow::onReservationCancelled(const QString& reservationId, const QString& userId, const QString& resourceId) {
    Q_UNUSED(reservationId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
}
void MainWindow::onReservationExpired(const QString& reservationId, const QString& userId, const QString& resourceId) {
    Q_UNUSED(reservationId);
    Q_UNUSED(userId);
    Q_UNUSED(resourceId);
    if (!m_isLoading) setDirty();
    updateResourceTable();
}
void MainWindow::onReservedResourceAvailable(const QString& reservationId, const QString& userId, const QString& resourceId) {
    showMessage(QString("Reserved resource is now available. User: %1, Reservation: %2")
                    .arg(userId, reservationId));
    QMessageBox::information(this, "Resource Available", 
                           QString("The resource you reserved is now available for pickup!\n\n"
                                  "User ID: %1\n"
                                  "Reservation ID: %2\n"
                                  "Resource ID: %3").arg(userId, reservationId, resourceId));
}
void MainWindow::updateUserTable() {
    loadUserData();
}
void MainWindow::showAddResourceDialog() {
    ResourceDialog dialog(ResourceDialog::Mode::Add, this);
    if (dialog.exec() == QDialog::Accepted) {
        try {
            auto resource = dialog.getResource();
            if (resource) {
                m_libraryManager->addResource(std::move(resource));
                showSuccess("Resource added successfully!");
                updateResourceTable();
            }
        } catch (const std::exception& e) {
            showError(QString("Error adding resource: %1").arg(e.what()));
        }
    }
}
void MainWindow::showEditResourceDialog(Resource* resource) {
    if (!resource) return;
    ResourceDialog dialog(resource, this);
    if (dialog.exec() == QDialog::Accepted) {
        try {
            auto updatedResource = dialog.getResource();
            if (updatedResource) {
                if (!m_libraryManager->updateResource(std::move(updatedResource))) {
                    showError("The selected resource no longer exists.");
                    return;
                }
                setDirty();
                showSuccess("Resource updated successfully!");
                updateResourceTable();
            }
        } catch (const std::exception& e) {
            showError(QString("Error updating resource: %1").arg(e.what()));
        }
    }
}
void MainWindow::showAddUserDialog() {
    UserDialog dialog(UserDialog::Mode::Add, this);
    if (dialog.exec() == QDialog::Accepted) {
        try {
            auto user = dialog.getUser();
            if (user) {
                m_libraryManager->addUser(std::move(user));
                showSuccess("User added successfully!");
                updateUserTable();
            }
        } catch (const std::exception& e) {
            showError(QString("Error adding user: %1").arg(e.what()));
        }
    }
}
void MainWindow::showMessage(const QString& message, int timeout) {
    m_statusBar->showMessage(message, timeout);
}
void MainWindow::showError(const QString& error) {
    QMessageBox::critical(this, "Error", error);
    m_statusBar->showMessage("Error: " + error, 5000);
}
void MainWindow::showSuccess(const QString& message) {
    m_statusBar->showMessage(message, 3000);
}
bool MainWindow::confirmAction(const QString& message) {
    return QMessageBox::question(this, "Confirm", message, 
                                QMessageBox::Yes | QMessageBox::No,
                                QMessageBox::No) == QMessageBox::Yes;
}
void MainWindow::setDirty(bool dirty) {
    if (m_isLoading && dirty) {
        return;
    }
    m_isDirty = dirty;
    setWindowModified(dirty);
}
QString MainWindow::selectEligibleUser(const QString& title, const QString& prompt,
                                       const QString& reservedResourceId) {
    QStringList labels;
    QStringList userIds;
    QString queuedUserId;
    if (!reservedResourceId.isEmpty()) {
        const auto queuedReservations =
            m_libraryManager->getResourceReservations(reservedResourceId);
        if (!queuedReservations.empty() && queuedReservations.front()) {
            queuedUserId = queuedReservations.front()->getUserId();
        }
    }
    for (const User* user : m_libraryManager->getAllUsers()) {
        if (!user || !user->canBorrow() ||
            (!queuedUserId.isEmpty() && user->getId() != queuedUserId)) {
            continue;
        }
        labels.append(QString("%1 — %2 [%3]")
                          .arg(user->getName(), user->getEmail(), user->getId()));
        userIds.append(user->getId());
    }
    if (labels.isEmpty()) {
        showError("No active user is currently eligible for this action.");
        return {};
    }

    bool accepted = false;
    const QString selected = QInputDialog::getItem(this, title, prompt, labels, 0, false, &accepted);
    if (!accepted) {
        return {};
    }
    const int index = labels.indexOf(selected);
    return index >= 0 ? userIds.value(index) : QString();
}
bool MainWindow::validateResourceSelection() {
    if (m_selectedResourceId.isEmpty()) {
        showError("Please select a resource first.");
        return false;
    }
    return true;
}
bool MainWindow::validateUserSelection() {
    if (m_selectedUserId.isEmpty()) {
        showError("Please select a user first.");
        return false;
    }
    return true;
}
bool MainWindow::validateLoanSelection() {
    if (m_selectedLoanId.isEmpty()) {
        showError("Please select a loan first.");
        return false;
    }
    return true;
}
void MainWindow::clearResourceSelection() {
    m_resourceTable->clearSelection();
    m_resourceTable->setCurrentCell(-1, -1);
    m_selectedResourceId.clear();
    m_editResourceBtn->setEnabled(false);
    m_removeResourceBtn->setEnabled(false);
    m_borrowResourceBtn->setEnabled(false);
    m_reserveResourceBtn->setEnabled(false);
}
void MainWindow::clearUserSelection() {
    m_userTable->clearSelection();
    m_userTable->setCurrentCell(-1, -1);
    m_selectedUserId.clear();
    m_editUserBtn->setEnabled(false);
    m_removeUserBtn->setEnabled(false);
    m_viewUserLoansBtn->setEnabled(false);
}
void MainWindow::clearLoanSelection() {
    m_activeLoanTable->clearSelection();
    m_activeLoanTable->setCurrentCell(-1, -1);
    m_overdueLoanTable->clearSelection();
    m_overdueLoanTable->setCurrentCell(-1, -1);
    m_selectedLoanId.clear();
    m_returnBookBtn->setEnabled(false);
    m_renewLoanBtn->setEnabled(false);
}
void MainWindow::updateLoanTables() {
    loadLoanData();
}
