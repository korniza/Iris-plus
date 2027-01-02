// What stands for the phone in test_phone.cpp, to the fakes in QML.
#pragma once

#include <QMarginsF>
#include <QJSEngine>
#include <QObject>
#include <QtQml/qqml.h>
#include <QtQml/qqmlregistration.h>

#include <functional>

class TestHost : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool running MEMBER running NOTIFY changed)
    Q_PROPERTY(bool cable MEMBER cable NOTIFY changed)
    Q_PROPERTY(bool permitted MEMBER permitted NOTIFY changed)
    Q_PROPERTY(bool asked MEMBER asked NOTIFY changed)
    Q_PROPERTY(bool backgrounded MEMBER backgrounded NOTIFY changed)
    Q_PROPERTY(double fontScale MEMBER font_scale NOTIFY changed)

public:
    static TestHost* create(QQmlEngine*, QJSEngine*) {
        QJSEngine::setObjectOwnership(&it(), QJSEngine::CppOwnership);
        return &it();
    }
    static TestHost& it() {
        static TestHost h;
        return h;
    }
    Q_INVOKABLE void start() {
        ++starts;
        on_start();
        Q_EMIT changed();
    }
    Q_INVOKABLE void stop() {}

    bool running = false, cable = false, permitted = false, asked = false, backgrounded = false;
    double font_scale = 1;
    int starts = 0;
    std::function<void()> on_start = [] {};

Q_SIGNALS:
    void changed();

private:
    TestHost() = default;  // not QML's to make: it takes create()'s, the one the test has
};

#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
// Qt Quick's own came with 6.9, which the app needs and the desktop's may not have: no notch here.
class SafeMargins : public QObject {
    Q_OBJECT
    Q_PROPERTY(QMarginsF margins READ margins CONSTANT)
public:
    using QObject::QObject;
    QMarginsF margins() const { return {}; }
};
class SafeArea : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(SafeMargins)
public:
    static SafeMargins* qmlAttachedProperties(QObject* o) { return new SafeMargins(o); }
};
#endif
