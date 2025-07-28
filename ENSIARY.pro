QT += core widgets
# Qt 5 qmake uses c++2a for C++20.
CONFIG += c++2a warn_on
TARGET = ENSIARY
TEMPLATE = app
DEFINES += QT_DEPRECATED_WARNINGS
#DEFINES += QT_DISABLE_DEPRECATED_BEFORE=0x060000    # disables all the APIs deprecated before Qt 6.0.0
SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/models/resource.cpp \
    src/models/book.cpp \
    src/models/article.cpp \
    src/models/thesis.cpp \
    src/models/digitalcontent.cpp \
    src/models/user.cpp \
    src/models/loan.cpp \
    src/models/reservation.cpp \
    src/services/library_manager.cpp \
    src/services/persistence_service.cpp \
    src/dialogs/resource_dialog.cpp \
    src/dialogs/user_dialog.cpp \
    src/dialogs/user_loans_dialog.cpp \
    src/dialogs/reservation_management_dialog.cpp
HEADERS += \
    src/mainwindow.h \
    src/models/resource.h \
    src/models/book.h \
    src/models/article.h \
    src/models/thesis.h \
    src/models/digitalcontent.h \
    src/models/user.h \
    src/models/loan.h \
    src/models/reservation.h \
    src/services/library_manager.h \
    src/services/persistence_service.h \
    src/dialogs/resource_dialog.h \
    src/dialogs/user_dialog.h \
    src/dialogs/user_loans_dialog.h \
    src/dialogs/reservation_management_dialog.h
# Include paths
INCLUDEPATH += src/models src/services src/dialogs
VERSION = 1.0.0
DEFINES += APP_NAME=\\\"ENSIARY\\\"
DEFINES += APP_VERSION=\\\"1.0.0\\\"
RESOURCES += resources/resources.qrc
qnx {
    target.path = /tmp/$${TARGET}/bin
    INSTALLS += target
}
unix:!android:!macx:!qnx {
    isEmpty(PREFIX) {
        PREFIX = /usr/local
    }
    target.path = $$PREFIX/bin
    shortcutfiles.files = resources/ENSIARY.desktop
    shortcutfiles.path = $$PREFIX/share/applications/
    pixmapfiles.files = resources/ensiary.png
    pixmapfiles.path = $$PREFIX/share/pixmaps/
    INSTALLS += shortcutfiles
    INSTALLS += pixmapfiles
    INSTALLS += target
}
