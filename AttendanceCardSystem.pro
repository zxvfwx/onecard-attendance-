#-------------------------------------------------
#
#  智慧考勤·食堂一卡通系统 (AttendanceCardSystem)
#  Qt 5 + SeetaFace6 + SQLite + 串口读卡器
#
#  使用方式（Qt Creator）：
#    直接打开本 .pro 文件 -> 选择 Qt 5.12 MinGW 64-bit 套件 -> 构建运行
#
#  使用方式（命令行，推荐）：
#    powershell -NoProfile -ExecutionPolicy Bypass -File tools\build.ps1
#
#  若 SeetaFace6\lib 下缺少 *.a 导入库，请先执行：
#    powershell -NoProfile -ExecutionPolicy Bypass -File tools\gen_import_libs.ps1
#-------------------------------------------------

QT       += core gui widgets sql serialport multimedia

TARGET   = AttendanceCardSystem
TEMPLATE = app

DEFINES += QT_DEPRECATED_WARNINGS

CONFIG += c++11

# 源文件根目录
INCLUDEPATH += $$PWD/src

SOURCES += \
    src/main.cpp \
    src/core/appcontext.cpp \
    src/core/database.cpp \
    src/core/utils.cpp \
    src/service/attendance_service.cpp \
    src/service/card_service.cpp \
    src/service/report_service.cpp \
    src/face/faceengine.cpp \
    src/face/cameraworker.cpp \
    src/device/cardreader.cpp \
    src/device/cameracheck.cpp \
    src/ui/theme.cpp \
    src/ui/icons.cpp \
    src/ui/facewidget.cpp \
    src/ui/logindialog.cpp \
    src/ui/mainwindow.cpp \
    src/ui/page_kiosk.cpp \
    src/ui/page_profile.cpp \
    src/ui/calendarwidget.cpp \
    src/ui/page_employees.cpp \
    src/ui/page_cards.cpp \
    src/ui/page_records.cpp \
    src/ui/page_meals.cpp \
    src/ui/page_serial.cpp \
    src/ui/page_settings.cpp \
    src/ui/dialog_employee.cpp \
    src/ui/dialog_enroll.cpp \
    src/ui/dialog_register.cpp \
    src/ui/dialog_resetpwd.cpp

HEADERS += \
    src/core/appcontext.h \
    src/core/database.h \
    src/core/models.h \
    src/core/utils.h \
    src/service/attendance_service.h \
    src/service/card_service.h \
    src/service/report_service.h \
    src/face/faceengine.h \
    src/face/cameraworker.h \
    src/device/cardreader.h \
    src/device/cameracheck.h \
    src/ui/theme.h \
    src/ui/icons.h \
    src/ui/facewidget.h \
    src/ui/logindialog.h \
    src/ui/mainwindow.h \
    src/ui/page_kiosk.h \
    src/ui/page_profile.h \
    src/ui/calendarwidget.h \
    src/ui/page_employees.h \
    src/ui/page_cards.h \
    src/ui/page_records.h \
    src/ui/page_meals.h \
    src/ui/page_serial.h \
    src/ui/page_settings.h \
    src/ui/dialog_employee.h \
    src/ui/dialog_enroll.h \
    src/ui/dialog_register.h \
    src/ui/dialog_resetpwd.h

# ============================================================================
#  SeetaFace6（自动检测 Windows / Linux）
#  目录结构：<项目>/SeetaFace6/{include, lib, models}
#     include  SeetaFace6 头文件
#     lib      Windows: *.dll  + 用 dlltool 生成的 *.a 导入库
#              Linux  : *.so
#     models   face_detector.csta 等模型文件
#  可用环境变量 SEETA_ROOT 覆盖默认路径（指向包含 include/lib/models 的目录）
# ============================================================================
SEETA_PATH = $$(SEETA_ROOT)
isEmpty(SEETA_PATH) {
    SEETA_PATH = $$PWD/SeetaFace6
}

win32 {
    INCLUDEPATH += "seeta_inc"

    # ------------------------------------------------------------------
    #  重要：本工程可能位于含中文的路径下（如 D:\嵌入式\...\C++_item）。
    #  qmake 会把非 ASCII 字符替换成 '?'，mingw32-make 也会用 OEM 代码页
    #  把中文参数传给 g++ 导致乱码，两者都会让链接失败：
    #      cannot find -lSeetaFaceDetector600 / No such file or directory
    #
    #  解决办法：构建前由 tools\build.ps1 在 build\deps 建立一个纯 ASCII
    #  目录联接（junction）指向 SeetaFace6\lib，这里只用 -L"deps" 链接。
    #
    #  如果工程放在纯英文路径下，也可以直接写
    #      LIBS += -L$$SEETA_PATH/lib -lSeetaFaceDetector600 ...
    #  两种写法都能工作，当前写法在任何路径下都安全。
    # ------------------------------------------------------------------
    LIBS += -L"deps" \
            -lseeta_bridge \
            -lSeetaFaceDetector600 \
            -lSeetaFaceLandmarker600 \
            -lSeetaFaceRecognizer610 \
            -lSeetaAuthorize \
            -ltennis \
            -lORZ
}

unix {
    SEETA_LIBDIR = $$SEETA_PATH/lib64
    !exists($$SEETA_LIBDIR) {
        SEETA_LIBDIR = $$SEETA_PATH/lib
    }
    INCLUDEPATH += $$SEETA_PATH/include
    LIBS += -L$$SEETA_LIBDIR \
            -lSeetaFaceDetector600 \
            -lSeetaFaceLandmarker600 \
            -lSeetaFaceRecognizer610 \
            -lSeetaAuthorize \
            -ltennis \
            -lORZ
}

# ============================================================================
#  模型目录说明
#  Windows 下 qmake 会把含中文的路径变成 '?'，因此这里不再写死编译期路径，
#  程序运行时会按以下顺序自动查找模型文件（见 FaceEngine::candidateModelDirs）：
#    1) 环境变量 SEETA_MODELS
#    2) 可执行文件目录及其上层的 models / SeetaFace6/models
#    3) 常见安装路径 D:/tools/SeetaFace6/models 等
#  tools\build.ps1 构建后会自动把 models 目录复制到 exe 旁边，开箱即用。
# ============================================================================
# ============================================================================
#  源码 MOC 预扫描（解决中文路径下 moc 报
#  "Failed to resolve include .../moc_predefs.h" 的问题）
#  qmake 生成的 moc_predefs.h 绝对路径含中文，会被记录成 D:/???/...，
#  于是 moc 找不到它。这里在 qmake 阶段用相对路径重新扫描一遍，
#  覆盖掉带 '?' 的条目。只影响编译期代码补全，不影响构建结果。
# ============================================================================
QMAKE_MOC += -p ..\\src\\core\\appcontext.h
QMAKE_MOC += -p ..\\src\\face\\cameraworker.h
QMAKE_MOC += -p ..\\src\\device\\cardreader.h
QMAKE_MOC += -p ..\\src\\ui\\facewidget.h
QMAKE_MOC += -p ..\\src\\ui\\page_kiosk.h
QMAKE_MOC += -p ..\\src\\ui\\logindialog.h
QMAKE_MOC += -p ..\\src\\ui\\page_employees.h
QMAKE_MOC += -p ..\\src\\ui\\mainwindow.h
QMAKE_MOC += -p ..\\src\\ui\\page_cards.h
QMAKE_MOC += -p ..\\src\\ui\\page_records.h
QMAKE_MOC += -p ..\\src\\ui\\page_meals.h
QMAKE_MOC += -p ..\\src\\ui\\page_settings.h
QMAKE_MOC += -p ..\\src\\ui\\dialog_employee.h
QMAKE_MOC += -p ..\\src\\ui\\dialog_enroll.h
QMAKE_MOC += -p ..\\src\\ui\\page_kiosk.h