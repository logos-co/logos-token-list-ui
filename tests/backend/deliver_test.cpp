// evm.token_lists.configure through TokenListUiBackend::deliver(), as intents_module delivers it, with
// fakes of the generated SDK (fakes/): the answer goes back once, and one intents_module doesn't
// take is logged, never sent again. The unload waits until intents_module has replied to the
// answer of every delivery deliver() took; one taken during the unload is answered failed, and
// once the unload is done a delivery is refused.

#include "token_list_ui_backend.h"
#include "logos_sdk.h"

#include <QtTest>

#include <memory>

namespace {
QStringList g_warnings;
void capture(QtMsgType type, const QMessageLogContext&, const QString& message) {
    if (type == QtWarningMsg) g_warnings << message;
}
bool logged(const QString& dispatch) {
    for (const QString& w : g_warnings)
        if (w.contains(QStringLiteral("evm.token_lists.configure")) && w.contains(dispatch)) return true;
    return false;
}
} // namespace

class DeliverTest : public QObject {
    Q_OBJECT

    std::unique_ptr<LogosModules> m_modules;
    std::unique_ptr<TokenListUiBackend> m_backend;

    QString deliver(const QString& dispatch, const QString& intent = QStringLiteral("evm.token_lists.configure"),
                    const QString& params = QStringLiteral("{}")) {
        return m_backend->deliver(dispatch, intent, params, QStringLiteral("requester_backend"));
    }

    int m_finished = 0;  // unloadFinished() calls
    LogosShutdown unload() {
        m_backend->_logosCoreSetUnloadFinished_([this] { ++m_finished; });
        return m_backend->_logosCoreAboutToUnload_();
    }

    void verifyAnswer(int i, const char* dispatch, bool ok) {
        const Intents::Respond r = m_modules->responds.at(i);
        QCOMPARE(r.dispatch, QString::fromLatin1(dispatch));
        QCOMPARE(r.ok, ok);
        QCOMPARE(r.error, ok ? QString() : QStringLiteral("failed"));
    }

private slots:
    void init() {
        m_finished = 0;
        g_warnings.clear();
        qInstallMessageHandler(capture);
        m_modules = std::make_unique<LogosModules>();
        m_backend = std::make_unique<TokenListUiBackend>();
        m_backend->_logosCoreSetLogosModulesPtr_(m_modules.get());
        m_backend->_logosCoreSetContext_({}, {}, {});
    }

    void cleanup() {
        m_backend.reset();
        m_modules.reset();
        qInstallMessageHandler(nullptr);
    }

    void answersOnce() {
        QCOMPARE(deliver("d-1", "evm.token_lists.configure", "{}"), QString(R"({"ok":true})"));
        QTRY_COMPARE(m_modules->responds.size(), 1);
        const Intents::Respond r = m_modules->responds.first();
        QCOMPARE(r.module, QStringLiteral("intents_module"));
        QCOMPARE(r.dispatch, QStringLiteral("d-1"));
        QVERIFY(r.ok);
        QVERIFY(r.error.isEmpty());
        QTest::qWait(200);
        QCOMPARE(m_modules->responds.size(), 1);
        QVERIFY2(g_warnings.isEmpty(), qPrintable(g_warnings.join(u'\n')));
    }

    void anotherIntentIsRefusedAndNotAnswered() {
        QCOMPARE(deliver("d-3", "evm.rpc.configure", "{}"), QString(R"({"ok":false})"));
        QTest::qWait(200);
        QVERIFY(m_modules->responds.isEmpty());
    }

    // The respond call fails (no reply in its time): the hand-off has happened, so it is logged.
    void aFailedAnswerIsLogged() {
        m_modules->intentsAnswers = {Intents::Answer::CallFailed};
        deliver("d-4", "evm.token_lists.configure", "{}");
        QTRY_VERIFY2(logged("d-4"), qPrintable(g_warnings.join(u'\n')));
    }

    // intents_module no longer holds the delivery: final, so logged and not sent again, though a
    // second respond would be taken.
    void aRefusalIsLoggedAndNotRetried() {
        m_modules->intentsAnswers = {Intents::Answer::Refused};
        deliver("d-5", "evm.token_lists.configure", "{}");
        QTRY_VERIFY2(logged("d-5"), qPrintable(g_warnings.join(u'\n')));
        QTest::qWait(500);
        QCOMPARE(m_modules->responds.size(), 1);
    }

    // With no delivery taken there is nothing to wait for.
    void withNothingTakenTheUnloadIsDoneAtOnce() {
        QVERIFY(unload() == LogosShutdown::Synchronous);
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        QVERIFY(m_modules->responds.isEmpty());
    }

    // deliver() took it and its queued answer hasn't gone yet: the unload waits for that answer,
    // which goes as failed, as the app went before it could be used.
    void anUnloadRightAfterDeliverWaitsForItsAnswer() {
        m_modules->holdResponds = true;
        QCOMPARE(deliver("d-6"), QString(R"({"ok":true})"));
        QVERIFY(unload() == LogosShutdown::Asynchronous);
        QTRY_COMPARE(m_modules->responds.size(), 1);
        verifyAnswer(0, "d-6", false);
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        m_modules->releaseRespond();
        QCOMPARE(m_finished, 1);
    }

    // An answer already sent, intents_module's reply still to come: the unload waits for it.
    void anUnloadWaitsForAnAnswerInFlight() {
        m_modules->holdResponds = true;
        deliver("d-7");
        QTRY_COMPARE(m_modules->responds.size(), 1);
        verifyAnswer(0, "d-7", true);
        QVERIFY(unload() == LogosShutdown::Asynchronous);
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        m_modules->releaseRespond();
        QCOMPARE(m_finished, 1);
    }

    // A delivery during the unload is taken, not refused (intents_module would wait for its
    // backstop), answered failed, and waited for too.
    void aDeliveryDuringTheUnloadIsAnsweredAndWaitedFor() {
        m_modules->holdResponds = true;
        deliver("d-8");
        QTRY_COMPARE(m_modules->responds.size(), 1);
        QVERIFY(unload() == LogosShutdown::Asynchronous);
        QCOMPARE(deliver("d-9"), QString(R"({"ok":true})"));
        QTRY_COMPARE(m_modules->responds.size(), 2);
        verifyAnswer(1, "d-9", false);
        m_modules->releaseRespond();
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        m_modules->releaseRespond();
        QCOMPARE(m_finished, 1);
    }

    // Once the unload is done the host may tear the backend down before an answer goes out: a
    // delivery then is refused, not taken.
    void aDeliveryAfterTheUnloadIsDoneIsRefused() {
        m_modules->holdResponds = true;
        deliver("d-10");
        QTRY_COMPARE(m_modules->responds.size(), 1);
        QVERIFY(unload() == LogosShutdown::Asynchronous);
        m_modules->releaseRespond();
        QCOMPARE(m_finished, 1);
        QCOMPARE(deliver("d-11"), QString(R"({"ok":false})"));
        QTest::qWait(200);
        QCOMPARE(m_modules->responds.size(), 1);
        QCOMPARE(m_finished, 1);
        QVERIFY2(logged("d-11"), qPrintable(g_warnings.join(u'\n')));
    }

    // ...and the same after an unload that was done at once.
    void aDeliveryAfterASynchronousUnloadIsRefused() {
        QVERIFY(unload() == LogosShutdown::Synchronous);
        QCOMPARE(deliver("d-12"), QString(R"({"ok":false})"));
        QTest::qWait(200);
        QVERIFY(m_modules->responds.isEmpty());
        QCOMPARE(m_finished, 0);
        QVERIFY2(logged("d-12"), qPrintable(g_warnings.join(u'\n')));
    }

    // Several at once, answered and just taken: the unload is done once, after the last reply.
    void severalPendingDeliveriesAtUnload() {
        m_modules->holdResponds = true;
        deliver("d-13");
        QTRY_COMPARE(m_modules->responds.size(), 1);
        deliver("d-14");
        deliver("d-15");
        QVERIFY(unload() == LogosShutdown::Asynchronous);
        QTRY_COMPARE(m_modules->responds.size(), 3);
        verifyAnswer(0, "d-13", true);
        verifyAnswer(1, "d-14", false);
        verifyAnswer(2, "d-15", false);
        m_modules->releaseRespond();
        m_modules->releaseRespond();
        QTest::qWait(100);
        QCOMPARE(m_finished, 0);
        m_modules->releaseRespond();
        QCOMPARE(m_finished, 1);
        QTest::qWait(100);
        QCOMPARE(m_finished, 1);
    }
};

QTEST_GUILESS_MAIN(DeliverTest)
#include "deliver_test.moc"
