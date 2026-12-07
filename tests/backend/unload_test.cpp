// Once the app unloads, the backend calls token_list no more: not from a slot, not the status
// poll, not the reloads a status reply goes on to, and not the status read a fetch goes on to.

#include "token_list_ui_backend.h"
#include "logos_sdk.h"

#include <QtTest>

#include <memory>

namespace {
const QString kConfigured = QStringLiteral(R"({"ok":true,"state":"configured","config":{}})");
}

class UnloadTest : public QObject {
    Q_OBJECT

    std::unique_ptr<LogosModules> m_modules;
    std::unique_ptr<TokenListUiBackend> m_backend;

    TokenListModule& tokenList() { return m_modules->token_list_module; }

private slots:
    void init() {
        m_modules = std::make_unique<LogosModules>();
        m_backend = std::make_unique<TokenListUiBackend>();
        m_backend->_logosCoreSetLogosModulesPtr_(m_modules.get());
        m_backend->_logosCoreSetContext_({}, {}, {});
    }

    void cleanup() {
        m_backend.reset();
        m_modules.reset();
    }

    // The first status read answers after the unload: nothing is reloaded from it.
    void aStatusReplyAfterTheUnloadReloadsNothing() {
        QCOMPARE(tokenList().calls, QStringList{QStringLiteral("config_status")});
        m_backend->_logosCoreAboutToUnload_();
        tokenList().answerStatus(kConfigured);
        QTest::qWait(100);
        QCOMPARE(tokenList().calls, QStringList{QStringLiteral("config_status")});
    }

    // A fetch answers after the unload: the status isn't read again from it, nor polled.
    void aFetchOutstandingAtUnloadReadsNothing() {
        tokenList().answerStatus(kConfigured);
        m_backend->refreshNow();
        m_backend->_logosCoreAboutToUnload_();
        const QStringList before = tokenList().calls;
        QCOMPARE(before.last(), QStringLiteral("refresh_now"));
        tokenList().answerRefresh(QStringLiteral(R"({"ok":true,"tokenCount":3})"));
        QTest::qWait(2000);
        QCOMPARE(tokenList().calls, before);
        QVERIFY(!m_backend->busy());
    }

    // After the unload the slots and the poll call nothing.
    void nothingStartsAfterTheUnload() {
        tokenList().answerStatus(QString());  // a silent read: the poll would ask again
        m_backend->_logosCoreAboutToUnload_();
        const QStringList before = tokenList().calls;
        m_backend->refresh();
        m_backend->selectChain(10);
        m_backend->setTokenEnabled(1, QStringLiteral("0xabc"), true);
        m_backend->addCustomToken(QStringLiteral(R"({"chainId":1,"address":"0xabc"})"));
        m_backend->removeCustomToken(1, QStringLiteral("0xabc"));
        m_backend->importCustomTokens(QStringLiteral(R"({"tokens":[]})"), false);
        m_backend->setUseEmbeddedList(true);
        m_backend->addListUrl(QStringLiteral("https://tokens.example/list.json"));
        m_backend->setProxy(QString(), false);
        m_backend->setTimeout(5);
        m_backend->refreshNow();
        m_backend->initDefaults();
        QTest::qWait(2000);
        QCOMPARE(tokenList().calls, before);
    }
};

QTEST_GUILESS_MAIN(UnloadTest)
#include "unload_test.moc"
